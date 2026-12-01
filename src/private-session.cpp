#include "private-session.h"

#include <QDir>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QFile>
#ifdef Q_OS_MACOS
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <QTextStream>
#include <cstdio>

namespace {
QString quoted(QString value)
{
    value.replace('\\', "\\\\");
    value.replace('"', "\\\"");
    return '"' + value + '"';
}
}

QStringList privateCodexArguments(const QString &runtimeDirectory, const QString &model)
{
    QStringList args{"exec", "--ephemeral", "--skip-git-repo-check", "--color", "never",
            "--disable", "memories", "--disable", "hooks", "--disable", "multi_agent",
            "--disable", "multi_agent_v2",
            "-c", "history.persistence=\"none\"",
            "-c", "memories.use_memories=false", "-c", "memories.generate_memories=false",
            "-c", "analytics.enabled=false", "-c", "otel.log_user_prompt=false",
            "-c", "otel.metrics_exporter=\"none\"", "-c", "otel.trace_exporter=\"none\"",
            "-c", "log_dir=" + quoted(runtimeDirectory + "/log"),
            "-c", "sqlite_home=" + quoted(runtimeDirectory + "/sqlite")};
    if (!model.isEmpty())
        args << "--model" << model;
    args << "-";
    return args;
}

QString privateRuntimeDirectory()
{
#ifdef Q_OS_MACOS
    const auto path = QString("/tmp/relaygrid-%1").arg(getuid());
    const auto encoded = QFile::encodeName(path);
    ::mkdir(encoded.constData(), 0700);
    struct stat info{};
    if (::lstat(encoded.constData(), &info) != 0 || !S_ISDIR(info.st_mode)
            || info.st_uid != getuid() || (info.st_mode & 077))
        return {};
    return path;
#else
    return qEnvironmentVariable("XDG_RUNTIME_DIR");
#endif
}

int runPrivateCodex(const QString &program, const QString &model)
{
    QTextStream input(stdin, QIODevice::ReadOnly);
    QTextStream output(stdout, QIODevice::WriteOnly);
    const auto runtime = privateRuntimeDirectory();
    if (!QDir::isAbsolutePath(runtime)) {
        output << "Private sessions require a user runtime directory.\n" << Qt::flush;
        return 1;
    }
    QTemporaryDir scratch(runtime + "/relaygrid-private-XXXXXX");
    if (!scratch.isValid() || !QDir().mkpath(scratch.filePath("log"))
            || !QDir().mkpath(scratch.filePath("sqlite"))) {
        output << "Could not create private runtime storage.\n" << Qt::flush;
        return 1;
    }

    output << "\x1b[1;35m  ◈ PRIVATE CODEX  /  LOCAL HISTORY OFF  /  MEMORY OFF\x1b[0m\n"
              "  Type a prompt or /exit. Recent turns stay in this session's RAM.\n\n" << Qt::flush;
    const auto arguments = privateCodexArguments(scratch.path(), model);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("RUST_LOG", "off");
    QString history;
    for (;;) {
        output << "\x1b[35mprivate>\x1b[0m " << Qt::flush;
        const auto prompt = input.readLine(32000);
        if (prompt.isNull() || prompt.trimmed() == "/exit")
            return 0;
        if (prompt.trimmed().isEmpty())
            continue;
        const auto context = history.isEmpty() ? prompt
            : QString("Recent turns from this private session, for context:\n%1\nCurrent user request:\n%2").arg(history, prompt);
        QProcess agent;
        agent.setProcessEnvironment(environment);
        agent.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        agent.start(program, arguments);
        if (!agent.waitForStarted(3000)) {
            output << "Codex failed to start: " << agent.errorString() << '\n' << Qt::flush;
            continue;
        }
        agent.write(context.toUtf8());
        agent.closeWriteChannel();
        QByteArray reply;
        do {
            agent.waitForReadyRead(250);
            const auto chunk = agent.readAllStandardOutput();
            if (!chunk.isEmpty()) {
                std::fwrite(chunk.constData(), 1, chunk.size(), stdout);
                std::fflush(stdout);
                reply = (reply + chunk).right(20000);
            }
        } while (agent.state() != QProcess::NotRunning);
        if (agent.exitStatus() != QProcess::NormalExit || agent.exitCode() != 0)
            output << "\nCodex did not complete the request.\n" << Qt::flush;
        else
            history = (history + "\nUser: " + prompt + "\nCodex: " + QString::fromUtf8(reply)).right(24000);
        output << '\n' << Qt::flush;
    }
}
