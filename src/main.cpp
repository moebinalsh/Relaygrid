#include "backend.h"
#include "terminal.h"
#include "private-session.h"
#ifdef Q_OS_MACOS
#include "desktop-mac.h"
#endif

#include <QColor>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTimer>

namespace {
#ifdef Q_OS_MACOS
void configureMacToolPath()
{
    // Finder launches use a shorter PATH than a user's interactive shell.
    auto paths = qEnvironmentVariable("PATH", "/usr/bin:/bin:/usr/sbin:/sbin").split(':', Qt::SkipEmptyParts);
    const auto home = QDir::homePath();
    const QStringList toolPaths{home + "/.local/bin", home + "/.local/share/mise/shims",
                                home + "/.cargo/bin", "/opt/homebrew/bin", "/usr/local/bin"};
    for (const auto &path : toolPaths) {
        if (!paths.contains(path) && QDir(path).exists())
            paths.append(path);
    }
    qputenv("PATH", QFile::encodeName(paths.join(':')));
}
#endif

QVariantMap desktopPalette()
{
    QVariantMap palette{
        {"mode", "dark"}, {"accent", QColor("#7aa2f7")}, {"background", QColor("#1a1b26")},
        {"dark_background", QColor("#13141c")}, {"lighter_background", QColor("#24283b")},
        {"foreground", QColor("#a9b1d6")}, {"bright_foreground", QColor("#c0caf5")},
        {"dark_foreground", QColor("#565f89")}, {"selection", QColor("#292e42")},
        {"muted", QColor("#414868")}, {"red", QColor("#f7768e")}, {"green", QColor("#9ece6a")},
        {"yellow", QColor("#e0af68")}, {"blue", QColor("#7aa2f7")}, {"magenta", QColor("#ad8ee6")},
        {"cyan", QColor("#449dab")}
    };
    QFile file(QDir::homePath() + "/.local/state/omarchy/current/theme/colors.toml");
    static const QRegularExpression value(R"re(^\s*([a-z_]+)\s*=\s*["'](#[\da-fA-F]{6}|dark|light)["'])re",
                                          QRegularExpression::MultilineOption);
    if (file.open(QIODevice::ReadOnly)) {
        auto matches = value.globalMatch(QString::fromUtf8(file.read(32768)));
        while (matches.hasNext()) {
            const auto entry = matches.next();
            const auto key = entry.captured(1);
            const auto data = entry.captured(2);
            if (data.startsWith('#'))
                palette.insert(key, QColor(data));
            else if (key == "mode")
                palette.insert(key, data);
        }
    }
    const QStringList colors{
        "dark_background", "red", "green", "yellow", "blue", "magenta", "cyan", "foreground",
        "dark_foreground", "bright_red", "bright_green", "bright_yellow", "bright_blue",
        "bright_magenta", "bright_cyan", "bright_foreground"
    };
    QVariantList terminalColors;
    for (const auto &color : colors) {
        const auto fallback = color.startsWith("bright_") ? palette.value(color.sliced(7)) : QVariant();
        terminalColors << palette.value(color, fallback);
    }
    palette.insert("terminalColors", terminalColors);
    return palette;
}
}

#ifdef Q_OS_LINUX
int printWaylandToplevels();
#endif

int main(int argc, char **argv)
{
    if ((argc == 3 || argc == 4) && QByteArrayView(argv[1]) == "--private-codex") {
        QCoreApplication app(argc, argv);
        return runPrivateCodex(QString::fromLocal8Bit(argv[2]), argc == 4 ? QString::fromLocal8Bit(argv[3]) : QString{});
    }
#ifdef Q_OS_MACOS
    configureMacToolPath();
#endif
#ifdef Q_OS_LINUX
    if (argc == 2 && QByteArrayView(argv[1]) == "--foreign-toplevels")
        return printWaylandToplevels();
    // RelayGrid has no portal operations. Avoid a second registration when
    // the launcher has already associated the D-Bus connection with an ID.
    if (!qEnvironmentVariableIsSet("QT_NO_XDG_DESKTOP_PORTAL"))
        qputenv("QT_NO_XDG_DESKTOP_PORTAL", "1");
#endif
    QGuiApplication app(argc, argv);
    app.setApplicationName("RelayGrid");
    app.setApplicationVersion(QStringLiteral(RELAYGRID_VERSION));
    app.setOrganizationName("RelayGrid");
    app.setDesktopFileName("relaygrid");
    app.setWindowIcon(QIcon(":/relaygrid.svg"));
    QQuickStyle::setStyle("Material");
    qmlRegisterType<Terminal>("RelayGrid", 1, 0, "TerminalSurface");

    const auto arguments = app.arguments();
    const auto screenshotIndex = arguments.indexOf("--screenshot");
    Backend backend(arguments.contains("--demo") || arguments.contains("--check") || screenshotIndex > 0);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("backend", &backend);

    // Reading the current symlink works across atomic Omarchy theme switches.
    bool reduceMotion = false;
    const auto refreshTheme = [&engine, &reduceMotion] {
        auto colors = desktopPalette();
        colors.insert("reduceMotion", reduceMotion);
        const QVariant palette = colors;
        if (engine.rootContext()->contextProperty("desktopPalette") != palette)
            engine.rootContext()->setContextProperty("desktopPalette", palette);
    };
    refreshTheme();
    QTimer themeTimer;
    QObject::connect(&themeTimer, &QTimer::timeout, &app, refreshTheme);
    themeTimer.start(2500);

#ifdef Q_OS_MACOS
    const auto refreshMotion = [&reduceMotion, &refreshTheme] {
        const auto next = macReduceMotion();
        if (reduceMotion != next) {
            reduceMotion = next;
            refreshTheme();
        }
    };
#else
    QProcess motion;
    QObject::connect(&motion, &QProcess::finished, &app, [&motion, &reduceMotion, &refreshTheme](int status) {
        if (status != 0)
            return;
        const auto setting = QJsonDocument::fromJson(motion.readAllStandardOutput()).object();
        const auto enabled = setting.value("bool");
        const auto integer = setting.value("int");
        if (enabled.isBool() || integer.isDouble()) {
            const bool next = enabled.isBool() ? !enabled.toBool() : integer.toInt() == 0;
            if (reduceMotion != next) {
                reduceMotion = next;
                refreshTheme();
            }
        }
    });
    const auto refreshMotion = [&motion] {
        if (motion.state() == QProcess::NotRunning && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE"))
            motion.start("hyprctl", {"-j", "getoption", "animations:enabled"});
    };
#endif
    QObject::connect(&themeTimer, &QTimer::timeout, &app, refreshMotion);
    refreshMotion();
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, &themeTimer, [&](Qt::ApplicationState state) {
        const bool active = state == Qt::ApplicationActive;
        themeTimer.start(active ? 2500 : 10000);
        if (active) {
            refreshTheme();
            refreshMotion();
        }
    });

    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    if (arguments.contains("--check"))
        return 0;

    if (screenshotIndex > 0) {
        const auto path = arguments.value(screenshotIndex + 1);
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const bool workerPreview = arguments.contains("--worker-preview");
        if (arguments.contains("--terminal-preview"))
            window->setProperty("workspaceMode", 1);
        if (arguments.contains("--approval-preview"))
            QMetaObject::invokeMethod(window, "reviewApproval", Qt::QueuedConnection,
                                      Q_ARG(QVariant, QVariant(QStringLiteral("demo-a"))));
        if (arguments.contains("--appearance-preview"))
            QMetaObject::invokeMethod(window, "selectTheme", Qt::QueuedConnection,
                                      Q_ARG(QVariant, QVariant(QStringLiteral("circuit-board"))));
        if (arguments.contains("--context-preview"))
            window->setProperty("view", 1);
        if (arguments.contains("--private-preview")) {
            if (auto *popup = window->findChild<QObject *>("private-agent"))
                QMetaObject::invokeMethod(popup, "open", Qt::QueuedConnection);
        }
        if (workerPreview)
            QTimer::singleShot(150, &backend, &Backend::runDemoWorker);
        QTimer::singleShot(workerPreview ? 2100 : 950, &app, [&app, window, path] {
            app.exit(window && window->grabWindow().save(path) ? 0 : 1);
        });
    }
    return app.exec();
}
