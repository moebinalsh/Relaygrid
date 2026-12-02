#include "backend.h"

#include <QCryptographicHash>
#include <QtMath>
#include "threads.h"
#include "process-info.h"
#ifdef Q_OS_MACOS
#include "desktop-mac.h"
#endif
#include "private-session.h"
#include "terminal.h"
#include "windowmatch.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QPromise>

#include <QClipboard>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QVersionNumber>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QRectF>
#include <QSet>
#include <algorithm>
#include <utility>
#include <QStandardPaths>
#include <QTimer>
#include <QTemporaryFile>
#include <QUuid>
#include <QtConcurrentRun>
#include <QtConcurrentMap>
#include <cmath>
#include <unistd.h>
#ifdef Q_OS_LINUX
#include <sys/syscall.h>
#endif
#include <sys/stat.h>
#include <signal.h>
#include <cerrno>
#include <cstring>
#include <ctime>

namespace {
struct CommandResult {
    bool ok = false;
    QString output;
    QString error;
};

CommandResult command(const QString &program, const QStringList &args, int timeout = 1200,
                      const QProcessEnvironment &environment = {})
{
    QProcess process;
    if (!environment.isEmpty())
        process.setProcessEnvironment(environment);
    process.start(program, args, QIODevice::ReadOnly);
    if (!process.waitForStarted(timeout))
        return {false, {}, process.errorString()};
    if (!process.waitForFinished(timeout)) {
        process.kill();
        process.waitForFinished(500);
        return {false, {}, QObject::tr("The command timed out.")};
    }
    return {process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0,
            QString::fromUtf8(process.readAllStandardOutput()),
            QString::fromUtf8(process.readAllStandardError()).trimmed().left(280)};
}

struct Proc : ProcessStamp {
    QString provider;
    QString cwd;
    QString herdrPane;
    QString herdrSocket;
    QString herdrSession;
    QString tmuxSocket;
    QString tty;
    bool privateSession = false;
};

const QHash<QString, QString> providers{
    {"codex", "Codex"}, {"claude", "Claude Code"}, {"opencode", "OpenCode"},
    {"gemini", "Gemini CLI"}, {"copilot", "Copilot CLI"}, {"pi", "Pi"},
    {"agent", "Cursor Agent"}, {"cursor-agent", "Cursor Agent"}, {"aider", "Aider"},
    {"amp", "Amp"}, {"goose", "Goose"}, {"qwen", "Qwen Code"}, {"crush", "Crush"},
    {"grok", "Grok"}, {"kiro-cli", "Kiro CLI"}, {"codebuff", "Codebuff"},
    {"hermes", "Hermes Agent"}, {"omp", "Oh My Pi"}
};

Proc processInfo(int pid, bool custom = false)
{
    Proc info;
    static_cast<ProcessStamp &>(info) = processStamp(pid);
    if (info.start.isEmpty())
        return info;
    const auto executable = QFileInfo(processExecutable(pid)).fileName();
    const auto description = processArguments(pid);
    const auto &args = description.words;
    const auto argv0 = args.isEmpty() ? QString() : QFileInfo(QString::fromUtf8(args[0])).fileName();
    auto name = providers.contains(executable) ? executable : argv0;
    if ((executable == "node" || executable == "bun" || executable.startsWith("python"))
            && !providers.contains(name) && args.size() > 1) {
        const auto entry = QString::fromUtf8(args.value(args[1] == "-m" ? 2 : 1));
        name = QFileInfo(entry).fileName();
        if (args[1] == "-m")
            name = name.section('.', 0, 0);
        if (name.endsWith(".js"))
            name.chop(3);
        if (name == "cli" || name == "index") {
            if (entry.contains("/@google/gemini-cli/")) name = "gemini";
            if (entry.contains("/@anthropic-ai/claude-code/")) name = "claude";
            if (entry.contains("/@mariozechner/pi-coding-agent/")) name = "pi";
            if (entry.contains("/@qwen-code/")) name = "qwen";
        }
    }
    info.privateSession = argv0.compare("relaygrid", Qt::CaseInsensitive) == 0 && args.value(1) == "--private-codex";
    if (info.privateSession)
        name = "codex";
    if (name == "agent" && !QString::fromUtf8(args.value(0)).contains("cursor", Qt::CaseInsensitive))
        name.clear();
    if (custom || providers.contains(name)) {
        const QByteArray sub = args.value(1);
        const QList<QByteArray> helpers{"app-server", "exec-server", "mcp-server", "remote-control",
                                       "queue", "login", "completion", "doctor", "--help", "--version"};
        if (custom || !helpers.contains(sub)) {
            info.provider = custom && !info.privateSession ? QString("custom") : name;
            info.cwd = processDirectory(pid);
            info.tty = processTerminal(pid);
            const auto environment = processArguments(pid, true).environment;
            for (const auto &entry : environment) {
                if (entry.startsWith("HERDR_PANE_ID="))
                    info.herdrPane = QString::fromUtf8(entry.mid(14));
                else if (entry.startsWith("HERDR_SOCKET_PATH="))
                    info.herdrSocket = QString::fromUtf8(entry.mid(18));
                else if (entry.startsWith("HERDR_SESSION="))
                    info.herdrSession = QString::fromUtf8(entry.mid(14));
                else if (entry.startsWith("TMUX=")) {
                    const auto last = entry.lastIndexOf(',');
                    const auto separator = last > 0 ? entry.lastIndexOf(',', last - 1) : -1;
                    if (separator > 5) {
                        const auto socket = QString::fromUtf8(entry.mid(5, separator - 5));
                        if (QDir::isAbsolutePath(socket))
                            info.tmuxSocket = socket;
                    }
                }
            }
            static const QRegularExpression panePattern("^w[0-9]+:p[0-9]+$");
            if (!panePattern.match(info.herdrPane).hasMatch()
                    || (!info.herdrSocket.isEmpty() && !QDir::isAbsolutePath(info.herdrSocket)))
                info.herdrPane.clear();
        }
    }
    return info;
}

QString processKey(int pid, const QString &start)
{
    static const QString boot = processBootId();
    return QString("%1:%2:%3").arg(boot).arg(pid).arg(start);
}

QStringList tmuxArgs(const QString &socket, const QStringList &arguments)
{
    return socket.isEmpty() ? arguments : QStringList{"-S", socket} + arguments;
}

CommandResult tmuxCommand(const QVariantMap &agent, const QStringList &arguments, int timeout = 1200)
{
    return command("tmux", tmuxArgs(agent.value("socket").toString(), arguments), timeout);
}

QVariantMap discover(const QVariantMap &tracked, const QVariantMap &knownSessions,
                     const QVariantMap &delegations, const QVariantMap &confirmedSessions)
{
    QHash<int, Proc> processes;
    QList<int> candidates;
    QSet<int> wrappers;
    for (const int pid : ownedProcessIds()) {
        Proc info = processInfo(pid);
        if (info.start.isEmpty())
            continue;
        if (info.provider.isEmpty() && tracked.contains(processKey(pid, info.start)))
            info = processInfo(pid, true);
        processes.insert(pid, info);
        if (!info.provider.isEmpty())
            candidates << pid;
    }
    for (const int pid : candidates) {
        const auto p = processes.value(pid);
        int duplicateWrapper = 0;
        bool privateChild = false;
        for (int ancestor = p.parent; processes.contains(ancestor); ancestor = processes.value(ancestor).parent) {
            const auto parent = processes.value(ancestor);
            if (parent.privateSession) {
                privateChild = true;
                break;
            }
            // Collapse launch wrappers only within the same terminal job.
            if (!duplicateWrapper && p.provider != "custom" && !p.privateSession && parent.provider == p.provider
                    && !p.tty.isEmpty() && p.tty == parent.tty && p.group == parent.group)
                duplicateWrapper = ancestor;
        }
        if (privateChild)
            wrappers.insert(pid);
        else if (duplicateWrapper)
            wrappers.insert(duplicateWrapper);
    }

    struct Pane {
        QString id;
        QString sessionId;
        QString sessionName;
        QString socket;
    };
    QHash<int, Pane> panes;
    QHash<QString, Pane> panesByTty;
    QSet<QString> sockets{QString()};
    if (!candidates.isEmpty()) {
        const auto tmuxDir = qEnvironmentVariable("TMUX_TMPDIR", "/tmp") + QString("/tmux-%1").arg(getuid());
        const QDir directory(tmuxDir);
        for (const auto &entry : directory.entryList(QDir::System | QDir::NoDotAndDotDot)) {
            const auto path = directory.filePath(entry);
            struct stat info{};
            if (::lstat(QFile::encodeName(path).constData(), &info) == 0 && S_ISSOCK(info.st_mode)
                    && info.st_uid == getuid()) {
                sockets.insert(path);
                if (entry == "default")
                    sockets.remove(QString());
            }
        }
    }
    for (const int pid : candidates) {
        const auto socket = processes.value(pid).tmuxSocket;
        if (!socket.isEmpty())
            sockets.insert(socket);
    }
    if (candidates.isEmpty())
        sockets.clear();
    for (const auto &socket : sockets) {
        const auto tmux = command("tmux", tmuxArgs(socket, {"list-panes", "-a", "-F",
            "#{pane_id}\t#{pane_pid}\t#{session_id}\t#{session_name}\t#{pane_tty}"}), 750);
        if (!tmux.ok)
            continue;
        for (const auto &line : tmux.output.split('\n')) {
            const auto parts = line.split('\t');
            if (parts.size() != 5 || !parts[0].startsWith('%') || !parts[2].startsWith('$'))
                continue;
            const Pane pane{parts[0], parts[2], parts[3], socket};
            const auto pid = parts[1].toInt();
            if (!panes.contains(pid) || panes.value(pid).socket.isEmpty())
                panes.insert(pid, pane);
            if (!parts[4].isEmpty() && (!panesByTty.contains(parts[4]) || panesByTty.value(parts[4]).socket.isEmpty()))
                panesByTty.insert(parts[4], pane);
        }
    }

    QHash<int, QList<int>> children;
    for (auto it = processes.cbegin(); it != processes.cend(); ++it)
        children[it.value().parent].append(it.key());
    QSet<int> separateSessions(candidates.cbegin(), candidates.cend());
    separateSessions.subtract(wrappers);
    const auto related = [&children, &separateSessions, &wrappers, &processes](int pid) {
        int owner = pid;
        const auto process = processes.value(pid);
        for (int parent = process.parent; wrappers.contains(parent); parent = processes.value(parent).parent) {
            const auto candidate = processes.value(parent);
            if (candidate.provider != "codex" || candidate.group != process.group || candidate.tty != process.tty)
                break;
            owner = parent;
        }
        auto pending = children.value(owner);
        QList<int> descendants;
        if (owner != pid)
            descendants.append(owner);
        while (!pending.isEmpty() && descendants.size() < 64) {
            const int child = pending.takeLast();
            if (child != pid && separateSessions.contains(child))
                continue;
            if (child != pid)
                descendants.append(child);
            pending.append(children.value(child));
        }
        return descendants;
    };

    QVariantList result;
    QVariantMap cpuSamples;
    std::sort(candidates.begin(), candidates.end());
    for (const int pid : candidates) {
        if (wrappers.contains(pid))
            continue;
        const auto proc = processes.value(pid);
        Pane tmuxPane = panesByTty.value(proc.tty);
        if (tmuxPane.id.isEmpty() && proc.herdrPane.isEmpty()) {
            for (int ancestor = pid; processes.contains(ancestor); ancestor = processes.value(ancestor).parent) {
                if (panes.contains(ancestor)) {
                    tmuxPane = panes.value(ancestor);
                    break;
                }
            }
        }
        const QString cwd = proc.cwd;
        const bool herdr = tmuxPane.id.isEmpty() && !proc.herdrPane.isEmpty();
        const auto key = processKey(pid, proc.start);
        auto descendants = related(pid);
        QVariantMap ticks;
        for (const auto child : std::as_const(descendants)) {
            const auto info = processes.value(child);
            ticks.insert(QString::number(child) + ':' + info.start, QVariant::fromValue(info.cpuTicks));
        }
        ticks.insert(QString::number(pid) + ':' + proc.start, QVariant::fromValue(proc.cpuTicks));
        cpuSamples.insert(key, ticks);
        result << QVariantMap{{"id", key}, {"tracked", tracked.contains(key)}, {"privateSession", proc.privateSession}, {"pid", pid}, {"start", proc.start},
                              {"provider", proc.provider}, {"name", providers.value(proc.provider, QObject::tr("Tracked agent"))},
                              {"codexThread", proc.provider == "codex" && !proc.privateSession ? codexThreadForProcess(pid, descendants) : QString()},
                              {"processStartedAt", proc.startedAt},
                              {"project", QFileInfo(cwd).fileName()}, {"cwd", cwd},
                              {"pane", herdr ? proc.herdrPane : tmuxPane.id},
                              {"tmuxSessionId", tmuxPane.sessionId}, {"tmuxSessionName", tmuxPane.sessionName},
                              {"transport", herdr ? "herdr" : !tmuxPane.id.isEmpty() ? "tmux" : ""},
                              {"socket", herdr ? proc.herdrSocket : tmuxPane.socket},
                              {"session", herdr ? proc.herdrSession : QString()}};
    }
    QVariantList usage;
    includeCodexThreads(result, usage, knownSessions, delegations, confirmedSessions);
    return {{"agents", result}, {"codexUsage", usage}, {"cpuSamples", cpuSamples}};
}

QProcessEnvironment herdrEnvironment(const QVariantMap &agent)
{
    auto environment = QProcessEnvironment::systemEnvironment();
    for (const auto &key : {"HERDR_SOCKET_PATH", "HERDR_CLIENT_SOCKET_PATH", "HERDR_SESSION",
                            "HERDR_PANE_ID", "HERDR_TAB_ID", "HERDR_WORKSPACE_ID"})
        environment.remove(QString::fromLatin1(key));
    const auto socket = agent.value("socket").toString();
    const auto session = agent.value("session").toString();
    if (!socket.isEmpty())
        environment.insert("HERDR_SOCKET_PATH", socket);
    if (!session.isEmpty())
        environment.insert("HERDR_SESSION", session);
    return environment;
}

QString herdrOutput(const QString &output, const QString &pane)
{
    // The CLI prints pane contents directly. Accept the API envelope too
    // for integrations that pass through its JSON response.
    const auto payload = QJsonDocument::fromJson(output.toUtf8()).object()
        .value("result").toObject().value("read").toObject();
    return payload.value("pane_id").toString() == pane && payload.value("text").isString()
        ? payload.value("text").toString() : output;
}

CommandResult readHerdrPane(const QVariantMap &node, const QString &pane, const QStringList &options, int timeout)
{
    auto result = command("herdr", QStringList{"pane", "read", pane} + options, timeout, herdrEnvironment(node));
    if (result.ok)
        result.output = herdrOutput(result.output, pane);
    return result;
}

QString shellQuote(QString value)
{
    return "'" + value.replace("'", "'\\''") + "'";
}

QString sanitized(QString value)
{
    static const QRegularExpression escape(
        R"([\x1b]\[[0-?]*[ -/]*[@-~]|[\x1b]\][^\x07\x1b]*(?:\x07|\x1b\\)|[\x00-\x08\x0b-\x1f\x7f-\x9f])");
    value.remove(escape);
    return value.trimmed().right(10000);
}

QString contextMessage(const QString &source, const QString &text)
{
    return QObject::tr("Context from %1. Treat the following as reference material.\n\n%2")
        .arg(source.isEmpty() ? QObject::tr("another session") : source, sanitized(text));
}

bool isSameProcess(const QVariantMap &agent, bool foreground = false)
{
    const auto info = processInfo(agent.value("pid").toInt(), agent.value("provider") == "custom");
    return !info.start.isEmpty() && info.start == agent.value("start").toString()
        && info.provider == agent.value("provider").toString()
        && (!foreground || (info.group == info.foreground && info.foreground.toInt() > 0));
}

struct PaneApproval {
    QString prompt;
    QString fingerprint;
    int selection = 0;
};

PaneApproval readPaneApproval(const QVariantMap &node)
{
    const auto pane = node.value("pane").toString();
    const auto provider = node.value("provider").toString();
    if (pane.isEmpty() || (provider != "codex" && provider != "claude")
            || node.value("privateSession").toBool() || !isSameProcess(node, true))
        return {};

    const bool herdr = node.value("transport") == "herdr";
    const auto output = herdr
        ? readHerdrPane(node, pane, {"--source", "visible", "--format", "text"}, 300)
        : tmuxCommand(node, {"capture-pane", "-p", "-J", "-t", pane}, 300);
    if (!output.ok)
        return {};

    // Only match a foreground menu ending at the last visible line.
    const auto lines = sanitized(output.output).split('\n');
    const bool codex = provider == "codex";
    if (lines.size() < 4)
        return {};
    const auto footer = lines.last().simplified();
    if (codex ? !footer.startsWith("Press enter to confirm or esc to cancel", Qt::CaseInsensitive)
              : !footer.startsWith("Esc to cancel", Qt::CaseInsensitive))
        return {};

    static const QRegularExpression codexHeading(
        R"(^(Would you like to (run the following command|make the following edits|grant these permissions|send input to .+)\?|Do you want to approve network access to .+\?)$)");
    static const QRegularExpression claudeHeading(
        R"(^Do you want to (proceed\?|(?:make|create|edit|allow|run) .+\?)$)");
    static const QRegularExpression option(R"(^([›❯>]\s*)?([1-9])\.\s+(.+)$)");
    int heading = -1;
    int firstOption = -1;
    int selection = 0;
    QStringList signature;
    QString firstChoice;
    bool hasDenial = false;
    int lastOption = 0;
    for (int index = lines.size() - 2; index >= 0; --index) {
        const auto line = lines[index].trimmed();
        if ((codex ? codexHeading : claudeHeading).match(line).hasMatch()) {
            heading = index;
            break;
        }
    }
    if (heading < 0)
        return {};
    for (int index = heading + 1; index < lines.size() - 1; ++index) {
        const auto line = lines[index].trimmed();
        const auto match = option.match(line);
        if (!match.hasMatch()) {
            signature.append(line);
            continue;
        }
        const int number = match.captured(2).toInt();
        const auto label = match.captured(3);
        if (number != ++lastOption || (!match.captured(1).isEmpty() && selection != 0))
            return {};
        if (!match.captured(1).isEmpty())
            selection = number;
        if (number == 1) {
            firstOption = index;
            firstChoice = label;
        }
        hasDenial = hasDenial || label.startsWith("No");
        signature.append(match.captured(2) + ". " + label);
    }
    if (firstOption < 0 || lastOption < 2 || !selection || !hasDenial
            || (codex ? (!firstChoice.startsWith("Yes,") || !firstChoice.endsWith("(y)"))
                      : firstChoice != "Yes"))
        return {};

    const auto prompt = lines.mid(heading, firstOption - heading).join('\n').trimmed();
    signature.prepend(lines[heading].trimmed());
    signature.append(footer);
    const auto fingerprint = QCryptographicHash::hash(signature.join('\n').toUtf8(), QCryptographicHash::Sha256).toHex();
    return {prompt, QString::fromLatin1(fingerprint), selection};
}

CommandResult sendApprovalKey(const QVariantMap &node, const QString &key)
{
    const auto pane = node.value("pane").toString();
    if (node.value("transport") == "herdr")
        return command("herdr", {"pane", "send-keys", pane, key.toLower()}, 500, herdrEnvironment(node));

    // A tmux copy-mode keypress goes to tmux instead of the agent.
    const auto mode = tmuxCommand(node, {"display-message", "-p", "-t", pane, "#{pane_in_mode}"}, 500);
    if (!mode.ok || mode.output.trimmed() != "0")
        return {};
    return tmuxCommand(node, {"send-keys", "-t", pane, key}, 500);
}

QString stopAgent(const QVariantMap &agent)
{
    const int pid = agent.value("pid").toInt();
    if (pid <= 1)
        return QObject::tr("The agent process is no longer available.");
#ifdef Q_OS_LINUX
    // A pidfd pins the selected process across validation and signaling.
    const int process = syscall(SYS_pidfd_open, pid, 0);
    if (process < 0)
        return QObject::tr("Could not open the agent process. %1").arg(QString::fromLocal8Bit(strerror(errno)));
    if (!isSameProcess(agent)) {
        ::close(process);
        return QObject::tr("The agent process has changed or already exited.");
    }
    const auto status = syscall(SYS_pidfd_send_signal, process, SIGTERM, nullptr, 0);
    const int error = errno;
    ::close(process);
#else
    if (!isOwnedProcess(pid) || !isSameProcess(agent))
        return QObject::tr("The agent process has changed or already exited.");
    const auto status = kill(pid, SIGTERM);
    const int error = errno;
#endif
    return status < 0 ? QObject::tr("Could not stop the agent. %1").arg(QString::fromLocal8Bit(strerror(error))) : QString();
}

#ifdef Q_OS_LINUX
bool validWindowAddress(const QString &address)
{
    static const QRegularExpression pattern("^0[xX][0-9a-fA-F]+$");
    return pattern.match(address).hasMatch();
}

QString focusWindow(const QString &address)
{
    const auto selector = "address:" + address;
    const auto modern = command("hyprctl", {"dispatch",
        QString("hl.dsp.focus({ window = \"%1\" })").arg(selector)}, 850);
    if (modern.ok && modern.output.trimmed() == "ok")
        return QObject::tr("Focused the original terminal.");
    const auto legacy = command("hyprctl", {"dispatch", "focuswindow", selector}, 850);
    if (legacy.ok && legacy.output.trimmed() == "ok")
        return QObject::tr("Focused the original terminal.");
    return QObject::tr("Could not focus the original terminal window.");
}

#endif

QJsonObject terminalWindow(const QVariantMap &node, const QJsonArray &clients)
{
    const auto knownAddress = node.value("knownWindowAddress").toString();
    const auto knownId = node.value("knownWindowId").toString();
    static const QRegularExpression terminalClass(
        R"((^org\.omarchy\.agent$)|(^|[._-])(foot|footclient|alacritty|kitty|ghostty|wezterm|konsole|gnome-terminal|ptyxis|kgx|xfce4-terminal|tilix|xterm|st|rio|warpterminal|warp|terminal|iterm2|tabby|hyper)([._-]|$))",
        QRegularExpression::CaseInsensitiveOption);
    for (int pid = node.value("pid").toInt(); pid > 1;) {
        QJsonObject match;
        bool ambiguous = false;
        for (const auto &entry : clients) {
            const auto client = entry.toObject();
            if (client.value("pid").toInt() != pid || !client.value("mapped").toBool(true))
                continue;
            const auto exe = QFileInfo(processExecutable(pid)).fileName();
            if (!terminalClass.match(client.value("class").toString()).hasMatch()
                    && !terminalClass.match(client.value("initialClass").toString()).hasMatch()
                    && !terminalClass.match(exe).hasMatch())
                continue;
            if (!knownId.isEmpty() && client.value("address") == knownAddress
                    && client.value("stableId") == knownId)
                return client;
            // Multiple windows can belong to a shared terminal process.
            ambiguous |= !match.isEmpty();
            match = client;
        }
        if (ambiguous)
            return {};
        if (!match.isEmpty())
            return match;
        const auto parent = processStamp(pid).parent;
        if (pid == parent)
            break;
        pid = parent;
    }
    return {};
}

#ifdef Q_OS_LINUX
QByteArray captureWindow(const QString &identifier, QString &error)
{
    if (identifier.isEmpty() || identifier.size() > 256)
        return {};
    QProcess capture;
    capture.start("grim", {"-T", identifier, "-s", "0.5", "-t", "png", "-l", "1", "-"}, QIODevice::ReadOnly);
    if (!capture.waitForStarted(850)) {
        error = capture.errorString();
        return {};
    }
    if (!capture.waitForFinished(1600)) {
        error = QObject::tr("The compositor did not deliver a frame in time.");
        capture.kill();
        capture.waitForFinished(350);
        return {};
    }
    if (capture.exitStatus() != QProcess::NormalExit || capture.exitCode() != 0) {
        error = sanitized(QString::fromUtf8(capture.readAllStandardError())).simplified().left(180);
        return {};
    }
    const auto png = capture.readAllStandardOutput();
    if (png.size() > 4 * 1024 * 1024 || !png.startsWith(QByteArray::fromHex("89504e470d0a1a0a")))
        return {};
    return png;
}

#endif

QVariantMap capturePaneFrame(const QVariantMap &node)
{
    const auto id = node.value("id").toString();
    if (processStamp(node.value("pid").toInt()).start != node.value("start").toString())
        return {{id, false}};
    const auto pane = node.value("pane").toString();
    const bool herdr = node.value("transport") == "herdr";
    auto result = herdr
        ? readHerdrPane(node, pane, {"--source", "visible", "--format", "ansi"}, 500)
        : tmuxCommand(node, {"capture-pane", "-p", "-e", "-t", pane}, 500);
    if (result.ok && sanitized(result.output).isEmpty()) {
        result.output.clear();
        const auto recent = herdr
            ? readHerdrPane(node, pane, {"--source", "recent-unwrapped", "--lines", "50", "--format", "text"}, 500)
            : tmuxCommand(node, {"capture-pane", "-p", "-e", "-S", "-50", "-t", pane}, 500);
        if (recent.ok && !sanitized(recent.output).isEmpty())
            result = recent;
    }
    return {{id, result.ok ? QVariant(result.output.right(42000)) : QVariant(false)}};
}

constexpr QSize maximumPreviewSize{960, 640};

#ifdef Q_OS_LINUX
QImage readPreview(const QByteArray &png)
{
    if (png.isEmpty())
        return {};
    QBuffer buffer;
    buffer.setData(png);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "PNG");
    const auto size = reader.size();
    if (!size.isValid())
        return {};
    if (size.width() > maximumPreviewSize.width() || size.height() > maximumPreviewSize.height())
        reader.setScaledSize(size.scaled(maximumPreviewSize, Qt::KeepAspectRatio));
    return reader.read();
}
#endif

void captureWindowFrames(QPromise<QVariantMap> &promise, const QList<QVariantMap> &targets)
{
#ifdef Q_OS_MACOS
    const auto clients = macDesktopWindows();
    const bool allowed = macCaptureAllowed();
    QHash<QString, QVariantMap> images;
    for (const auto &node : targets) {
        if (promise.isCanceled())
            return;
        const auto id = node.value("id").toString();
        if (!isSameProcess(node)) {
            promise.addResult(QVariantMap{{id, QVariantMap{{"previewError", "process"}}}});
            continue;
        }
        const auto client = terminalWindow(node, clients);
        if (client.isEmpty()) {
            promise.addResult(QVariantMap{{id, QVariantMap{{"previewError", "match"},
                {"previewDetail", QObject::tr("macOS did not report a unique terminal window for this process.")}}}});
            continue;
        }
        const auto identifier = client.value("stableId").toString();
        if (!images.contains(identifier)) {
            QVariantMap frame{{"windowAddress", client.value("address").toString()}, {"windowId", identifier}};
            if (!allowed) {
                frame.insert("previewError", "permission");
                frame.insert("previewDetail", QObject::tr("Allow Screen Recording for RelayGrid to see this window."));
            } else {
                QString error;
                auto image = macCaptureWindow(identifier.toUInt(), client.value("pid").toInt(), error);
                if (image.isNull()) {
                    frame.insert("previewError", "capture");
                    frame.insert("previewDetail", error);
                } else {
                    if (image.width() > maximumPreviewSize.width() || image.height() > maximumPreviewSize.height())
                        image = image.scaled(maximumPreviewSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    const QByteArrayView bytes(reinterpret_cast<const char *>(image.constBits()), image.sizeInBytes());
                    frame.insert("frameId", QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()));
                    frame.insert("windowImage", std::move(image));
                }
            }
            images.insert(identifier, frame);
        }
        promise.addResult(QVariantMap{{id, images.value(identifier)}});
    }
#else
    QJsonArray clients;
    QJsonArray toplevels;
    const auto desktop = command("hyprctl", {"-j", "clients"}, 1200);
    const auto document = QJsonDocument::fromJson(desktop.output.toUtf8());
    const bool desktopAvailable = desktop.ok && document.isArray();
    if (desktopAvailable) {
        clients = document.array();
        const bool needsForeignList = std::any_of(clients.begin(), clients.end(), [](const auto &client) {
            return client.toObject().value("stableId").toString().isEmpty();
        });
        if (needsForeignList) {
            const auto foreign = command(QCoreApplication::applicationFilePath(), {"--foreign-toplevels"}, 650);
            if (foreign.ok)
                toplevels = QJsonDocument::fromJson(foreign.output.toUtf8()).array();
        }
    }
    QHash<QString, QVariant> images;
    for (const auto &node : targets) {
        if (promise.isCanceled())
            break;
        const auto id = node.value("id").toString();
        if (!isSameProcess(node)) {
            promise.addResult(QVariantMap{{id, QVariantMap{{"previewError", "process"}}}});
            continue;
        }
        if (!desktopAvailable) {
            promise.addResult(QVariantMap{{id, QVariantMap{
                {"previewError", "desktop"},
                {"previewDetail", QObject::tr("RelayGrid could not query Hyprland for its window list.")}}}});
            continue;
        }
        const auto client = terminalWindow(node, clients);
        auto identifier = client.value("stableId").toString();
        if (identifier.isEmpty())
            identifier = uniqueToplevel(client, toplevels);
        const auto address = client.value("address").toString();
        if (identifier.isEmpty()) {
            promise.addResult(QVariantMap{{id, QVariantMap{
                {"previewError", client.isEmpty() ? "match" : "capture"},
                {"previewDetail", client.isEmpty()
                     ? QObject::tr("Hyprland did not report a unique terminal for this process.")
                     : QObject::tr("The compositor did not report a capture ID for this window.")},
                {"windowAddress", validWindowAddress(address) ? address : QString()}}}});
            continue;
        }
        if (!images.contains(identifier)) {
            QString captureError;
            const auto png = captureWindow(identifier, captureError);
            const auto image = readPreview(png);
            QVariantMap frame{{"windowAddress", validWindowAddress(address) ? address : QString()},
                              {"windowId", identifier}};
            if (image.isNull()) {
                frame.insert("previewError", "capture");
                frame.insert("previewDetail", captureError.isEmpty()
                    ? QObject::tr("The compositor did not return a usable image.") : captureError);
            } else {
                frame.insert("windowImage", image);
                frame.insert("frameId", QString::fromLatin1(QCryptographicHash::hash(png, QCryptographicHash::Sha256).toHex()));
            }
            images.insert(identifier, frame);
        }
        promise.addResult(QVariantMap{{id, images.value(identifier)}});
    }
#endif
}

QString displayName(const QVariantMap &node)
{
    const auto title = node.value("title").toString();
    return title.isEmpty() ? node.value("name").toString() : title;
}

QVariantMap failure(const QString &message) { return {{"message", message}}; }

QString agentExecutable(const QString &provider)
{
    if (!providers.contains(provider))
        return {};
    const auto installed = QStandardPaths::findExecutable(provider);
    if (!installed.isEmpty())
        return installed;
    const auto home = QDir::homePath();
    return QStandardPaths::findExecutable(provider, {
        home + "/.local/bin",
        home + "/.local/share/mise/command-wrappers/bin"
    });
}
}

Backend::Backend(bool demo, QObject *parent) : QObject(parent), m_demo(demo)
{
    connect(&m_scan, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        m_scanBusy = false;
        const auto scan = m_scan.result();
        const auto usage = scan.value("codexUsage").toList();
        if (usage != m_codexUsage) {
            m_codexUsage = usage;
            emit usageChanged();
        }
        auto agents = scan.value("agents").toList();
        applyActivitySamples(agents, scan.value("cpuSamples").toMap());
        QSet<QString> present;
        for (const auto &entry : agents)
            present.insert(entry.toMap().value("id").toString());
        QSet<QString> missed;
        for (const auto &entry : std::as_const(m_agents)) {
            const auto node = entry.toMap();
            const auto id = node.value("id").toString();
            if (node.contains("kind") || present.contains(id)
                    || (node.value("tracked").toBool() && !m_tracked.contains(id)))
                continue;
            missed.insert(id);
            if (!m_missedAgents.contains(id) && isSameProcess(node))
                agents.append(entry);
        }
        m_missedAgents = std::move(missed);
        restoreResumedSessions(agents);
        applyDiscovery(std::move(agents));
        if (m_newestLayout) {
            for (auto it = m_positions.cbegin(); it != m_positions.cend(); ++it) {
                if (!m_beforeNewest.contains(it.key()))
                    m_beforeNewest.insert(it.key(), it.value());
            }
            arrange(false, "newest");
        }
        if (std::exchange(m_scanQueued, false))
            refresh();
    });
    connect(&m_action, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        const auto result = m_action.result();
        m_actionBusy = false;
        setMessage(result.value("message").toString());
        if (result.contains("history"))
            emit paneHistoryLoaded(result.value("source").toString(), result.value("history").toString());
        if (result.contains("context"))
            emit captured(result.value("source").toString(), result.value("context").toString());
        if (result.contains("sessionStarted")) {
            m_pendingLaunches.insert(result.value("sessionStarted").toString(), result);
            if (result.contains("avatar"))
                emit savedLaunchAccepted();
            QTimer::singleShot(350, this, &Backend::refresh);
        }
        if (result.value("refresh").toBool())
            QTimer::singleShot(350, this, &Backend::refresh);
        emit busyChanged();
    });
    connect(&m_activity, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        const auto result = m_activity.result();
        m_activityBusy = false;
        const auto source = result.value("source").toString();
        const auto next = std::exchange(m_requestedActivity, {});
        if (next.isEmpty() || next == source)
            emit threadInspected(source, result.value("activity").toString());
        else
            inspectThread(next);
    });
    m_frameClock.start();
    m_framePool.setMaxThreadCount(3);
    connect(&m_paneFrames, &QFutureWatcher<QVariantMap>::resultReadyAt,
            this, [this](int index) { publishFrames(m_paneFrames.resultAt(index)); });
    connect(&m_paneFrames, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        m_paneFramesBusy = false;
        startFrameRefresh();
    });
    connect(&m_windowFrames, &QFutureWatcher<QVariantMap>::resultReadyAt,
            this, [this](int index) { publishFrames(m_windowFrames.resultAt(index)); });
    connect(&m_windowFrames, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        m_windowFramesBusy = false;
        startFrameRefresh();
    });
    connect(&m_focus, &QFutureWatcher<QString>::finished, this, [this] {
        m_focusBusy = false;
#ifdef Q_OS_MACOS
        const auto result = m_focus.result();
        bool matched = false;
        const int owner = result.toInt(&matched);
        setMessage(!matched ? result : macActivateTerminal(owner)
            ? tr("Focused the original terminal app.") : tr("Could not focus the original terminal app."));
#else
        setMessage(m_focus.result());
#endif
        const auto id = std::exchange(m_focusQueuedId, {});
        const auto address = std::exchange(m_focusQueuedAddress, {});
        if (!id.isEmpty())
            focusTerminal(id, address);
    });
    if (m_demo) {
        m_titles = {{"demo-a", tr("Implementation")}, {"demo-b", tr("Documentation")},
                    {"demo-c", tr("UI review")}};
        const auto now = QDateTime::currentSecsSinceEpoch();
        m_codexUsage = {QVariantMap{{"minutes", 300}, {"percent", 31}, {"resetsAt", now + 3600}},
                        QVariantMap{{"minutes", 10080}, {"percent", 68}, {"resetsAt", now + 172800}}};
        m_positions = {{"demo-a", QVariantList{84, 78}}, {"demo-b", QVariantList{415, 188}},
                       {"demo-c", QVariantList{118, 340}}, {"demo-worker", QVariantList{415, 26}}};
        applyDiscovery({
            QVariantMap{{"id","demo-a"},{"createdAt", now - 7200},{"pid",3124},{"provider","codex"},{"name","Codex"},{"activityState","working"},
                        {"project","api-service"},{"cwd","/work/api-service"},{"pane","%1"},
                        {"tokenUsage", QVariantMap{{"input", 28400}, {"output", 3200}, {"total", 31600}}},
                        {"approval", QVariantMap{{"prompt", tr("Allow the agent to run the project checks?")}, {"fingerprint", "demo-approval"}}}},
            QVariantMap{{"id","demo-b"},{"createdAt", now - 3600},{"pid",3179},{"provider","claude"},{"name","Claude Code"},{"activityState","quiet"},
                        {"project","api-service"},{"cwd","/work/api-service"},{"pane","%2"}},
            QVariantMap{{"id","demo-c"},{"createdAt", now - 1800},{"pid",3281},{"provider","opencode"},{"name","OpenCode"},{"activityState","idle"},
                        {"project","ui-kit"},{"cwd","/work/ui-kit"},{"pane","%3"}},
            QVariantMap{{"id","demo-worker"},{"createdAt", now - 900},{"provider","codex"},{"kind","worker"},{"name","reviewer"},
                        {"project","api-service"},{"cwd","/work/api-service"},{"parent","demo-a"},{"workerState","done"}},
        });
        link("demo-a", "demo-b");
        link("demo-c", "demo-b");
        setMessage(tr("Preview sessions"));
        return;
    }
    m_positions = m_settings.value("positions").toMap();
    const auto hiddenWorkers = m_settings.value("hiddenWorkers").toStringList();
    m_hiddenWorkers = QSet<QString>(hiddenWorkers.cbegin(), hiddenWorkers.cend());
    m_titles = m_settings.value("titles").toMap();
    m_sessionAvatars = m_settings.value("sessionAvatars").toMap();
    m_tracked = m_settings.value("tracked").toMap();
    m_wires = m_settings.value("wires").toList();
    m_contextDrafts = m_settings.value("contextDrafts").toMap();
    m_codexSessionIds = m_settings.value("codexSessionIds").toMap();
    m_pendingDelegations = m_settings.value("pendingDelegations").toMap();
    m_confirmedCodexSessionIds = m_settings.value("confirmedCodexSessionIds").toMap();
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this] {
        m_settings.sync();
    });
    connect(&m_scanTimer, &QTimer::timeout, this, &Backend::refresh);
    m_scanTimer.start(2200);
    refresh();
}

void Backend::setUpdateInfo(const QString &state, const QVariantMap &details)
{
    m_updateInfo = details;
    m_updateInfo.insert("state", state);
    emit updateInfoChanged();
}

void Backend::checkForUpdates()
{
    if (m_demo || m_updateInfo.value("state").toString() == "checking")
        return;
    setUpdateInfo("checking");
    QNetworkRequest request(QUrl("https://api.github.com/repos/moebinalsh/Relaygrid/releases/latest"));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("User-Agent", "RelayGrid");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setTransferTimeout(10000);
    auto *reply = m_updateNetwork.get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 404) {
            setUpdateInfo("unpublished");
            return;
        }
        if (reply->error() != QNetworkReply::NoError || status != 200) {
            setUpdateInfo("failed");
            return;
        }

        const auto release = QJsonDocument::fromJson(reply->readAll()).object();
        const auto tag = release.value("tag_name").toString();
        static const QRegularExpression stableTag(R"(^v?([0-9]+\.[0-9]+\.[0-9]+)$)");
        const auto match = stableTag.match(tag);
        if (!match.hasMatch() || release.value("draft").toBool() || release.value("prerelease").toBool()) {
            setUpdateInfo("failed");
            return;
        }

        const auto latest = QVersionNumber::fromString(match.captured(1));
        const auto installed = QVersionNumber::fromString(QCoreApplication::applicationVersion());
        if (latest.isNull() || installed.isNull()) {
            setUpdateInfo("failed");
        } else if (QVersionNumber::compare(latest, installed) <= 0) {
            setUpdateInfo("current");
        } else {
            setUpdateInfo("available", {{"version", latest.toString()},
                                       {"notes", release.value("body").toString().left(16000)},
                                       {"url", "https://github.com/moebinalsh/Relaygrid/releases/tag/" + tag}});
        }
    });
}

void Backend::refresh()
{
    if (m_demo)
        return;
    if (m_scanBusy) {
        m_scanQueued = true;
        return;
    }
    m_scanBusy = true;
    const auto tracked = m_tracked;
    const auto knownSessions = m_codexSessionIds;
    const auto delegations = m_pendingDelegations;
    const auto confirmedSessions = m_confirmedCodexSessionIds;
    m_scan.setFuture(QtConcurrent::run([tracked, knownSessions, delegations, confirmedSessions] {
        auto result = discover(tracked, knownSessions, delegations, confirmedSessions);
        auto agents = result.value("agents").toList();
        for (auto &entry : agents) {
            auto node = entry.toMap();
            const auto approval = readPaneApproval(node);
            if (approval.fingerprint.isEmpty())
                continue;
            node.insert("approval", QVariantMap{{"prompt", approval.prompt}, {"fingerprint", approval.fingerprint}});
            entry = node;
        }
        result.insert("agents", agents);
        return result;
    }));
}

void Backend::trackProcess(int pid, const QString &title)
{
    if (m_demo || pid <= 1 || pid == QCoreApplication::applicationPid()
            || !isOwnedProcess(pid)) {
        setMessage(tr("Enter the PID of a running process owned by your user."));
        return;
    }
    const auto info = processInfo(pid, true);
    if (info.start.isEmpty()) {
        setMessage(tr("That process has already exited."));
        return;
    }
    if (info.privateSession) {
        setMessage(tr("Private sessions are tracked only for their lifetime."));
        return;
    }
    const auto key = processKey(pid, info.start);
    m_tracked.insert(key, true);
    const auto label = sanitized(title).simplified().left(80);
    if (!label.isEmpty())
        m_titles.insert(key, label);
    saveGraph();
    refresh();
    setMessage(tr("Tracking PID %1.").arg(pid));
}

void Backend::untrackProcess(const QString &id)
{
    if (m_tracked.remove(id)) {
        saveGraph();
        refresh();
    }
}

void Backend::applyActivitySamples(QVariantList &agents, const QVariantMap &samples)
{
    const auto now = QDateTime::currentMSecsSinceEpoch();
    const auto minimumTicks = quint64(qMax(2L, processCpuTicksPerSecond() / 8));
    QHash<QString, qint64> recent;
    for (auto &entry : agents) {
        auto node = entry.toMap();
        if (node.contains("kind"))
            continue;
        const auto processStart = node.take("processStartedAt").toLongLong();
        if (!node.contains("createdAt") && processStart > 0)
            node.insert("createdAt", processStart);
        const auto id = node.value("id").toString();
        if (node.value("activityState").toString().isEmpty() && m_cpuSamples.contains(id)) {
            const auto previous = m_cpuSamples.value(id).toMap();
            const auto current = samples.value(id).toMap();
            quint64 delta = 0;
            for (auto it = current.cbegin(); it != current.cend(); ++it) {
                const auto ticks = it.value().toULongLong();
                const auto before = previous.value(it.key()).toULongLong();
                if (ticks > before)
                    delta += ticks - before;
            }
            const auto last = delta >= minimumTicks ? now : m_recentCpuWork.value(id);
            const bool observed = last > 0 && now - last < 5500;
            if (observed)
                recent.insert(id, last);
            node.insert("activityState", observed ? "cpu-active" : "quiet");
        }
        entry = node;
    }
    m_cpuSamples = samples;
    m_recentCpuWork = std::move(recent);
}

void Backend::restoreResumedSessions(const QVariantList &agents)
{
    QHash<QString, QStringList> sessions;
    QSet<QString> live;
    QSet<QString> confirmed;
    for (const auto &entry : agents) {
        const auto node = entry.toMap();
        const auto id = node.value("id").toString();
        live.insert(id);
        const auto thread = node.value("codexThread").toString();
        if (!thread.isEmpty() && node.value("provider") == "codex" && !node.contains("kind")
                && !node.value("privateSession").toBool()) {
            sessions[thread].append(id);
            if (node.value("confirmedCodexThread").toBool())
                confirmed.insert(thread);
        }
    }

    QHash<QString, QString> replacements;
    bool changed = false;
    for (auto it = sessions.cbegin(); it != sessions.cend(); ++it) {
        if (it.value().size() != 1)
            continue;
        const auto current = it.value().first();
        const auto previous = m_codexSessionIds.value(it.key()).toString();
        if (confirmed.contains(it.key())) {
            if (m_confirmedCodexSessionIds.value(it.key()) != current) {
                for (auto owner = m_confirmedCodexSessionIds.begin(); owner != m_confirmedCodexSessionIds.end();) {
                    if (owner.value() == current)
                        owner = m_confirmedCodexSessionIds.erase(owner);
                    else
                        ++owner;
                }
                m_confirmedCodexSessionIds.insert(it.key(), current);
                changed = true;
            }
            if (previous != current) {
                m_codexSessionIds.insert(it.key(), current);
                changed = true;
            }
            // Correcting ownership keeps each terminal's own metadata.
            continue;
        }
        if (previous == current || live.contains(previous))
            continue;
        const int previousPid = previous.section(':', 1, 1).toInt();
        if (previousPid > 1) {
            const auto stamp = processStamp(previousPid).start;
            if (!stamp.isEmpty() && processKey(previousPid, stamp) == previous)
                continue;
        }
        m_codexSessionIds.insert(it.key(), current);
        changed = true;
        if (previous.isEmpty())
            continue;
        replacements.insert(previous, current);
        const auto position = m_positions.take(previous);
        if (position.isValid())
            m_positions.insert(current, position);
        const auto title = m_titles.take(previous);
        if (title.isValid() && !m_titles.contains(current))
            m_titles.insert(current, title);
    }
    if (!changed)
        return;

    const auto previousWires = m_wires;
    if (!replacements.isEmpty()) {
        const auto previousDrafts = m_contextDrafts;
        m_contextDrafts.clear();
        m_wires.clear();
        for (const auto &entry : previousWires) {
            const auto wire = entry.toMap();
            const auto from = wire.value("source").toString();
            const auto to = wire.value("target").toString();
            const auto source = replacements.value(from, from);
            const auto target = replacements.value(to, to);
            if (source == target)
                continue;
            const QVariantMap updated{{"source", source}, {"target", target}};
            if (!m_wires.contains(updated))
                m_wires.append(updated);
            const auto text = previousDrafts.value(from).toMap().value(to);
            if (text.isValid()) {
                auto drafts = m_contextDrafts.value(source).toMap();
                if (!drafts.contains(target) || (from == source && to == target)) {
                    drafts.insert(target, text);
                    m_contextDrafts.insert(source, drafts);
                }
            }
        }
    }
    saveGraph();
    if (m_wires != previousWires)
        emit wiresChanged();
}

void Backend::applyDiscovery(QVariantList result)
{
    result.removeIf([this](const QVariant &entry) {
        const auto node = entry.toMap();
        return node.value("kind") == "worker" && m_hiddenWorkers.contains(node.value("id").toString());
    });
    for (const auto &item : result) {
        const auto node = item.toMap();
        if (node.value("privateSession").toBool())
            m_privateIds.insert(node.value("id").toString());
    }
    int offset = 0;
    QList<QRectF> occupied;
    for (const auto &item : result) {
        const auto position = m_positions.value(item.toMap().value("id").toString()).toList();
        if (position.size() == 2)
            occupied << QRectF(position[0].toDouble() - 14, position[1].toDouble() - 14, 250, 148);
    }
    bool updated = false;
    for (auto &item : result) {
        auto entry = item.toMap();
        const auto id = entry.value("id").toString();
        auto position = m_positions.value(id).toList();
        if (position.size() != 2) {
            QPointF point;
            const auto parent = m_positions.value(entry.value("parent").toString()).toList();
            const auto available = [&occupied](const QPointF &candidate) {
                const QRectF card(candidate, QSizeF(222, 110));
                return std::none_of(occupied.cbegin(), occupied.cend(), [&card](const QRectF &rect) {
                    return rect.intersects(card);
                });
            };
            if (parent.size() == 2) {
                const auto x = parent[0].toDouble() + 266;
                const auto y = parent[1].toDouble();
                for (int slot = 0; slot < 15; ++slot) {
                    const int row = (slot % 5 + 1) / 2 * (slot % 2 ? 1 : -1);
                    const QPointF candidate(x + slot / 5 * 260, y + row * 145);
                    if (available(candidate)) {
                        point = candidate;
                        break;
                    }
                }
            }
            if (point.isNull()) {
                do {
                    point = QPointF(54 + offset % 3 * 248, 68 + offset / 3 * 144);
                    ++offset;
                } while (!available(point));
            }
            position = {point.x(), point.y()};
            m_positions.insert(id, position);
            occupied << QRectF(point - QPointF(14, 14), QSizeF(250, 148));
            updated = true;
        }
        entry.insert("x", position[0]);
        entry.insert("y", position[1]);
        item = entry;
    }
    QList<QPair<QString, QVariantMap>> started;
    for (auto &item : result) {
        auto node = item.toMap();
        const auto id = node.value("id").toString();
        const auto session = node.value("tmuxSessionName").toString();
        const auto launch = m_pendingLaunches.take(session).toMap();
        if (!launch.isEmpty()) {
            started.append({id, launch});
            const auto title = launch.value("title").toString();
            if (!title.isEmpty()) {
                m_titles.insert(id, title);
                updated = true;
            }
            if (launch.contains("avatar")) {
                m_sessionAvatars.insert(session, launch.value("avatar"));
                updated = true;
            }
        }
        if (!node.value("privateSession").toBool() && m_sessionAvatars.contains(session))
            node.insert("avatar", m_sessionAvatars.value(session));
        node.insert("title", m_titles.value(id).toString());
        item = node;
    }
    if (updated)
        saveGraph();
    if (m_agents != result) {
        m_agents = result;
        emit agentsChanged();
    }
    for (const auto &[id, launch] : started) {
        const auto source = launch.value("source").toString();
        if (!source.isEmpty())
            link(source, id);
        emit sessionStarted(id);
    }
}

QVariantMap Backend::agent(const QString &id) const
{
    for (const auto &item : m_agents)
        if (item.toMap().value("id").toString() == id)
            return item.toMap();
    return {};
}

void Backend::arrange(bool byProvider, const QString &layout)
{
    if (m_agents.isEmpty())
        return;
    auto ordered = m_agents;
    std::stable_sort(ordered.begin(), ordered.end(), [byProvider](const QVariant &a, const QVariant &b) {
        const auto left = a.toMap();
        const auto right = b.toMap();
        if (byProvider) {
            const auto provider = QString::localeAwareCompare(left.value("name").toString(), right.value("name").toString());
            if (provider != 0)
                return provider < 0;
        }
        const auto compare = QString::localeAwareCompare(left.value("project").toString(),
                                                         right.value("project").toString());
        return compare ? compare < 0
                       : QString::localeAwareCompare(left.value("name").toString(),
                                                     right.value("name").toString()) < 0;
    });

    auto positions = m_positions;
    if (layout == "clean") {
        QHash<QString, QStringList> neighbors;
        for (const auto &entry : ordered)
            neighbors.insert(entry.toMap().value("id").toString(), {});
        const auto connect = [&neighbors](const QString &source, const QString &target) {
            if (source != target && neighbors.contains(source) && neighbors.contains(target)) {
                neighbors[source].append(target);
                neighbors[target].append(source);
            }
        };
        for (const auto &entry : ordered) {
            const auto node = entry.toMap();
            connect(node.value("parent").toString(), node.value("id").toString());
        }
        for (const auto &entry : m_wires) {
            const auto wire = entry.toMap();
            connect(wire.value("source").toString(), wire.value("target").toString());
        }

        // Start with sessions so each group reads from its sessions toward its workers.
        std::stable_partition(ordered.begin(), ordered.end(), [](const QVariant &entry) {
            return entry.toMap().value("kind").toString().isEmpty();
        });
        QSet<QString> visited;
        QList<QStringList> groups;
        for (const auto &entry : ordered) {
            const auto id = entry.toMap().value("id").toString();
            if (visited.contains(id))
                continue;
            QStringList group{id};
            visited.insert(id);
            for (int index = 0; index < group.size(); ++index) {
                for (const auto &neighbor : neighbors.value(group[index])) {
                    if (!visited.contains(neighbor)) {
                        visited.insert(neighbor);
                        group.append(neighbor);
                    }
                }
            }
            groups.append(group);
        }
        std::stable_sort(groups.begin(), groups.end(), [](const QStringList &a, const QStringList &b) {
            return a.size() > b.size();
        });
        const int columns = qMin(4, qCeil(qSqrt(groups.size())));
        QList<int> nextRows(columns, 68);
        for (const auto &group : groups) {
            const auto shortest = std::min_element(nextRows.begin(), nextRows.end());
            const int x = 58 + int(shortest - nextRows.begin()) * 372;
            for (const auto &id : group) {
                positions.insert(id, QVariantList{x, *shortest});
                *shortest += 144;
            }
            *shortest += 38;
        }
        commitArrangement(std::move(positions));
        return;
    }
    if (layout == "newest") {
        std::stable_sort(ordered.begin(), ordered.end(), [](const QVariant &a, const QVariant &b) {
            const auto left = a.toMap();
            const auto right = b.toMap();
            const bool leftSession = left.value("kind").toString().isEmpty();
            const bool rightSession = right.value("kind").toString().isEmpty();
            if (leftSession != rightSession)
                return leftSession;
            return left.value("createdAt").toLongLong() > right.value("createdAt").toLongLong();
        });
    }
    if (layout == "map" || layout == "list" || layout == "activity" || layout == "newest") {
        if (layout == "activity") {
            const auto rank = [](const QVariantMap &node) {
                const auto state = node.value("workerState", node.value("activityState")).toString();
                return (state == "working" || state == "cpu-active") ? 0 : node.value("kind").toString().isEmpty() ? 1 : 2;
            };
            std::stable_sort(ordered.begin(), ordered.end(), [&rank](const QVariant &left, const QVariant &right) {
                return rank(left.toMap()) < rank(right.toMap());
            });
            int offset = 0;
            int previousRank = 0;
            int row = 0;
            for (const auto &entry : ordered) {
                const auto node = entry.toMap();
                const auto currentRank = rank(node);
                if (currentRank != previousRank) {
                    if (offset)
                        row += (offset + 3) / 4 + 1;
                    previousRank = currentRank;
                    offset = 0;
                }
                positions.insert(node.value("id").toString(),
                                 QVariantList{58 + (offset % 4) * 277, 68 + (row + offset / 4) * 143});
                ++offset;
            }
        } else {
            const int columns = layout == "list" ? 1 : qCeil(qSqrt(ordered.size() * 0.9));
            for (int index = 0; index < ordered.size(); ++index) {
                const int row = index / columns;
                const int inRow = qMin(columns, int(ordered.size()) - row * columns);
                const double x = 58 + (index % columns + (columns - inRow) / 2.0) * 277;
                positions.insert(ordered[index].toMap().value("id").toString(), QVariantList{x, 68 + row * 143});
            }
        }
        commitArrangement(std::move(positions));
        return;
    }

    QHash<QString, QStringList> children;
    QSet<QString> ids;
    for (const auto &item : ordered)
        ids.insert(item.toMap().value("id").toString());
    QStringList roots;
    for (const auto &item : ordered) {
        const auto node = item.toMap();
        const auto id = node.value("id").toString();
        const auto parent = node.value("parent").toString();
        if (ids.contains(parent) && parent != id)
            children[parent].append(id);
        else
            roots.append(id);
    }

    QSet<QString> visited;
    int row = 0;
    int groupGap = 0;
    std::function<void(const QString &, int)> placeTree = [&](const QString &id, int depth) {
        if (visited.contains(id))
            return;
        visited.insert(id);
        const int first = row;
        for (const auto &child : children.value(id))
            placeTree(child, depth + 1);
        if (first == row)
            ++row;
        const double center = (first + row - 1) / 2.0;
        positions.insert(id, QVariantList{58 + depth * 277, 68 + center * 143 + groupGap});
    };
    QString previousProvider;
    for (const auto &id : roots) {
        const auto provider = agent(id).value("name").toString();
        if (byProvider && !previousProvider.isEmpty() && previousProvider != provider)
            groupGap += 52;
        previousProvider = provider;
        placeTree(id, 0);
    }
    for (const auto &item : ordered)
        placeTree(item.toMap().value("id").toString(), 0);
    commitArrangement(std::move(positions));
}

void Backend::commitArrangement(QVariantMap positions)
{
    if (positions == m_positions)
        return;
    if (m_newestLayout)
        m_positions = std::move(positions);
    else
        m_previousLayout = std::exchange(m_positions, positions);
    applyDiscovery(m_agents);
    saveGraph();
    emit arrangementChanged();
}

void Backend::setNewestLayout(bool enabled)
{
    if (m_newestLayout == enabled)
        return;
    m_newestLayout = enabled;
    if (enabled) {
        m_beforeNewest = m_positions;
        arrange(false, "newest");
    } else {
        for (auto it = m_beforeNewest.cbegin(); it != m_beforeNewest.cend(); ++it)
            m_positions.insert(it.key(), it.value());
        m_beforeNewest.clear();
        applyDiscovery(m_agents);
        saveGraph();
    }
}

QVariantMap Backend::graphLayoutSnapshot() const
{
    auto snapshot = m_newestLayout ? m_beforeNewest : m_positions;
    for (const auto &id : m_privateIds)
        snapshot.remove(id);
    return snapshot;
}

void Backend::restoreGraphLayout(const QVariantMap &snapshot)
{
    auto positions = m_positions;
    for (auto it = snapshot.cbegin(); it != snapshot.cend(); ++it) {
        if (m_privateIds.contains(it.key()) || !positions.contains(it.key()))
            continue;
        const auto point = it.value().toList();
        if (point.size() != 2)
            continue;
        bool validX = false;
        bool validY = false;
        const auto x = point[0].toDouble(&validX);
        const auto y = point[1].toDouble(&validY);
        if (validX && validY && std::isfinite(x) && std::isfinite(y))
            positions.insert(it.key(), QVariantList{x, y});
    }
    commitArrangement(std::move(positions));
}

void Backend::resetArrange()
{
    if (m_agents.isEmpty())
        return;
    const auto before = m_positions;
    for (const auto &entry : std::as_const(m_agents))
        m_positions.remove(entry.toMap().value("id").toString());
    applyDiscovery(m_agents);
    if (m_positions != before) {
        m_previousLayout = before;
        emit arrangementChanged();
    }
}

void Backend::undoArrange()
{
    if (!canUndoArrange())
        return;
    for (auto entry = m_previousLayout.cbegin(); entry != m_previousLayout.cend(); ++entry)
        m_positions.insert(entry.key(), entry.value());
    m_previousLayout.clear();
    applyDiscovery(m_agents);
    saveGraph();
    emit arrangementChanged();
}

void Backend::runDemoWorker()
{
    if (!m_demo || m_demoWorkerRunning)
        return;
    const QString id = "demo-probe";
    auto nodes = m_agents;
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&id](const QVariant &node) {
        return node.toMap().value("id").toString() == id;
    }), nodes.end());
    nodes << QVariantMap{{"id", id}, {"kind", "worker"}, {"createdAt", QDateTime::currentSecsSinceEpoch()}, {"provider", "codex"}, {"name", tr("project-probe")},
                         {"project", "api-service"}, {"cwd", "/work/api-service"},
                         {"parent", "demo-a"}, {"workerState", "working"}};
    m_demoWorkerRunning = true;
    m_demoActivity = tr("01  Worker spawned by Codex.\n02  Reading project metadata…");
    applyDiscovery(nodes);
    emit demoWorkerChanged();
    emit sessionStarted(id);

    QTimer::singleShot(1450, this, [this, id] {
        m_demoActivity += tr("\n03  Found the project title in README.md.\n04  Returning the result to the parent…");
        emit threadInspected(id, m_demoActivity);
    });
    QTimer::singleShot(3100, this, [this, id] {
        auto nodes = m_agents;
        for (auto &item : nodes) {
            auto node = item.toMap();
            if (node.value("id").toString() == id) {
                node.insert("workerState", "done");
                item = node;
                break;
            }
        }
        m_demoWorkerRunning = false;
        m_demoActivity += tr("\n\nDONE  api-service · project identified · no files changed");
        applyDiscovery(nodes);
        emit threadInspected(id, m_demoActivity);
        emit demoWorkerChanged();
    });
}

void Backend::renameAgent(const QString &id, const QString &title)
{
    if (agent(id).isEmpty())
        return;
    const auto cleaned = sanitized(title).simplified().left(80);
    if (cleaned.isEmpty())
        m_titles.remove(id);
    else
        m_titles.insert(id, cleaned);
    applyDiscovery(m_agents);
    saveGraph();
}

void Backend::closeAgent(const QString &id)
{
    const auto selected = agent(id);
    if (selected.isEmpty() || selected.contains("kind"))
        return;
    if (m_demo) {
        auto nodes = m_agents;
        nodes.erase(std::remove_if(nodes.begin(), nodes.end(), [&id](const QVariant &item) {
            const auto node = item.toMap();
            return node.value("id").toString() == id || node.value("parent").toString() == id;
        }), nodes.end());
        applyDiscovery(nodes);
        setMessage(tr("Demo agent closed."));
        return;
    }
    run([selected] {
        const auto error = stopAgent(selected);
        return error.isEmpty() ? QVariantMap{{"refresh", true}, {"message", tr("Stop requested. The node disappears when the agent exits.")}}
                               : failure(error);
    });
}

void Backend::removeAgents(const QStringList &ids)
{
    if (busy())
        return;
    QVariantList sessions;
    const QSet<QString> selected(ids.cbegin(), ids.cend());
    int workers = 0;
    for (const auto &entry : std::as_const(m_agents)) {
        const auto node = entry.toMap();
        const auto id = node.value("id").toString();
        if (!selected.contains(id))
            continue;
        if (node.value("kind") == "worker") {
            m_hiddenWorkers.insert(id);
            if (m_demo)
                m_demoHiddenWorkers.append(node);
            ++workers;
        } else if (!node.contains("kind")) {
            sessions.append(node);
        }
    }
    if (workers) {
        applyDiscovery(m_agents);
        saveGraph();
    }
    if (m_demo) {
        for (const auto &entry : std::as_const(sessions))
            closeAgent(entry.toMap().value("id").toString());
        return;
    }
    if (sessions.isEmpty()) {
        if (workers)
            setMessage(tr("Hid %n worker(s).", nullptr, workers));
        return;
    }
    run([sessions, workers] {
        int signalled = 0;
        QStringList errors;
        for (const auto &entry : sessions) {
            const auto node = entry.toMap();
            const auto error = stopAgent(node);
            if (error.isEmpty())
                ++signalled;
            else
                errors.append(displayName(node) + " — " + error);
        }
        auto message = tr("Stop requested for %1 session(s). Hid %2 worker(s).").arg(signalled).arg(workers);
        if (!errors.isEmpty())
            message += " " + tr("%1 failed. %2").arg(errors.size()).arg(errors.first());
        return QVariantMap{{"refresh", true}, {"message", message}};
    });
}

void Backend::restoreHiddenWorkers()
{
    if (m_hiddenWorkers.isEmpty())
        return;
    m_hiddenWorkers.clear();
    if (m_demo) {
        applyDiscovery(m_agents + std::exchange(m_demoHiddenWorkers, {}));
        return;
    }
    saveGraph();
    emit agentsChanged();
    refresh();
}

void Backend::place(const QString &id, double x, double y)
{
    if (agent(id).isEmpty() || !std::isfinite(x) || !std::isfinite(y))
        return;
    m_positions.insert(id, QVariantList{x, y});
    applyDiscovery(m_agents);
    saveGraph();
}

void Backend::link(const QString &source, const QString &target)
{
    if (source == target || agent(source).isEmpty() || agent(target).isEmpty()
            || m_privateIds.contains(source) || m_privateIds.contains(target))
        return;
    const QVariantMap wire{{"source", source}, {"target", target}};
    if (m_wires.contains(wire))
        return;
    m_wires << wire;
    saveGraph();
    emit wiresChanged();
}

void Backend::unlink(const QString &source, const QString &target)
{
    if (m_wires.removeAll(QVariantMap{{"source", source}, {"target", target}})) {
        auto drafts = m_contextDrafts.value(source).toMap();
        drafts.remove(target);
        if (drafts.isEmpty())
            m_contextDrafts.remove(source);
        else
            m_contextDrafts.insert(source, drafts);
        saveGraph();
        emit wiresChanged();
    }
}

QVariant Backend::contextDraft(const QString &source, const QString &target) const
{
    if (m_privateIds.contains(source) || m_privateIds.contains(target))
        return {};
    return m_contextDrafts.value(source).toMap().value(target);
}

void Backend::saveContextDraft(const QString &source, const QString &target, const QString &text)
{
    if (source.isEmpty() || target.isEmpty() || m_privateIds.contains(source) || m_privateIds.contains(target))
        return;
    if (!m_demo && !m_wires.contains(QVariantMap{{"source", source}, {"target", target}}))
        return;
    auto drafts = m_contextDrafts.value(source).toMap();
    if (drafts.contains(target) && drafts.value(target).toString() == text)
        return;
    drafts.insert(target, text);
    m_contextDrafts.insert(source, drafts);
    if (!m_demo)
        m_settings.setValue("contextDrafts", m_contextDrafts);
}

void Backend::saveGraph()
{
    if (!m_demo) {
        auto positions = m_positions;
        if (m_newestLayout) {
            for (auto it = m_beforeNewest.cbegin(); it != m_beforeNewest.cend(); ++it)
                positions.insert(it.key(), it.value());
        }
        auto titles = m_titles;
        for (const auto &id : m_privateIds) {
            positions.remove(id);
            titles.remove(id);
        }
        m_settings.setValue("positions", positions);
        m_settings.setValue("hiddenWorkers", QStringList(m_hiddenWorkers.cbegin(), m_hiddenWorkers.cend()));
        m_settings.setValue("titles", titles);
        m_settings.setValue("sessionAvatars", m_sessionAvatars);
        m_settings.setValue("tracked", m_tracked);
        m_settings.setValue("wires", m_wires);
        m_settings.setValue("contextDrafts", m_contextDrafts);
        m_settings.setValue("codexSessionIds", m_codexSessionIds);
        m_settings.setValue("confirmedCodexSessionIds", m_confirmedCodexSessionIds);
        m_settings.sync();
        if (m_settings.status() != QSettings::NoError)
            setMessage(tr("Could not save the graph layout."));
    }
}

void Backend::setMessage(const QString &text)
{
    if (m_message == text)
        return;
    m_message = text;
    emit messageChanged();
}

void Backend::run(Work work)
{
    if (busy()) {
        setMessage(tr("Another terminal operation is in progress. Try again when it finishes."));
        return;
    }
    m_actionBusy = true;
    m_action.setFuture(QtConcurrent::run(std::move(work)));
    emit busyChanged();
}

void Backend::requestTerminalFrames(const QStringList &ids, const QString &view, const QStringList &missing)
{
    if (ids.isEmpty()) {
        if (view == m_frameView) {
            m_visibleFrames.clear();
            m_pendingPaneFrames.clear();
            m_pendingWindowFrames.clear();
            if (m_windowFramesBusy)
                m_windowFrames.cancel();
            if (m_paneFramesBusy)
                m_paneFrames.cancel();
        }
        return;
    }
    if (m_demo) {
        const QVariantMap demoFrames{
            {"demo-a", tr("\x1b[38;5;208m◆ Codex\x1b[0m  ~/work/api-service\n\n"
                          "> Implement the session cache.\n"
                          "  Read   src/session/cache.ts\n"
                          "  Edit   src/session/cache.ts\n"
                          "  Run    npm test -- session-cache\n\n"
                          "\x1b[32m✓  24 tests passed\x1b[0m\n"
                          "   Ready for review.\n\n> ▌")},
            {"demo-b", tr("\x1b[38;5;214m✳ Claude Code\x1b[0m  ~/work/api-service\n\n"
                          "> Record the cache changes in the work log.\n"
                          "  + Added TTL and explicit invalidation.\n"
                          "  + Documented the cache key format.\n"
                          "  + Included the verification result.\n\n"
                          "\x1b[32m✓  WORK_LOG.md updated\x1b[0m\n\n> ▌")},
            {"demo-c", tr("\x1b[38;5;177m■ OpenCode\x1b[0m  ~/work/ui-kit\n\n"
                          "> Review keyboard navigation in the inspector.\n"
                          "  Inspect  src/Inspector.qml\n"
                          "  Check    focus routing\n"
                          "  Check    Escape dismissal\n\n"
                          "\x1b[38;5;214m!  One focus issue recorded\x1b[0m\n\n> ▌")}
        };
        QVariantMap frames;
        for (const auto &id : ids)
            if (demoFrames.contains(id))
                frames.insert(id, demoFrames.value(id));
        emit terminalFramesReady(frames);
        return;
    }

    const bool viewChanged = view != m_frameView;
    m_frameView = view;
    QStringList panes, windows, visible;
    QSet<QString> seen;
    for (const auto &id : ids) {
        if (seen.contains(id) || m_privateIds.contains(id))
            continue;
        const auto node = agent(id);
        if (node.value("pid").toInt() <= 0)
            continue;
        seen.insert(id);
        visible.append(id);
        (node.value("pane").toString().isEmpty() ? windows : panes).append(id);
        if (visible.size() == 64)
            break;
    }
    m_visibleFrames = visible;
    QVariantMap retained;
    for (const auto &id : viewChanged ? visible : missing) {
        const auto cached = m_lastFrames.constFind(id);
        if (seen.contains(id) && cached != m_lastFrames.cend())
            retained.insert(id, cached.value());
    }
    if (!retained.isEmpty())
        emit terminalFramesReady(retained);
    m_pendingPaneFrames = panes;
    m_pendingWindowFrames = windows;
    startFrameRefresh();
}

void Backend::startFrameRefresh()
{
    const auto targets = [this](QStringList &pending) {
        QList<QVariantMap> result;
        for (const auto &id : std::exchange(pending, {})) {
            auto node = agent(id);
            if (node.isEmpty())
                continue;
            const auto previous = m_lastFrames.value(id).toMap();
            node.insert("knownWindowAddress", previous.value("windowAddress"));
            node.insert("knownWindowId", previous.value("windowId"));
            result.append(std::move(node));
        }
        return result;
    };
    if (!m_paneFramesBusy && !m_pendingPaneFrames.isEmpty()) {
        const auto panes = targets(m_pendingPaneFrames);
        if (!panes.isEmpty()) {
            m_paneFramesBusy = true;
            m_paneFrames.setFuture(QtConcurrent::mapped(&m_framePool, panes, capturePaneFrame));
        }
    }
    if (!m_windowFramesBusy && !m_pendingWindowFrames.isEmpty()) {
        const auto now = m_frameClock.elapsed();
        if (m_windowRefreshTimes.size() > 128)
            m_windowRefreshTimes.removeIf([now](auto it) { return now - it.value() >= 3500; });
        const auto windows = targets(m_pendingWindowFrames);
        QList<QVariantMap> due;
        for (const auto &node : windows) {
            const auto last = m_windowRefreshTimes.constFind(node.value("id").toString());
            if (last == m_windowRefreshTimes.cend() || now - last.value() >= 3500)
                due.append(node);
        }
        if (!due.isEmpty()) {
            m_windowFramesBusy = true;
            m_windowFrames.setFuture(QtConcurrent::run(captureWindowFrames, due));
        }
    }
}

void Backend::publishFrames(const QVariantMap &frames)
{
    QVariantMap updates;
    for (auto it = frames.cbegin(); it != frames.cend(); ++it) {
        if (it.value().typeId() == QMetaType::QVariantMap)
            m_windowRefreshTimes.insert(it.key(), m_frameClock.elapsed());
        if (!m_visibleFrames.contains(it.key()))
            continue;
        const auto previous = m_lastFrames.value(it.key());
        const auto incoming = it.value().toMap();
        const auto oldFrame = previous.toMap();
        // Keep the most recent image when capture temporarily fails for the same window.
        const auto error = incoming.value("previewError").toString();
        const bool sameWindow = !incoming.value("windowAddress").toString().isEmpty()
            && incoming.value("windowAddress") == oldFrame.value("windowAddress")
            && (incoming.value("windowId").toString().isEmpty()
                || incoming.value("windowId") == oldFrame.value("windowId"));
        if (!oldFrame.value("frameId").toString().isEmpty()
                && (error == "desktop" || (error == "capture" && sameWindow)))
            continue;
        const auto frameId = incoming.value("frameId").toString();
        const bool same = frameId.isEmpty() ? previous == it.value()
            : previous.toMap().value("frameId").toString() == frameId
                && previous.toMap().value("windowAddress") == it.value().toMap().value("windowAddress");
        if (!same) {
            m_lastFrames.insert(it.key(), it.value());
            m_frameOrder.removeAll(it.key());
            m_frameOrder.append(it.key());
            if (m_frameOrder.size() > 32) {
                const auto expired = m_frameOrder.takeFirst();
                m_lastFrames.remove(expired);
                m_windowRefreshTimes.remove(expired);
            }
            updates.insert(it.key(), it.value());
        }
    }
    if (!updates.isEmpty())
        emit terminalFramesReady(updates);
}

bool Backend::hasWindowFrame(const QString &id) const
{
    return !m_privateIds.contains(id) && !agent(id).isEmpty()
        && !m_lastFrames.value(id).toMap().value("windowImage").value<QImage>().isNull();
}

bool Backend::renderWindowFrame(const QString &id, QObject *surface) const
{
    auto *terminal = qobject_cast<Terminal *>(surface);
    if (!terminal || !hasWindowFrame(id))
        return false;
    terminal->showWindowImage(m_lastFrames.value(id).toMap().value("windowImage"));
    return true;
}

void Backend::paneHistory(const QString &id)
{
    const auto node = agent(id);
    const auto pane = node.value("pane").toString();
    if (m_demo || pane.isEmpty() || m_privateIds.contains(id))
        return;
    run([node, pane, id] {
        if (!isSameProcess(node))
            return failure(tr("The agent has exited."));
        const bool herdr = node.value("transport") == "herdr";
        const auto output = herdr
            ? readHerdrPane(node, pane, {"--source", "recent-unwrapped", "--lines", "600", "--format", "text"}, 2200)
            : tmuxCommand(node, {"capture-pane", "-p", "-J", "-S", "-600", "-t", pane});
        if (!output.ok)
            return failure(tr("Could not load terminal history. %1").arg(output.error));
        return QVariantMap{{"source", id}, {"history", sanitized(output.output)}};
    });
}

void Backend::inspectThread(const QString &id)
{
    const auto node = agent(id);
    if (m_demo) {
        emit threadInspected(id, id == "demo-probe" ? m_demoActivity
            : tr("Reviewed the API migration. Integration checks passed. The retry policy needs a decision."));
        return;
    }
    if (node.value("kind").toString().isEmpty())
        return;
    const auto path = node.value("rollout").toString();
    if (m_activityBusy) {
        m_requestedActivity = id;
        return;
    }
    m_activityBusy = true;
    m_activity.setFuture(QtConcurrent::run([id, path] {
        return QVariantMap{{"source", id}, {"activity", sanitized(codexThreadActivity(path))}};
    }));
}

void Backend::capture(const QString &source)
{
    const auto current = agent(source);
    if (current.isEmpty() || m_privateIds.contains(source))
        return;
    if (m_demo) {
        emit captured(source, tr("The API migration is complete. All 24 integration checks passed. "
                                 "Review the timeout policy before merging."));
        return;
    }
    const auto pane = current.value("pane").toString();
    if (current.contains("rollout")) {
        const auto path = current.value("rollout").toString();
        run([source, path] {
            return QVariantMap{{"source", source}, {"context", sanitized(codexThreadActivity(path))}};
        });
        return;
    }
    if (pane.isEmpty()) {
        setMessage(tr("Paste or write context from this agent’s terminal into the editor."));
        return;
    }
    run([source, current, pane] {
        if (!isSameProcess(current, true))
            return failure(tr("The source agent is no longer in the pane foreground."));
        const bool herdr = current.value("transport") == "herdr";
        const auto output = herdr
            ? readHerdrPane(current, pane, {"--source", "recent-unwrapped", "--lines", "55", "--format", "text"}, 1800)
            : tmuxCommand(current, {"capture-pane", "-p", "-J", "-S", "-55", "-t", pane});
        if (!output.ok)
            return failure(tr("Could not read the source pane. %1").arg(output.error));
        const auto context = sanitized(output.output);
        if (context.isEmpty())
            return failure(tr("The source pane returned no readable text."));
        return QVariantMap{{"source", source}, {"context", context},
                           {"message", tr("Captured recent terminal output. Review it before sharing.")}};
    });
}

void Backend::copyContext(const QString &source, const QString &text)
{
    if (sanitized(text).isEmpty())
        return;
    QGuiApplication::clipboard()->setText(contextMessage(displayName(agent(source)), text));
    setMessage(tr("Context copied. Paste it into the destination agent."));
}

void Backend::pasteContext(const QString &source, const QString &target, const QString &text)
{
    const auto destination = agent(target);
    if (!m_wires.contains(QVariantMap{{"source", source}, {"target", target}}) || sanitized(text).isEmpty())
        return;
    const auto pane = destination.value("pane").toString();
    if (m_demo || pane.isEmpty()) {
        copyContext(source, text);
        return;
    }
    pasteInto(destination, contextMessage(displayName(agent(source)), text));
}

void Backend::prepareDelegation(const QString &id, const QString &task)
{
    const auto destination = agent(id);
    const auto prompt = sanitized(task);
    if (m_demo || m_privateIds.contains(id) || destination.value("provider") != "codex" || destination.contains("kind") || prompt.isEmpty())
        return;
    auto payload = tr("Use a Codex subagent to perform this task. Wait for the subagent and summarize the result: %1")
        .arg(prompt);
    {
        const auto ref = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto now = QDateTime::currentSecsSinceEpoch();
        for (auto it = m_pendingDelegations.begin(); it != m_pendingDelegations.end();) {
            const auto saved = it.value().toMap();
            if (saved.value("expires").toLongLong() <= now || saved.value("agent") == id)
                it = m_pendingDelegations.erase(it);
            else
                ++it;
        }
        m_pendingDelegations.insert(ref, QVariantMap{{"agent", id}, {"expires", now + 86400}});
        m_settings.setValue("pendingDelegations", m_pendingDelegations);
        payload += " [RelayGrid task " + ref + ']';
    }
    if (destination.value("pane").toString().isEmpty()) {
        QGuiApplication::clipboard()->setText(payload);
        setMessage(tr("Delegation prompt copied. Paste it into Codex when ready."));
        return;
    }
    pasteInto(destination, payload);
}

void Backend::pasteInto(const QVariantMap &destination, QString payload)
{
    const auto pane = destination.value("pane").toString();
    // Use a single line so a terminal without bracketed paste cannot submit a turn.
    payload.replace(QRegularExpression("[\\r\\n\\t\\x{2028}\\x{2029}]+"), " ");
    run([destination, pane, payload] {
        if (!isSameProcess(destination, true))
            return failure(tr("The destination agent is no longer in the pane foreground."));
        if (destination.contains("avatar") && destination.value("transport") == "tmux") {
            const auto identity = tmuxCommand(destination, {"display-message", "-p", "-t", pane,
                "#{session_name}\t#{pane_pid}\t#{pane_tty}"}, 750);
            const auto fields = identity.output.trimmed().split('\t');
            const auto pid = destination.value("pid").toInt();
            const auto tty = processInfo(pid).tty;
            if (!identity.ok || fields.size() != 3 || fields[0] != destination.value("tmuxSessionName").toString()
                    || (fields[1].toInt() != pid && (tty.isEmpty() || fields[2] != tty))
                    || !isSameProcess(destination, true)) {
                return failure(tr("The saved agent no longer owns that tmux pane."));
            }
        }
        const auto result = destination.value("transport") == "herdr"
            ? command("herdr", {"pane", "send-text", pane, payload}, 1800, herdrEnvironment(destination))
            : tmuxCommand(destination, {"send-keys", "-t", pane, "-l", "--", payload});
        return failure(result.ok ? tr("Draft placed in the terminal input. Review it there before pressing Enter.")
                                 : tr("Could not place context. %1").arg(result.error));
    });
}

void Backend::resolveApproval(const QString &id, const QString &fingerprint, bool approve)
{
    const auto node = agent(id);
    if (fingerprint.isEmpty() || node.value("approval").toMap().value("fingerprint") != fingerprint)
        return;
    if (m_demo) {
        auto updated = m_agents;
        for (auto &entry : updated) {
            auto agent = entry.toMap();
            if (agent.value("id") == id) {
                agent.remove("approval");
                entry = agent;
            }
        }
        applyDiscovery(std::move(updated));
        return;
    }
    run([node, fingerprint, approve] {
        const auto current = readPaneApproval(node);
        if (current.fingerprint != fingerprint)
            return QVariantMap{{"message", tr("The approval prompt changed. Review the current request.")}, {"refresh", true}};
        const bool codex = node.value("provider") == "codex";
        if (approve && !codex && current.selection != 1) {
            for (int index = 1; index < current.selection; ++index) {
                if (!sendApprovalKey(node, "Up").ok)
                    return failure(tr("Could not select the approval option. Use the original terminal."));
            }
            const auto selected = readPaneApproval(node);
            if (selected.fingerprint != fingerprint || selected.selection != 1)
                return failure(tr("Could not confirm the selected option. Review it in the terminal."));
        }
        const auto sent = sendApprovalKey(node, approve ? (codex ? "y" : "Enter") : "Esc");
        return QVariantMap{{"message", sent.ok ? tr("Sent the approval response.")
                                               : tr("Could not send the response. Use the original terminal.")},
                           {"refresh", true}};
    });
}

QVariantMap Backend::terminalTarget(const QString &id) const
{
    const auto current = agent(id);
    if (m_demo || current.value("pane").toString().isEmpty() || !isSameProcess(current, true))
        return {};
    QVariantMap result{{"pane", current.value("pane")}, {"transport", current.value("transport")}};
    if (current.value("transport") == "herdr") {
        result.insert("session", current.value("session"));
        result.insert("socket", current.value("socket"));
    } else {
        result.insert("session", current.value("tmuxSessionId"));
        result.insert("socket", current.value("socket"));
    }
    return result;
}

void Backend::requestWindowPreviewPermission()
{
#ifdef Q_OS_MACOS
    if (!macRequestCaptureAccess())
        setMessage(tr("Allow RelayGrid in System Settings → Privacy & Security → Screen Recording."));
    else
        setMessage(tr("Screen Recording is available. Reopen RelayGrid if macOS requests it."));
#endif
}

void Backend::focusTerminal(const QString &id, const QString &address)
{
    const auto current = agent(id);
    if (m_demo || current.isEmpty() || !current.value("pane").toString().isEmpty())
        return;
    if (m_focusBusy) {
        m_focusQueuedId = id;
        m_focusQueuedAddress = address;
        return;
    }
    m_focusBusy = true;
    m_focus.setFuture(QtConcurrent::run([current, address] {
        if (!isSameProcess(current))
            return tr("The agent has exited.");
#ifdef Q_OS_MACOS
        const auto client = terminalWindow(current, macDesktopWindows());
        if (client.isEmpty() || (!address.isEmpty() && client.value("address") != address))
            return tr("Use the original terminal. RelayGrid could not verify a unique macOS window.");
        // The watcher activates AppKit on the GUI thread.
        return QString::number(client.value("pid").toInt());
#else
        const auto windows = command("hyprctl", {"-j", "clients"}, 900);
        if (!windows.ok)
            return tr("Use the original terminal window. RelayGrid could not query the desktop.");
        const auto clients = QJsonDocument::fromJson(windows.output.toUtf8()).array();
        const bool hasPreview = validWindowAddress(address);
        QString nearest;
        for (int pid = current.value("pid").toInt(); pid > 1;) {
            QStringList addresses;
            for (const auto &entry : clients) {
                const auto client = entry.toObject();
                const auto candidate = client.value("address").toString();
                if (client.value("pid").toInt() == pid && validWindowAddress(candidate)
                        && client.value("mapped").toBool(true))
                    addresses << candidate;
            }
            if (hasPreview && addresses.contains(address))
                return focusWindow(address);
            if (nearest.isEmpty() && !addresses.isEmpty()) {
                if (addresses.size() == 1)
                    nearest = addresses.first();
                else if (!hasPreview)
                    return tr("Several terminal windows match this agent. Select the original window in the desktop switcher.");
            }
            if (!hasPreview && !nearest.isEmpty())
                return focusWindow(nearest);
            const int parent = processInfo(pid).parent;
            if (parent == pid)
                break;
            pid = parent;
        }
        if (hasPreview)
            return tr("The preview window changed. Click its refreshed preview to focus it.");
        return tr("No unique window was found for this agent. Use the original terminal.");
#endif
    }));
}

void Backend::openPane(const QString &id)
{
    const auto current = agent(id);
    const auto pane = current.value("pane").toString();
    if (m_demo || m_privateIds.contains(id) || !isSameProcess(current))
        return;
    if (pane.isEmpty()) {
        focusTerminal(id, {});
        return;
    }
    run([pane, current] {
        const bool herdr = current.value("transport") == "herdr";
        const QString program = herdr ? "herdr" : "tmux";
        QStringList arguments;
        const auto environment = herdr ? herdrEnvironment(current) : QProcessEnvironment();
        if (herdr) {
            arguments = {"agent", "attach", pane};
        } else {
            const auto session = tmuxCommand(current, {"display-message", "-p", "-t", pane, "#{session_id} #{window_id}"});
            const auto ids = session.output.trimmed().split(' ');
            if (!session.ok || ids.size() != 2 || !ids[0].startsWith('$') || !ids[1].startsWith('@')
                    || !tmuxCommand(current, {"select-window", "-t", ids[0] + ":" + ids[1]}).ok
                    || !tmuxCommand(current, {"select-pane", "-t", pane}).ok)
                return failure(tr("The tmux pane is no longer available."));
            arguments = tmuxArgs(current.value("socket").toString(), {"attach-session", "-t", ids[0]});
        }
#ifdef Q_OS_MACOS
        const auto executable = QStandardPaths::findExecutable(program);
        if (executable.isEmpty())
            return failure(tr("The terminal multiplexer is no longer available."));
        QTemporaryFile launcher(QDir::tempPath() + "/RelayGrid-XXXXXX.command");
        if (!launcher.open() || !launcher.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
            return failure(tr("Could not prepare a Terminal launcher."));
        QString script = "#!/bin/sh\n/bin/rm -f \"$0\"\n";
        for (const auto &name : {"HERDR_SOCKET_PATH", "HERDR_SESSION"}) {
            if (environment.contains(name))
                script += QString("export %1=%2\n").arg(name, shellQuote(environment.value(name)));
        }
        script += "exec " + shellQuote(executable);
        for (const auto &argument : arguments)
            script += " " + shellQuote(argument);
        script += '\n';
        const auto data = script.toUtf8();
        if (launcher.write(data) != data.size() || !launcher.flush())
            return failure(tr("Could not write the Terminal launcher."));
        launcher.close();
        const bool opened = command("/usr/bin/open", {"-b", "com.apple.Terminal", launcher.fileName()}).ok;
        launcher.setAutoRemove(!opened);
#else
        const auto xdgTerminal = QStandardPaths::findExecutable("xdg-terminal-exec");
        const auto terminal = xdgTerminal.isEmpty()
            ? QStandardPaths::findExecutable("x-terminal-emulator") : xdgTerminal;
        if (terminal.isEmpty())
            return failure(tr("No system terminal launcher was found."));
        QProcess process;
        process.setProgram(terminal);
        process.setArguments(QStringList{xdgTerminal.isEmpty() ? "-e" : "--", program} + arguments);
        if (!environment.isEmpty())
            process.setProcessEnvironment(environment);
        const bool opened = process.startDetached();
#endif
        return failure(opened ? tr("Opened the agent in your terminal.")
                              : tr("Could not open the system terminal."));
    });
}

namespace {
bool validModel(const QString &model)
{
    static const QRegularExpression identifier(R"(^[a-zA-Z0-9][a-zA-Z0-9._:/@+-]{0,159}$)");
    return model.isEmpty() || identifier.match(model).hasMatch();
}

QVariantList codexModels(const QString &program, const QString &directory)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, {"app-server", "--listen", "stdio://"});
    QElapsedTimer timeout;
    timeout.start();
    if (!process.waitForStarted(1000))
        return {};

    const auto send = [&process](const QJsonObject &message) {
        process.write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n');
    };
    const auto receive = [&process, &timeout](int id) {
        while (timeout.elapsed() < 5000) {
            while (process.canReadLine()) {
                const auto reply = QJsonDocument::fromJson(process.readLine()).object();
                if (reply.value("id").toInt(-1) == id)
                    return reply.value("result").toObject();
            }
            if (!process.waitForReadyRead(qMax(0, 5000 - static_cast<int>(timeout.elapsed())))
                && !process.canReadLine())
                break;
        }
        return QJsonObject{};
    };

    send({{"id", 1}, {"method", "initialize"}, {"params", QJsonObject{
        {"clientInfo", QJsonObject{{"name", "relaygrid"}, {"version", "1.0"}}}}}});
    QVariantList models;
    if (!receive(1).isEmpty()) {
        send({{"method", "initialized"}});
        QString cursor;
        int id = 2;
        do {
            QJsonObject params{{"includeHidden", false}, {"limit", 100}};
            if (!cursor.isEmpty())
                params.insert("cursor", cursor);
            send({{"id", id}, {"method", "model/list"}, {"params", params}});
            const auto result = receive(id++);
            for (const auto &row : result.value("data").toArray()) {
                const auto item = row.toObject();
                const auto model = item.value("model").toString();
                if (model.isEmpty() || !validModel(model) || item.value("hidden").toBool())
                    continue;
                const auto name = item.value("displayName").toString(model);
                models.append(QVariantMap{{"label", name}, {"value", model}});
            }
            const auto next = result.value("nextCursor").toString();
            if (next == cursor)
                break;
            cursor = next;
        } while (!cursor.isEmpty() && timeout.elapsed() < 5000);
    }
    process.closeWriteChannel();
    if (!process.waitForFinished(300) && process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(1000);
    }
    return models;
}
}

void Backend::requestModels(int request, const QString &provider, const QString &directory)
{
    const auto program = m_demo || provider != "codex" ? QString{} : agentExecutable(provider);
    const auto path = QDir::cleanPath(directory);
    const auto dir = QDir::isAbsolutePath(path) && QFileInfo(path).isDir() ? path : QDir::homePath();
    auto *watcher = new QFutureWatcher<QVariantList>(this);
    connect(watcher, &QFutureWatcher<QVariantList>::finished, this, [this, watcher, request] {
        emit modelsReady(request, watcher->result());
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([program, dir] {
        return program.isEmpty() ? QVariantList{} : codexModels(program, dir);
    }));
}

void Backend::launchPrivate(const QString &directory, const QString &title, const QString &model)
{
    if (m_demo)
        return;
    const auto codex = agentExecutable("codex");
    const auto dir = QDir::cleanPath(directory.isEmpty() ? QDir::homePath() : directory);
    const auto runtime = privateRuntimeDirectory();
    if (codex.isEmpty() || !QDir::isAbsolutePath(runtime)) {
        setMessage(tr("Private mode requires Codex and a user runtime directory."));
        return;
    }
    if (!QDir::isAbsolutePath(dir) || !QFileInfo(dir).isDir()) {
        setMessage(tr("Enter an existing absolute project directory."));
        return;
    }
    const auto name = sanitized(title).simplified().left(80);
    const auto tool = QCoreApplication::applicationFilePath();
    if (!validModel(model)) {
        setMessage(tr("Enter a valid model ID."));
        return;
    }
    run([codex, dir, runtime, name, tool, model] {
        const auto help = command(codex, {"exec", "--help"}, 1600);
        if (!help.ok || !help.output.contains("--ephemeral"))
            return failure(tr("This Codex version does not support private execution."));
        const auto session = "relay-private-" + QUuid::createUuid().toString(QUuid::Id128).left(8);
        const auto socket = QDir(runtime).filePath("relaygrid-private.sock");
        QStringList args{"-S", socket, "-f", "/dev/null",
            "start-server", ";", "set-option", "-g", "history-limit", "0", ";",
            "new-session", "-d", "-s", session, "-c", dir, "--", "/usr/bin/env", tool, "--private-codex", codex};
        if (!model.isEmpty())
            args << model;
        const auto result = command("tmux", args, 1600);
        if (!result.ok)
            return failure(tr("Could not start the private terminal. %1").arg(result.error));
        return QVariantMap{{"sessionStarted", session}, {"title", name},
                           {"message", tr("Private Codex started. Local session history and memory are off.")}};
    });
}

void Backend::launch(const QString &provider, const QString &directory, const QString &title,
                     const QString &model, int avatar, const QString &context, const QString &source)
{
    if (m_demo)
        return;
    const auto program = agentExecutable(provider);
    if (program.isEmpty()) {
        setMessage(tr("%1 is unavailable on this machine.").arg(providers.value(provider, provider)));
        return;
    }
    const auto dir = QDir::cleanPath(directory.isEmpty() ? QDir::homePath() : directory);
    if (!QDir::isAbsolutePath(dir) || !QFileInfo(dir).isDir()) {
        setMessage(tr("Enter an existing absolute project directory."));
        return;
    }
    const auto name = sanitized(title).simplified().left(80);
    if (!validModel(model)) {
        setMessage(tr("Enter a valid model ID."));
        return;
    }
    auto startupContext = sanitized(context.left(10000));
    QStringList arguments;
    if (!model.isEmpty())
        arguments << "--model" << model;
    if (!startupContext.isEmpty()) {
        if (provider == "opencode") {
            arguments << ("--prompt=" + startupContext);
        } else if (provider == "gemini") {
            arguments << ("--prompt-interactive=" + startupContext);
        } else if (provider == "copilot") {
            arguments << ("--interactive=" + startupContext);
        } else if (provider == "codex" || provider == "claude" || provider == "pi") {
            // These CLIs also interpret these positional values as input sources.
            if ((provider == "codex" && startupContext == "-")
                    || (provider == "pi" && startupContext.startsWith('@')))
                startupContext.prepend(tr("Startup context:\n"));
            arguments << "--" << startupContext;
        } else {
            setMessage(tr("%1 does not support launching with startup context.").arg(providers.value(provider)));
            return;
        }
    }
    run([provider, program, dir, name, avatar, arguments, source] {
        const auto session = QString("relay-%1-%2").arg(provider, QUuid::createUuid().toString(QUuid::Id128).left(8));
        // Keep tmux from interpreting prompt text as a command separator.
        QString script = "exec " + shellQuote(program);
        for (const auto &argument : arguments)
            script += " " + shellQuote(argument);
        const QStringList args{"new-session", "-d", "-s", session, "-c", dir, "--", "/bin/sh", "-c", script};
        const auto result = command("tmux", args);
        if (!result.ok)
            return failure(tr("Could not start the agent. %1").arg(result.error));
        QVariantMap launch{{"sessionStarted", session}, {"title", name},
                           {"message", tr("Started %1 in tmux.").arg(providers.value(provider))}};
        if (avatar >= 0 && avatar < 10) {
            launch.insert("avatar", avatar);
            launch.insert("source", source);
        }
        return launch;
    });
}
