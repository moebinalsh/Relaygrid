#include "backend.h"
#include "process-info.h"
#include "terminal.h"
#include "threads.h"
#include "windowmatch.h"
#include "private-session.h"
#include <QBuffer>
#include <QPainter>

#include <QClipboard>
#include <QFile>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QGuiApplication>
#include <QSettings>
#include <QQuickWindow>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlError>
#include <QJSValue>
#include <QQuickStyle>
#include <QWheelEvent>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <unistd.h>

class BackendTest : public QObject {
    Q_OBJECT

private slots:
    void liveHandoff();
    void persistentSessionMetadata();
    void terminalInput();
    void standalonePreview();
    void monitorCustomProcess();
    void privateSession();
    void multiplexerAttach();
    void approvals();
    void codexWorkers();
    void arrangeAndRunWorker();
    void graphAndShortcuts();
    void savedAgentLaunch();
    void closeSelectedProcess();
};

void BackendTest::liveHandoff()
{
    QTemporaryDir settings;
    QVERIFY(settings.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    QCoreApplication::setOrganizationName("RelayGridTest");
    const int sourcePid = qEnvironmentVariableIntValue("RELAYGRID_SOURCE");
    const int targetPid = qEnvironmentVariableIntValue("RELAYGRID_TARGET");
    QVERIFY(sourcePid > 0 && targetPid > 0);
    Backend backend(false);
    const auto find = [&backend](int pid) {
        for (const auto &entry : backend.agents())
            if (entry.toMap().value("pid").toInt() == pid)
                return entry.toMap();
        return QVariantMap();
    };
    QTRY_VERIFY(!find(sourcePid).isEmpty());
    const auto source = find(sourcePid);
    const auto target = find(targetPid);
    QCOMPARE(source.value("provider").toString(), "codex");
    QCOMPARE(target.value("provider").toString(), "claude");
    QCOMPARE(source.value("transport").toString(), "tmux");
    QCOMPARE(target.value("transport").toString(), "herdr");
    const auto sourceId = source.value("id").toString();
    const auto targetId = target.value("id").toString();
    QCOMPARE(backend.terminalTarget(sourceId).value("session").toString(), "$1");
    QCOMPARE(backend.terminalTarget(sourceId).value("socket").toString(), qEnvironmentVariable("RELAYGRID_TMUX_SOCKET"));
    QCOMPARE(backend.terminalTarget(targetId).value("pane").toString(), "w1:p2");

    backend.place(sourceId, 91, 137);
    QCOMPARE(find(sourcePid).value("x").toInt(), 91);
    backend.link(sourceId, targetId);
    backend.link(sourceId, targetId);
    QCOMPARE(backend.wires().size(), 1);

    QSignalSpy captured(&backend, &Backend::captured);
    backend.capture(sourceId);
    QTRY_COMPARE(captured.size(), 1);
    QCOMPARE(captured.takeFirst().at(1).toString(), "Build complete");
    backend.capture(targetId);
    QTRY_COMPARE(captured.size(), 1);
    QCOMPARE(captured.takeFirst().at(1).toString(), "Review complete");

    backend.copyContext(sourceId, "Build complete");
    QVERIFY(QGuiApplication::clipboard()->text().contains("Build complete"));
    backend.pasteContext(sourceId, targetId, "Build complete\n24 tests passed");
    QTRY_VERIFY(!backend.busy());
    QFile delivery(qEnvironmentVariable("RELAYGRID_DELIVERY"));
    QVERIFY(delivery.open(QIODevice::ReadOnly));
    const auto text = delivery.readAll();
    QVERIFY(text.contains("Build complete 24 tests passed"));
    QVERIFY(!text.contains('\n'));

    backend.renameAgent(sourceId, "  Implementation lead  ");
    QCOMPARE(find(sourcePid).value("title").toString(), "Implementation lead");
    Backend reloaded(false);
    QCOMPARE(reloaded.wires().size(), 1);
    const auto savedTitle = [&] {
        for (const auto &item : reloaded.agents())
            if (item.toMap().value("id") == sourceId)
                return item.toMap().value("title").toString();
        return QString();
    };
    QTRY_COMPARE(savedTitle(), "Implementation lead");

    QSignalSpy frameReply(&backend, &Backend::terminalFramesReady);
    backend.requestTerminalFrames({targetId, sourceId, sourceId});
    QTRY_COMPARE(frameReply.size(), 2);
    auto frames = frameReply.takeFirst().at(0).toMap();
    QVERIFY(frames.contains(sourceId));
    const auto next = frameReply.takeFirst().at(0).toMap();
    for (auto it = next.cbegin(); it != next.cend(); ++it)
        frames.insert(it.key(), it.value());
    QCOMPARE(frames.size(), 2);
    QVERIFY(frames.value(sourceId).toString().contains("Build complete"));
    QVERIFY(frames.value(targetId).toString().contains("Review complete"));
    QVERIFY(!backend.busy());

    const auto external = find(qEnvironmentVariableIntValue("RELAYGRID_EXTERNAL"));
    QVERIFY(!external.isEmpty());
    QVERIFY(external.value("pane").toString().isEmpty());
    QFile focus(qEnvironmentVariable("RELAYGRID_FOCUS"));
    backend.focusTerminal(external.value("id").toString(), "0x123");
    QTRY_VERIFY(focus.exists());
    QTRY_COMPARE(backend.message(), "Focused the original terminal.");
    QVERIFY(focus.open(QIODevice::ReadOnly));
    QCOMPARE(focus.readAll(), QByteArray(R"(hl.dsp.focus({ window = "address:0x123" }))"));
    focus.close();
    QVERIFY(focus.remove());
    backend.focusTerminal(external.value("id").toString(), "0x456");
    QTRY_VERIFY(backend.message().contains("preview window changed"));
    QVERIFY(!focus.exists());

    backend.renameAgent(sourceId, "");
    QCOMPARE(find(sourcePid).value("title").toString(), QString());
    backend.unlink(sourceId, targetId);
    QVERIFY(backend.wires().isEmpty());
}

void BackendTest::persistentSessionMetadata()
{
    QTemporaryDir settings;
    QVERIFY(settings.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    const int sourcePid = qEnvironmentVariableIntValue("RELAYGRID_SOURCE");
    const int targetPid = qEnvironmentVariableIntValue("RELAYGRID_TARGET");
    const auto find = [](const Backend &backend, int pid) {
        for (const auto &entry : backend.agents()) {
            const auto node = entry.toMap();
            if (node.value("pid").toInt() == pid)
                return node;
        }
        return QVariantMap();
    };
    const QString text = "Preserve this draft.\nKeep the blank line.\n\n";
    QString source, target, thread;
    {
        Backend backend(false);
        QTRY_VERIFY(!find(backend, sourcePid).isEmpty());
        QTRY_VERIFY(!find(backend, targetPid).isEmpty());
        source = find(backend, sourcePid).value("id").toString();
        target = find(backend, targetPid).value("id").toString();
        thread = find(backend, sourcePid).value("codexThread").toString();
        QVERIFY(!thread.isEmpty());
        backend.renameAgent(source, "Research session");
        backend.place(source, 410, 275);
        backend.link(source, target);
        backend.saveContextDraft(source, target, text);
    }

    const QVariantList wire{QVariantMap{{"source", source}, {"target", target}}};
    {
        Backend reopened(false);
        QTRY_COMPARE(find(reopened, sourcePid).value("title").toString(), "Research session");
        QCOMPARE(find(reopened, sourcePid).value("x").toInt(), 410);
        QCOMPARE(find(reopened, sourcePid).value("y").toInt(), 275);
        QCOMPARE(reopened.wires(), wire);
        QCOMPARE(reopened.contextDraft(source, target).toString(), text);
    }

    // Simulate the same Codex thread resuming under a different process identity.
    const QString previous = "prior-boot:2:100";
    {
        QSettings state;
        state.setValue("codexSessionIds", QVariantMap{{thread, previous}});
        state.setValue("titles", QVariantMap{{previous, "Research session"}});
        state.setValue("positions", QVariantMap{{previous, QVariantList{410, 275}}});
        state.setValue("wires", QVariantList{QVariantMap{{"source", previous}, {"target", target}}});
        state.setValue("contextDrafts", QVariantMap{{previous, QVariantMap{{target, text}}}});
        state.sync();
    }
    {
        Backend resumed(false);
        QTRY_COMPARE(find(resumed, sourcePid).value("title").toString(), "Research session");
        QCOMPARE(find(resumed, sourcePid).value("x").toInt(), 410);
        QCOMPARE(resumed.wires(), wire);
        QCOMPARE(resumed.contextDraft(source, target).toString(), text);
        resumed.unlink(source, target);
    }
    Backend reopened(false);
    QTRY_VERIFY(!find(reopened, sourcePid).isEmpty());
    QVERIFY(reopened.wires().isEmpty());
    QVERIFY(!reopened.contextDraft(source, target).isValid());
}

void BackendTest::standalonePreview()
{
#ifdef Q_OS_MACOS
    QSKIP("The Hyprland capture fixture requires Linux. Verify Screen Recording on a macOS desktop.");
#endif
    const QJsonObject native{{"title", "Agent console"}, {"class", "foot"}};
    const QJsonObject right{{"title", "Agent console"}, {"appId", "foot"}, {"identifier", "right"}};
    const QJsonObject other{{"title", "Agent console"}, {"appId", "browser"}, {"identifier", "other"}};
    QCOMPARE(uniqueToplevel(native, QJsonArray{other, right}), "right");
    QCOMPARE(uniqueToplevel(native, QJsonArray{right, right}), QString());
    QCOMPARE(uniqueToplevel(native, QJsonArray{other}), QString());

    auto withStableId = native;
    withStableId.insert("stableId", "right");
    auto duplicateTitle = right;
    duplicateTitle.insert("identifier", "another-window");
    QCOMPARE(uniqueToplevel(withStableId, QJsonArray{duplicateTitle, right}), "right");
    QCOMPARE(uniqueToplevel(withStableId, QJsonArray{duplicateTitle}), QString());

    QImage pane(12, 9, QImage::Format_ARGB32);
    pane.fill(QColor("#bd657c"));
    QByteArray png;
    QBuffer data(&png);
    QVERIFY(data.open(QIODevice::WriteOnly));
    QVERIFY(pane.save(&data, "PNG"));
    Terminal terminal;
    terminal.setSize(QSizeF(120, 90));
    terminal.showWindowImage(QImage::fromData(png, "PNG"));
    QImage rendered(120, 90, QImage::Format_ARGB32);
    QPainter painter(&rendered);
    terminal.paint(&painter);
    QCOMPARE(rendered.pixelColor(60, 45), QColor("#bd657c"));
    terminal.showSnapshot("plain preview");
    terminal.paint(&painter);
    QVERIFY(rendered.pixelColor(60, 45) != QColor("#bd657c"));

    Backend backend(false);
    const auto pid = qEnvironmentVariableIntValue("RELAYGRID_EXTERNAL");
    QString id;
    QTRY_VERIFY([&] {
        for (const auto &entry : backend.agents())
            if (entry.toMap().value("pid").toInt() == pid)
                id = entry.toMap().value("id").toString();
        return !id.isEmpty();
    }());
    QSignalSpy frames(&backend, &Backend::terminalFramesReady);
    backend.requestTerminalFrames({id}, "wall");
    QVERIFY(frames.wait());
    const auto frame = frames.first().first().toMap().value(id).toMap();
    QVERIFY(!frame.value("windowImage").value<QImage>().isNull());
    QCOMPARE(frame.value("windowAddress").toString(), "0x123");

    qmlRegisterType<Terminal>("RelayGrid", 1, 0, "TerminalSurface");
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("desktopPalette", QVariantMap{{"terminalColors", QVariantList()}});
    engine.load(QUrl("qrc:/Main.qml"));
    QCOMPARE(engine.rootObjects().size(), 1);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QTest::keyClick(window, Qt::Key_T, Qt::AltModifier);
    auto *wall = window->findChild<QQuickItem *>("terminal-wall");
    QVERIFY(wall);
    QTRY_VERIFY(wall->isVisible());
    const auto preview = [&] {
        const auto find = [](const auto &self, QQuickItem *item, const QString &name) -> QQuickItem * {
            if (item->objectName() == name)
                return item;
            for (auto *child : item->childItems())
                if (auto *result = self(self, child, name))
                    return result;
            return nullptr;
        };
        return find(find, wall, "terminal-tile-" + id);
    };
    QTRY_VERIFY(preview());
    QTRY_VERIFY(preview()->property("hasWindow").toBool());

    // Evict the delegate from the viewport, then revisit it while capture fails.
    auto *grid = window->findChild<QQuickItem *>("terminal-wall-grid");
    QVERIFY(grid);
    window->resize(860, 580);
    QTRY_COMPARE(wall->property("columns").toInt(), 1);
    QVERIFY(grid->setProperty("contentY", 0));
    const auto wheelPosition = grid->mapToScene(QPointF(25, 25));
    QWheelEvent wheel(wheelPosition, window->mapToGlobal(wheelPosition.toPoint()),
                      QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
                      Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &wheel);
    QTRY_VERIFY(grid->property("contentY").toDouble() > 0);
    const auto firstScrollPosition = grid->property("contentY").toDouble();
    QTRY_VERIFY(grid->property("contentY").toDouble() > firstScrollPosition + 8);
    QVERIFY(QMetaObject::invokeMethod(grid, "stopWheelMomentum"));
    QVERIFY(grid->setProperty("contentY", 0));
    QWheelEvent flick(wheelPosition, window->mapToGlobal(wheelPosition.toPoint()),
                      QPoint(0, -36), QPoint(), Qt::NoButton, Qt::NoModifier,
                      Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &flick);
    QTRY_VERIFY(grid->property("contentY").toDouble() > 45);
    QVERIFY(QMetaObject::invokeMethod(grid, "stopWheelMomentum"));
    QVERIFY(grid->setProperty("contentY", 0));
    QTest::qWait(200);
    const QString path = qEnvironmentVariable("RELAYGRID_PREVIEW_FILE");
    QVERIFY(QFile::rename(path, path + ".paused"));
    QVERIFY(QMetaObject::invokeMethod(wall, "focusAgent", Q_ARG(QVariant, id)));
    QTRY_VERIFY(preview() && preview()->property("hasWindow").toBool());
    QTest::qWait(1200);
    QVERIFY(preview() && preview()->property("hasWindow").toBool());
    QVERIFY(QFile::rename(path + ".paused", path));
    const auto point = preview()->mapToScene(QPointF(30, 105)).toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point);
    QTRY_COMPARE(window->property("selected").toString(), id);
    QVERIFY(!backend.message().contains("Focused the original terminal"));
    QTest::keyClick(window, Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier);
    auto *confirm = window->findChild<QObject *>("close-agent");
    QVERIFY(confirm);
    QTRY_VERIFY(confirm->property("opened").toBool());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!confirm->property("visible").toBool());
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE(backend.message(), QString("Focused the original terminal."));

    auto *newAgent = window->findChild<QQuickItem *>("new-agent-button");
    auto *helpButton = window->findChild<QQuickItem *>("help-button");
    QVERIFY(newAgent && helpButton);
    QCOMPARE(helpButton->property("shortcutHint").toString(), "F1");
    auto *sessions = window->findChild<QQuickItem *>("header-sessions");
    auto *workers = window->findChild<QQuickItem *>("header-workers");
    auto *wordmark = window->findChild<QQuickItem *>("header-wordmark");
    auto *graphButton = window->findChild<QQuickItem *>("graph-mode");
    auto *usageButton = window->findChild<QQuickItem *>("usage-button");
    QVERIFY(sessions && workers && wordmark && graphButton && usageButton);
    QTRY_VERIFY(workers->mapToScene(QPointF()).y() > sessions->mapToScene(QPointF()).y());
    QTRY_VERIFY(graphButton->mapToScene(QPointF()).x()
                - wordmark->mapToScene(QPointF(wordmark->width(), 0)).x() >= 18);

    for (const int width : {860, 1080, 1240, 1360, 1600}) {
        window->resize(width, 810);
        const auto fits = [window](QQuickItem *item) {
            const auto bounds = item->mapRectToScene(item->boundingRect());
            return item->isVisible() && item->width() > 0 && bounds.left() >= 0
                && bounds.right() <= window->width() && bounds.bottom() < window->height();
        };
        QTRY_VERIFY(fits(newAgent) && fits(helpButton) && fits(usageButton));
        QTRY_VERIFY(window->width() - newAgent->mapRectToScene(newAgent->boundingRect()).right() <= 40);
    }
    QTest::keyClick(window, Qt::Key_F1);
    auto *help = window->findChild<QObject *>("keyboard-controls");
    QVERIFY(help);
    QTRY_VERIFY(help->property("opened").toBool());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!help->property("visible").toBool());

}

void BackendTest::monitorCustomProcess()
{
    QTemporaryDir settings;
    QVERIFY(settings.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    Backend backend(false);
    const int unknown = qEnvironmentVariableIntValue("RELAYGRID_UNKNOWN");
    const int aider = qEnvironmentVariableIntValue("RELAYGRID_AIDER");
    const auto find = [ &backend ](int wanted) {
        for (const auto &entry : backend.agents())
            if (entry.toMap().value("pid").toInt() == wanted)
                return entry.toMap();
        return QVariantMap();
    };
    QTRY_COMPARE(find(aider).value("provider").toString(), "aider");
    QVERIFY(find(unknown).isEmpty());
    backend.trackProcess(unknown, "Private test agent");
    QTRY_COMPARE(find(unknown).value("title").toString(), "Private test agent");
    QCOMPARE(find(unknown).value("provider").toString(), "custom");
    backend.untrackProcess(find(unknown).value("id").toString());
    QTRY_VERIFY(find(unknown).isEmpty());
    QVERIFY(isOwnedProcess(unknown));
}

void BackendTest::privateSession()
{
    QTemporaryDir settings;
    QVERIFY(settings.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    Backend backend(false);
    const int privatePid = qEnvironmentVariableIntValue("RELAYGRID_PRIVATE_PID");
    const int sourcePid = qEnvironmentVariableIntValue("RELAYGRID_SOURCE");
    const auto find = [&backend](int pid) {
        for (const auto &entry : backend.agents())
            if (entry.toMap().value("pid").toInt() == pid)
                return entry.toMap();
        return QVariantMap();
    };
    QTRY_VERIFY(find(privatePid).value("privateSession").toBool());
    const auto id = find(privatePid).value("id").toString();
    const auto normal = find(sourcePid).value("id").toString();
    QVERIFY(!normal.isEmpty());
    backend.renameAgent(id, "A private title");
    backend.place(id, 700, 500);
    QCOMPARE(find(privatePid).value("title").toString(), "A private title");
    QSettings saved;
    QVERIFY(!saved.value("positions").toMap().contains(id));
    QVERIFY(!backend.graphLayoutSnapshot().contains(id));
    QVERIFY(!saved.value("titles").toMap().contains(id));
    backend.link(id, normal);
    backend.link(normal, id);
    QVERIFY(backend.wires().isEmpty());
    backend.saveContextDraft(id, normal, "Private context");
    backend.saveContextDraft(normal, id, "Also private");
    QVERIFY(!backend.contextDraft(id, normal).isValid());
    QVERIFY(saved.value("contextDrafts").toMap().isEmpty());
    QSignalSpy captured(&backend, &Backend::captured);
    backend.capture(id);
    QCOMPARE(captured.size(), 0);
    QVERIFY(!backend.busy());

    const auto options = privateCodexArguments("/run/user/demo/private");
    QVERIFY(options.contains("--ephemeral"));
    QVERIFY(options.contains("history.persistence=\"none\""));
    QVERIFY(options.contains("memories.use_memories=false"));
    QVERIFY(options.contains("memories.generate_memories=false"));
    QVERIFY(options.contains("sqlite_home=\"/run/user/demo/private/sqlite\""));
    QCOMPARE(options.last(), "-");
    const auto selected = privateCodexArguments("/run/user/demo/private", "test-model");
    QCOMPARE(selected.mid(selected.size() - 3), QStringList({"--model", "test-model", "-"}));
    QCOMPARE(selected.first(selected.size() - 3), options.first(options.size() - 1));
}

void BackendTest::terminalInput()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto result = directory.filePath("input");
    QQuickWindow window;
    window.resize(640, 360);
    Terminal terminal(window.contentItem());
    terminal.setSize(window.size());
    window.show();
    terminal.forceActiveFocus();

    QVERIFY(terminal.attach("sh", {"-c",
        R"cmd(IFS= read -r line && printf '%s' "$line" > "$1"; printf '\033[32mReceived\033[0m\r\n')cmd",
        "relaygrid-test", result}, {}));
    QTRY_VERIFY(terminal.connected());
    QTRY_VERIFY(terminal.hasActiveFocus());
    QTest::keyClick(&window, Qt::Key_F);
    QGuiApplication::clipboard()->setText("irst\nsecond");
    QTest::keyClick(&window, Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
    QTest::qWait(100);
    QVERIFY(!QFile::exists(result));
    QTest::keyClick(&window, Qt::Key_Return);
    QTRY_VERIFY(QFile::exists(result));
    QFile received(result);
    QVERIFY(received.open(QIODevice::ReadOnly));
    QCOMPARE(received.readAll(), QByteArray("first second"));
    QTRY_VERIFY(!terminal.connected());
    QVERIFY(!window.grabWindow().isNull());
}

void BackendTest::multiplexerAttach()
{
    Terminal terminal;
    QVERIFY(terminal.connectTarget({{"transport", "tmux"}, {"session", "$1"}, {"pane", "%4"},
                                    {"socket", qEnvironmentVariable("RELAYGRID_TMUX_SOCKET")}}));
    QTRY_VERIFY(terminal.connected());
    const auto marker = qEnvironmentVariable("RELAYGRID_ATTACH");
    QTRY_VERIFY(QFile::exists(marker));
    QFile args(marker);
    QVERIFY(args.open(QIODevice::ReadOnly));
    QCOMPARE(args.readAll(), QByteArray("attach-session\n-t\n$1\n;\nswitch-client\n-t\n%4\n"));
    QWheelEvent wheel(QPointF(15, 15), QPointF(15, 15), QPoint(), QPoint(0, 120),
                      Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false);
    QVERIFY(QCoreApplication::sendEvent(&terminal, &wheel));
    QFile scroll(qEnvironmentVariable("RELAYGRID_SCROLL"));
    QTRY_VERIFY(scroll.exists());
    QVERIFY(scroll.open(QIODevice::ReadOnly));
    const auto command = scroll.readAll();
    QVERIFY(command.contains("copy-mode -e -t %4"));
    QVERIFY(command.contains("scroll-up"));
    terminal.detach();
    QVERIFY(!terminal.connected());
}

void BackendTest::approvals()
{
    QTemporaryDir settings;
    QVERIFY(settings.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    const auto panePath = qEnvironmentVariable("RELAYGRID_APPROVAL_PANE");
    const auto delivery = qEnvironmentVariable("RELAYGRID_DELIVERY");
    QFile pane(panePath);
    const auto showPrompt = [&pane](const QByteArray &description) {
        if (!pane.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        const auto text = QByteArray("Would you like to run the following command?\n")
            + description + "\n› 1. Yes, proceed (y)\n  2. No, and tell Codex what to do differently (esc)\n"
            "Press enter to confirm or esc to cancel\n";
        const bool written = pane.write(text) == text.size();
        pane.close();
        return written;
    };
    QVERIFY(showPrompt("$ echo first"));
    Backend backend(false);
    const auto waiting = [&backend] {
        for (const auto &entry : backend.agents())
            if (entry.toMap().contains("approval"))
                return entry.toMap();
        return QVariantMap();
    };
    QTRY_VERIFY(!waiting().isEmpty());
    QCOMPARE(waiting().value("pid").toInt(), qEnvironmentVariableIntValue("RELAYGRID_SOURCE"));
    const auto id = waiting().value("id").toString();
    const auto token = [&waiting] {
        return waiting().value("approval").toMap().value("fingerprint").toString();
    };
    const auto first = token();
    QVERIFY(showPrompt("$ echo second"));
    QFile::remove(delivery);
    backend.resolveApproval(id, first, true);
    QTRY_VERIFY(!backend.busy());
    QVERIFY(!QFile::exists(delivery));
    QTRY_VERIFY(!token().isEmpty() && token() != first);
    backend.resolveApproval(id, token(), true);
    QTRY_VERIFY(!backend.busy());
    QFile sent(delivery);
    QVERIFY(sent.open(QIODevice::ReadOnly));
    QCOMPARE(sent.readAll(), QByteArray("y"));
    sent.close();
    backend.resolveApproval(id, token(), false);
    QTRY_VERIFY(!backend.busy());
    QVERIFY(sent.open(QIODevice::ReadOnly));
    QCOMPARE(sent.readAll(), QByteArray("Esc"));
    QVERIFY(pane.remove());
    backend.refresh();
    QTRY_VERIFY(waiting().isEmpty());

    QFile claude(qEnvironmentVariable("RELAYGRID_CLAUDE_APPROVAL"));
    QVERIFY(claude.open(QIODevice::WriteOnly));
    QVERIFY(claude.write("Do you want to proceed?\n  printf example\n❯ 1. Yes\n  2. No\nEsc to cancel\n") > 0);
    claude.close();
    backend.refresh();
    QTRY_VERIFY(!waiting().isEmpty());
    QCOMPARE(waiting().value("provider").toString(), QString("claude"));
    backend.resolveApproval(waiting().value("id").toString(), token(), true);
    QTRY_VERIFY(!backend.busy());
    sent.close();
    QVERIFY(sent.open(QIODevice::ReadOnly));
    QCOMPARE(sent.readAll(), QByteArray("enter"));
    QVERIFY(claude.remove());
}

void BackendTest::codexWorkers()
{
    const QString parent = "11111111-1111-1111-1111-111111111111";
    const auto pid = qEnvironmentVariableIntValue("RELAYGRID_SOURCE");
    // The session owns only the worker's open rollout in this fixture.
    QCOMPARE(codexThreadForProcess(pid), parent);

    QVariantList agents;
    QVariantList usage;
    includeCodexThreads(agents, usage);
    QCOMPARE(agents.size(), 1);
    const auto worker = agents.last().toMap();
    QCOMPARE(worker.value("name").toString(), "Fixture worker");
    QCOMPARE(worker.value("workerState").toString(), "done");
    QVERIFY(worker.value("parent").toString().isEmpty());
    QCOMPARE(codexThreadActivity(worker.value("rollout").toString()), "Worker finished the checks.");

    const QVariantMap active{{"id", "live-parent"}, {"provider", "codex"}, {"cwd", "/tmp/test-project"}};
    auto direct = active;
    direct.insert("codexThread", parent);
    agents = {direct};
    includeCodexThreads(agents, usage);
    QCOMPARE(agents.size(), 2);
    QCOMPARE(agents.last().toMap().value("parent").toString(), "live-parent");
    QCOMPARE(agents.first().toMap().value("activityState").toString(), "idle");

    const auto tokens = agents.first().toMap().value("tokenUsage").toMap();
    QCOMPARE(tokens.value("input").toLongLong(), 1200);
    QCOMPARE(tokens.value("output").toLongLong(), 300);
    QCOMPARE(tokens.value("total").toLongLong(), 1500);
    QVERIFY(!agents.last().toMap().contains("tokenUsage"));
    QCOMPARE(usage.first().toMap().value("percent").toDouble(), 25);
    QVERIFY(usage.first().toMap().value("resetsAt").toLongLong() > QDateTime::currentSecsSinceEpoch());

    const QVariantMap another{{"id", "other-codex"}, {"provider", "codex"},
                              {"cwd", "/tmp/test-project"}, {"codexThread", parent}};
    const QVariantMap pending{{"44444444-4444-4444-4444-444444444444",
        QVariantMap{{"agent", "live-parent"}, {"expires", QDateTime::currentSecsSinceEpoch() + 60}}}};
    agents = {another, active};
    includeCodexThreads(agents, usage, {}, pending);
    QCOMPARE(agents.size(), 3);
    QVERIFY(agents.first().toMap().value("codexThread").toString().isEmpty());
    QCOMPARE(agents.at(1).toMap().value("codexThread").toString(), parent);
    QVERIFY(agents.at(1).toMap().value("confirmedCodexThread").toBool());
    QCOMPARE(agents.last().toMap().value("parent").toString(), "live-parent");
    QCOMPARE(agents.at(1).toMap().value("activityState").toString(), "idle");

    agents = {another, active};
    includeCodexThreads(agents, usage, {}, {}, QVariantMap{{parent, "live-parent"}});
    QCOMPARE(agents.last().toMap().value("parent").toString(), "live-parent");

    const auto appendEvent = [](const QString &path, const QString &event) {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Append))
            return false;
        const QJsonObject record{{"type", "event_msg"},
            {"timestamp", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
            {"payload", QJsonObject{{"type", event}}}};
        const auto line = QJsonDocument(record).toJson(QJsonDocument::Compact) + '\n';
        return file.write(line) == line.size();
    };
    const auto parentPath = qEnvironmentVariable("RELAYGRID_ROOT_ROLLOUT");
    const auto workerPath = worker.value("rollout").toString();
    QVERIFY(appendEvent(parentPath, "task_started"));
    QVERIFY(appendEvent(workerPath, "task_started"));
    agents = {direct};
    includeCodexThreads(agents, usage);
    QCOMPARE(agents.first().toMap().value("activityState").toString(), "working");
    QCOMPARE(agents.last().toMap().value("workerState").toString(), "working");

    QVERIFY(appendEvent(parentPath, "task_complete"));
    QVERIFY(appendEvent(workerPath, "turn_aborted"));
    agents = {direct};
    includeCodexThreads(agents, usage);
    QCOMPARE(agents.first().toMap().value("activityState").toString(), "idle");
    QCOMPARE(agents.last().toMap().value("workerState").toString(), "stopped");
    QVERIFY(appendEvent(workerPath, "task_complete"));
}

void BackendTest::arrangeAndRunWorker()
{
    Backend backend(true);
    const auto dragged = backend.agents().first().toMap().value("id").toString();
    backend.place(dragged, 159, 175);
    const auto old = backend.agents();
    const auto wires = backend.wires();
    backend.arrange();
    QVERIFY(backend.canUndoArrange());
    QVERIFY(backend.agents() != old);
    QCOMPARE(backend.wires(), wires);
    QCOMPARE(backend.agents().first().toMap().value("id").toString(), dragged);
    const auto parent = backend.agents().first().toMap();
    const auto worker = backend.agents().last().toMap();
    QCOMPARE(worker.value("parent"), parent.value("id"));
    QVERIFY(worker.value("x").toDouble() > parent.value("x").toDouble());
    backend.undoArrange();
    QCOMPARE(backend.agents(), old);
    backend.arrange(true);
    const auto claude = backend.agents().at(1).toMap();
    const auto codex = backend.agents().at(0).toMap();
    QVERIFY(codex.value("y").toDouble() - claude.value("y").toDouble() >= 195);
    backend.undoArrange();
    QCOMPARE(backend.agents(), old);
    QVERIFY(!backend.canUndoArrange());

    backend.arrange(false, "clean");
    const auto clean = backend.agents();
    QCOMPARE(clean.at(0).toMap().value("x"), clean.at(1).toMap().value("x"));
    QCOMPARE(clean.at(0).toMap().value("x"), clean.last().toMap().value("x"));
    QCOMPARE(clean.at(0).toMap().value("x"), clean.at(2).toMap().value("x"));
    QVERIFY(clean.at(0).toMap().value("y") != clean.last().toMap().value("y"));
    QCOMPARE(backend.wires(), wires);
    backend.undoArrange();
    QCOMPARE(backend.agents(), old);

    backend.arrange(false, "newest");
    const auto newest = backend.agents();
    const auto first = newest.at(2).toMap();
    const auto second = newest.at(1).toMap();
    QCOMPARE(first.value("y"), second.value("y"));
    QVERIFY(first.value("x").toDouble() < second.value("x").toDouble());
    QVERIFY(newest.first().toMap().value("y").toDouble() > first.value("y").toDouble());
    backend.undoArrange();
    QCOMPARE(backend.agents(), old);

    backend.setNewestLayout(true);
    QCOMPARE(backend.agents(), newest);
    backend.setNewestLayout(false);
    QCOMPARE(backend.agents(), old);
    backend.removeAgents({"demo-worker"});
    QCOMPARE(backend.hiddenWorkerCount(), 1);
    QCOMPARE(backend.agents().size(), old.size() - 1);
    backend.restoreHiddenWorkers();
    QCOMPARE(backend.hiddenWorkerCount(), 0);
    QCOMPARE(backend.agents(), old);

    backend.arrange(false, "map");
    const auto map = backend.agents();
    backend.arrange(false, "list");
    const auto list = backend.agents();
    QVERIFY(map != list);
    backend.arrange(false, "activity");
    QVERIFY(backend.agents() != list);
    QCOMPARE(backend.wires(), wires);
    backend.undoArrange();
    QCOMPARE(backend.agents(), list);
    backend.resetArrange();
    const auto defaultLayout = backend.agents();
    backend.place(dragged, 800, 500);
    const auto moved = backend.agents();
    backend.resetArrange();
    QCOMPARE(backend.agents(), defaultLayout);
    QCOMPARE(backend.wires(), wires);
    backend.undoArrange();
    QCOMPARE(backend.agents(), moved);

    QSignalSpy attached(&backend, &Backend::sessionStarted);
    QSignalSpy activity(&backend, &Backend::threadInspected);
    backend.runDemoWorker();
    QVERIFY(backend.demoWorkerRunning());
    QCOMPARE(attached.size(), 1);
    QCOMPARE(backend.agents().last().toMap().value("workerState").toString(), "working");
    QTRY_VERIFY_WITH_TIMEOUT(!backend.demoWorkerRunning(), 4200);
    QCOMPARE(backend.agents().last().toMap().value("workerState").toString(), "done");
    QVERIFY(activity.last()[1].toString().contains("project identified"));
}

void BackendTest::graphAndShortcuts()
{
    QTest::failOnWarning(QRegularExpression(".*Binding loop detected.*"));
    qmlRegisterType<Terminal>("RelayGrid", 1, 0, "TerminalSurface");
    Backend backend(true);
    QStringList warnings;
    QQmlApplicationEngine engine;
    const QColor ink("#dddddd"), panel("#181818");
    const QVariantMap palette{{"accent", QColor("#77aaff")}, {"foreground", ink}, {"bright_foreground", ink},
                              {"background", panel}, {"dark_background", panel}, {"lighter_background", panel},
                              {"selection", panel}, {"muted", QColor("#555555")}, {"magenta", QColor("#f5aaff")},
                              {"green", QColor("#aadd88")}, {"terminalColors", QVariantList()}};
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("desktopPalette", palette);
    connect(&engine, &QQmlApplicationEngine::warnings, &engine,
            [&warnings](const QList<QQmlError> &errors) {
        for (const QQmlError &error : errors) {
            // Qt 6.4 still requires Qt.labs.settings for interface preferences.
            if (error.url() == QUrl("qrc:/Main.qml")
                && error.description().startsWith("QML Settings: The Settings type from Qt.labs.settings is deprecated")) {
                continue;
            }
            warnings.append(error.toString());
        }
    });
    engine.load(QUrl("qrc:/Main.qml"));
    QCOMPARE(engine.rootObjects().size(), 1);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QTest::qWait(200);
    auto *card = window->findChild<QQuickItem *>("agent-demo-a");
    const auto findItem = [](const auto &self, QQuickItem *item, const QString &name) -> QQuickItem * {
        if (item->objectName() == name)
            return item;
        for (auto *child : item->childItems())
            if (auto *match = self(self, child, name))
                return match;
        return nullptr;
    };
    if (!card)
        card = findItem(findItem, window->contentItem(), "agent-demo-a");
    QTRY_VERIFY(window->property("initialFit").toBool());
    const bool initialTimestamps = window->property("showCreatedTimes").toBool();
    QVERIFY(QMetaObject::invokeMethod(window, "toggleCreatedTimes"));
    QCOMPARE(window->property("showCreatedTimes").toBool(), !initialTimestamps);
    QVERIFY(QMetaObject::invokeMethod(window, "toggleCreatedTimes"));
    QVERIFY(card);
    auto *graphBadge = findItem(findItem, card, "graph-activity-demo-a");
    QVERIFY(graphBadge);
    QCOMPARE(graphBadge->property("activity").toString(), "working");
    // Exercise the link with the initial demo layout, before changing views or filters.
    const auto initialView = window->property("view");
    const auto initialSelection = window->property("selected");
    auto *output = findItem(findItem, card, "link-output-demo-a");
    auto *input = findItem(findItem, window->contentItem(), "link-input-demo-c");
    QVERIFY(output && input && input->isVisible());
    const auto source = output->mapToScene(QPointF(output->width() / 4, output->height() / 2)).toPoint();
    const auto target = input->mapToScene(QPointF(input->width() / 2, input->height() / 2)).toPoint();
    const auto wiresBeforeDrag = backend.wires();
    QTest::mouseMove(window, source);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, source);
    QTRY_COMPARE(window->property("linkDragFrom").toString(), QString("demo-a"));
    const auto miss = target + QPoint(35, 0);
    QTest::mouseMove(window, miss);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, miss);
    QCOMPARE(backend.wires(), wiresBeforeDrag);
    QTest::mouseMove(window, source);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, source);
    QTest::mouseMove(window, target);
    QTRY_COMPARE(window->property("linkDropTarget").toString(), QString("demo-c"));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, target);
    QVERIFY(backend.wires().contains(QVariantMap{{"source", "demo-a"}, {"target", "demo-c"}}));
    QCOMPARE(window->property("contextFrom").toString(), QString("demo-a"));
    backend.unlink("demo-a", "demo-c");
    QVERIFY(window->setProperty("selected", initialSelection));
    QVERIFY(window->setProperty("view", initialView));
    QCOMPARE(backend.wires(), wiresBeforeDrag);
    QVERIFY(card->mapToScene({0, 0}).x() >= 0);
    const auto from = card->mapToScene({60, 50}).toPoint();
    const auto to = from + QPoint(33, 29);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, to);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
    QVERIFY(backend.agents().first().toMap().value("x").toDouble() > 100);
    QTest::keyClick(window, Qt::Key_M, Qt::AltModifier);
    auto *dialog = window->findChild<QObject *>("command-palette");
    QVERIFY(dialog);
    QTRY_VERIFY(dialog->property("visible").toBool());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!dialog->property("visible").toBool());
    const auto scale = window->property("zoom").toDouble();
    QTest::keyClick(window, Qt::Key_Equal, Qt::ControlModifier);
    QTRY_VERIFY(window->property("zoom").toDouble() > scale);
    QTest::qWait(240);
    auto *board = window->findChild<QQuickItem *>("graph-board");
    QVERIFY(board);
    const QPointF anchor(42, 115);
    const auto position = board->mapToScene(anchor);
    const auto beforeWheel = window->property("zoom").toDouble();
    const auto worldX = (anchor.x() - window->property("panX").toDouble()) / beforeWheel;
    const auto worldY = (anchor.y() - window->property("panY").toDouble()) / beforeWheel;
    QWheelEvent zoomWheel(position, window->mapToGlobal(position.toPoint()), QPoint(), QPoint(0, 120),
                         Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(window, &zoomWheel);
    QCOMPARE(window->property("zoom").toDouble(), beforeWheel);
    QTRY_VERIFY(window->property("zoom").toDouble() > beforeWheel * 1.08);
    const auto afterWheel = window->property("zoom").toDouble();
    QVERIFY(qAbs((anchor.x() - window->property("panX").toDouble()) / afterWheel - worldX) < 0.05);
    QVERIFY(qAbs((anchor.y() - window->property("panY").toDouble()) / afterWheel - worldY) < 0.05);
    QTest::keyClick(window, Qt::Key_R, Qt::AltModifier);
    QTRY_VERIFY(backend.canUndoArrange());
    QCOMPARE(card->objectName(), "agent-demo-a");
    QTest::qWait(300);
    QCOMPARE(card->x(), backend.agents().first().toMap().value("x").toDouble());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, card->mapToScene({70, 50}).toPoint());
    QTest::keyClick(window, Qt::Key_W, Qt::AltModifier);
    QTRY_COMPARE(window->property("view").toInt(), 4);
    QTest::keyClick(window, Qt::Key_E, Qt::AltModifier);
    auto *rename = window->findChild<QObject *>("rename-agent");
    QVERIFY(rename);
    QTRY_VERIFY(rename->property("opened").toBool());
    auto *titleField = window->findChild<QQuickItem *>("agent-title-input");
    QVERIFY(titleField);
    QTRY_VERIFY(titleField->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_B, Qt::ShiftModifier);
    for (const auto key : {Qt::Key_U, Qt::Key_I, Qt::Key_L, Qt::Key_D, Qt::Key_E, Qt::Key_R})
        QTest::keyClick(window, key);
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE(backend.agents().first().toMap().value("title").toString(), "builder");
    QTRY_VERIFY(!rename->property("visible").toBool());
    QTest::keyClick(window, Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier);
    auto *closing = window->findChild<QObject *>("close-agent");
    QVERIFY(closing);
    QTRY_VERIFY(closing->property("opened").toBool());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!closing->property("visible").toBool());
    QCOMPARE(backend.agents().size(), 4);
    QTest::keyClick(window, Qt::Key_2, Qt::ControlModifier);
    QTRY_COMPARE_WITH_TIMEOUT(window->property("selected").toString(), "demo-b", 2800);
    auto *term = window->findChild<QQuickItem *>("agent-terminal");
    QVERIFY(term);
    term->forceActiveFocus();
    QTRY_VERIFY(term->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Right, Qt::AltModifier);
    QTRY_COMPARE(window->property("selected").toString(), "demo-c");
    QTest::keyClick(window, Qt::Key_Up, Qt::AltModifier);
    QTRY_COMPARE(window->property("selected").toString(), "demo-b");
#ifdef Q_OS_MACOS
    constexpr auto cycleModifier = Qt::MetaModifier;
#else
    constexpr auto cycleModifier = Qt::ControlModifier;
#endif
    QTest::keyClick(window, Qt::Key_Tab, cycleModifier);
    QTRY_COMPARE_WITH_TIMEOUT(window->property("selected").toString(), "demo-c", 2800);
    QTest::keyClick(window, Qt::Key_Tab, cycleModifier | Qt::ShiftModifier);
    QTRY_COMPARE_WITH_TIMEOUT(window->property("selected").toString(), "demo-b", 2800);
    QTest::keyClick(window, Qt::Key_F6);
    auto *switcher = window->findChild<QObject *>("command-palette");
    auto *query = window->findChild<QQuickItem *>("find-query");
    QVERIFY(switcher && query);
    QTRY_VERIFY(switcher->property("opened").toBool());
    QTRY_VERIFY(query->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_U);
    QTest::keyClick(window, Qt::Key_I);
    QCOMPARE(query->property("text").toString(), "ui");
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE_WITH_TIMEOUT(window->property("selected").toString(), "demo-c", 2800);
    QTest::keyClick(window, Qt::Key_QuoteLeft, Qt::ControlModifier);
    QTRY_COMPARE_WITH_TIMEOUT(window->property("selected").toString(), "demo-b", 2800);
    QTest::keyClick(window, Qt::Key_QuoteLeft, Qt::ControlModifier);
    QTRY_COMPARE_WITH_TIMEOUT(window->property("selected").toString(), "demo-c", 2800);

    // Reopening a handoff preserves edits instead of pulling fresh output over them.
    auto *context = window->findChild<QQuickItem *>("context-draft");
    QVERIFY(context);
    QVERIFY(QMetaObject::invokeMethod(window, "selectContext", Q_ARG(QVariant, "demo-a"), Q_ARG(QVariant, false)));
    QVERIFY(context->setProperty("text", "Keep this handoff draft."));
    QTest::keyClick(window, Qt::Key_2, Qt::ControlModifier);
    QTRY_COMPARE_WITH_TIMEOUT(window->property("selected").toString(), "demo-b", 2800);
    QTest::keyClick(window, Qt::Key_3, Qt::ControlModifier);
    QTRY_COMPARE_WITH_TIMEOUT(window->property("selected").toString(), "demo-c", 2800);
    QVERIFY(QMetaObject::invokeMethod(window, "selectContext", Q_ARG(QVariant, "demo-a"), Q_ARG(QVariant, false)));
    QCOMPARE(context->property("text").toString(), "Keep this handoff draft.");
    QTest::keyClick(window, Qt::Key_T, Qt::AltModifier);
    QTRY_COMPARE(window->property("workspaceMode").toInt(), 1);
    auto *wall = window->findChild<QQuickItem *>("terminal-wall");
    auto *grid = window->findChild<QQuickItem *>("terminal-wall-grid");
    QVERIFY(wall && grid);
    QTRY_VERIFY(wall->isVisible());
    QCOMPARE(grid->property("count").toInt(), 3);
    const auto frames = [&wall] {
        return wall->property("frames").value<QJSValue>().toVariant().toMap();
    };
    QTRY_VERIFY(frames().value("demo-a").toString().contains("24 tests passed"));
    QTRY_VERIFY(frames().value("demo-b").toString().contains("WORK_LOG.md updated"));
    window->resize(900, 650);
    QTRY_COMPARE(wall->property("columns").toInt(), 1);
    window->resize(1550, 1050);
    QTRY_COMPARE(wall->property("columns").toInt(), 3);
    QTRY_VERIFY(grid->property("cellHeight").toDouble() >= grid->height() - 1);
    QVERIFY(grid->property("cellWidth").toDouble() * 3 <= grid->width());
    auto *wallBadge = findItem(findItem, window->contentItem(), "terminal-activity-demo-a");
    QVERIFY(wallBadge);
    QCOMPARE(wallBadge->property("activity").toString(), "working");
    auto *workerButton = findItem(findItem, window->contentItem(), "terminal-workers-demo-a");
    QVERIFY(workerButton && workerButton->isVisible());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      workerButton->mapToScene(QPointF(workerButton->width() / 2, workerButton->height() / 2)).toPoint());
    QTRY_VERIFY(findItem(findItem, window->contentItem(), "terminal-worker-item-demo-worker"));
    auto *workerEntry = findItem(findItem, window->contentItem(), "terminal-worker-item-demo-worker");
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      workerEntry->mapToScene(QPointF(20, workerEntry->height() / 2)).toPoint());
    QTRY_COMPARE(window->property("workspaceMode").toInt(), 0);
    QTRY_COMPARE(window->property("selected").toString(), "demo-worker");
    QTRY_COMPARE(window->property("view").toInt(), 2);
    QTest::keyClick(window, Qt::Key_T, Qt::AltModifier);
    QTRY_COMPARE(window->property("workspaceMode").toInt(), 1);
    QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);
    QTRY_COMPARE(window->property("selected").toString(), "demo-a");
    QCOMPARE(wall->property("inputFor").toString(), QString());
    QTest::keyClick(window, Qt::Key_Return);
    QTRY_COMPARE(wall->property("inputFor").toString(), "demo-a");
    QTest::keyClick(window, Qt::Key_T, Qt::AltModifier);
    QTRY_COMPARE(window->property("workspaceMode").toInt(), 0);
    QVERIFY(!wall->isVisible());
    QCOMPARE(wall->property("inputFor").toString(), QString());
    window->resize(860, 580);
    for (const auto *name : {"rename-agent", "close-agent", "command-palette",
                             "delegate-agent", "track-process", "launch-agent", "private-agent", "keyboard-controls"}) {
        auto *popup = window->findChild<QObject *>(QString::fromLatin1(name));
        QVERIFY2(popup, name);
        QVERIFY(QMetaObject::invokeMethod(popup, "open"));
        QTRY_VERIFY_WITH_TIMEOUT(popup->property("opened").toBool(), 2000);
        QVERIFY2(popup->property("height").toDouble() > 0, name);
        QVERIFY2(popup->property("height").toDouble() <= window->height(), name);
        if (QString::fromLatin1(name) == "launch-agent" || QString::fromLatin1(name) == "private-agent") {
            auto *model = findItem(findItem, window->contentItem(), "launch-model-picker");
            QVERIFY(model);
            QCOMPARE(model->property("currentValue").toString(), QString());
            QVERIFY(model->property("count").toInt() >= 2);
        }
        if (QString::fromLatin1(name) == "launch-agent") {
            auto *combo = findItem(findItem, window->contentItem(), "launch-provider");
            auto *title = findItem(findItem, window->contentItem(), "launch-title-field");
            QVERIFY(combo && title);
            QTRY_VERIFY(title->height() >= 36 && title->width() >= 120);
            auto *menu = combo->property("popup").value<QObject *>();
            QVERIFY(menu);
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                              combo->mapToScene(QPointF(18, combo->height() / 2)).toPoint());
            QTRY_VERIFY(menu->property("opened").toBool());
            QTest::keyClick(window, Qt::Key_Down);
            QTRY_COMPARE(combo->property("highlightedIndex").toInt(), 1);
            QTest::keyClick(window, Qt::Key_Return);
            QTRY_COMPARE(combo->property("currentValue").toString(), "claude");
            QVERIFY(popup->property("opened").toBool());
        } else if (QString::fromLatin1(name) == "private-agent") {
            auto *title = findItem(findItem, window->contentItem(), "private-title-field");
            QVERIFY(title);
            QTRY_VERIFY(title->height() >= 36 && title->width() >= 120);
            auto *footer = popup->property("footer").value<QQuickItem *>();
            QVERIFY(footer);
            auto *primary = findItem(findItem, footer, "dialog-primary-button");
            QVERIFY(primary);
            auto *background = footer->property("background").value<QQuickItem *>();
            QVERIFY(background);
            QCOMPARE(background->property("color").value<QColor>(), popup->property("dialogFill").value<QColor>());
            QCOMPARE(primary->property("accentTint").value<QColor>(), window->property("privacyColor").value<QColor>());
        } else if (QString::fromLatin1(name) == "close-agent") {
            auto *footer = popup->property("footer").value<QQuickItem *>();
            QVERIFY(footer);
            auto *primary = findItem(findItem, footer, "dialog-primary-button");
            auto *cancel = findItem(findItem, footer, "dialog-cancel-button");
            QVERIFY(primary && cancel);
            QCOMPARE(primary->property("accentTint").value<QColor>(), window->property("danger").value<QColor>());
            QTRY_VERIFY(cancel->hasActiveFocus());
        }
        QVERIFY(QMetaObject::invokeMethod(popup, "close"));
        QTRY_VERIFY_WITH_TIMEOUT(!popup->property("visible").toBool(), 2000);
    }
    auto *role = window->findChild<QQuickItem *>("selected-agent-role");
    auto *provider = window->findChild<QQuickItem *>("selected-agent-provider");
    QVERIFY(role && provider);
    QVERIFY(QMetaObject::invokeMethod(window, "jumpTo", Q_ARG(QVariant, "demo-b")));
    QTRY_COMPARE(role->property("text").toString(), "Session");
    QCOMPARE(provider->property("provider").toString(), "claude");
    QTRY_VERIFY(provider->isVisible() && provider->width() >= 16);
    QVERIFY(QMetaObject::invokeMethod(window, "jumpTo", Q_ARG(QVariant, "demo-worker")));
    QTRY_COMPARE(role->property("text").toString(), "Worker");
    QCOMPARE(provider->property("provider").toString(), "codex");
    QTRY_VERIFY(provider->isVisible() && provider->width() >= 16);
    auto *themeButton = window->findChild<QQuickItem *>("theme-button");
    auto *themePicker = window->findChild<QObject *>("theme-picker");
    QVERIFY(themeButton && themePicker);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      themeButton->mapToScene(QPointF(themeButton->width() / 2, themeButton->height() / 2)).toPoint());
    QTRY_VERIFY(themePicker->property("opened").toBool());
    auto *blueprint = findItem(findItem, window->contentItem(), "theme-choice-blueprint");
    QVERIFY(blueprint);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      blueprint->mapToScene(QPointF(16, blueprint->height() / 2)).toPoint());
    QTRY_COMPARE(window->property("accent").value<QColor>(), QColor("#8ecdff"));
    QTRY_VERIFY(!themePicker->property("visible").toBool());
    QTRY_COMPARE(QSettings().value("Interface/themeId").toString(), "blueprint");
    auto *backdrop = window->findChild<QQuickItem *>("graph-backdrop");
    QVERIFY(backdrop);
    const auto scanStart = backdrop->property("phase").toDouble();
    QTRY_VERIFY(backdrop->property("phase").toDouble() != scanStart);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      themeButton->mapToScene(QPointF(themeButton->width() / 2, themeButton->height() / 2)).toPoint());
    QTRY_VERIFY(themePicker->property("opened").toBool());
    auto *aurora = findItem(findItem, window->contentItem(), "theme-choice-aurora");
    QVERIFY(aurora);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      aurora->mapToScene(QPointF(16, aurora->height() / 2)).toPoint());
    QTRY_COMPARE(window->property("accent").value<QColor>(), QColor("#68e6d0"));
    auto *privateButton = window->findChild<QQuickItem *>("private-agent-button");
    QVERIFY(privateButton && privateButton->property("prominent").toBool());
    QCOMPARE(privateButton->property("accentTint").value<QColor>(), QColor("#ffa6e3"));
    QVERIFY(backdrop->property("aurora").toBool());
    QVERIFY(!backdrop->property("relayParticles").toBool());
    QTRY_VERIFY(!themePicker->property("visible").toBool());
    const auto auroraStart = backdrop->property("phase").toDouble();
    QTRY_VERIFY(backdrop->property("phase").toDouble() != auroraStart);

    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      themeButton->mapToScene(QPointF(themeButton->width() / 2, themeButton->height() / 2)).toPoint());
    QTRY_VERIFY(themePicker->property("opened").toBool());
    auto *particles = findItem(findItem, window->contentItem(), "theme-choice-relaygrid-particles");
    QVERIFY(particles);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      particles->mapToScene(QPointF(16, particles->height() / 2)).toPoint());
    QTRY_COMPARE(window->property("accent").value<QColor>(), QColor("#ffab66"));
    QCOMPARE(window->property("workspace").value<QColor>(), QColor("#100e14"));
    QVERIFY(backdrop->property("particles").toBool());
    QVERIFY(backdrop->property("relayParticles").toBool());
    QTRY_COMPARE(QSettings().value("Interface/themeId").toString(), "relaygrid-particles");
    QTRY_VERIFY(!themePicker->property("visible").toBool());

    const auto chooseTheme = [&](const QString &themeId) {
        if (!QMetaObject::invokeMethod(themeButton, "clicked"))
            return false;
        auto *choice = findItem(findItem, window->contentItem(), "theme-choice-" + themeId);
        return choice && QMetaObject::invokeMethod(choice, "clicked");
    };
    QVERIFY(chooseTheme("circuit-board"));
    QCOMPARE(window->property("cardStyle").toString(), QString("circuit"));
    QTRY_VERIFY(!themePicker->property("visible").toBool());
    QVERIFY(chooseTheme("arcade"));
    QCOMPARE(window->property("cardStyle").toString(), QString("arcade"));
    QCOMPARE(window->property("cardRadius").toInt(), 7);
    QTRY_VERIFY(!themePicker->property("visible").toBool());
    QVERIFY(chooseTheme("field-notes"));
    QCOMPARE(window->property("cardStyle").toString(), QString("notes"));
    QTRY_VERIFY(!themePicker->property("visible").toBool());

    auto *help = window->findChild<QObject *>("keyboard-controls");
    QVERIFY(help && QMetaObject::invokeMethod(help, "open"));
    QTRY_VERIFY(help->property("opened").toBool());
    auto *helpContent = findItem(findItem, window->contentItem(), "help-content");
    auto *helpSearch = findItem(findItem, window->contentItem(), "help-search");
    QVERIFY(helpContent && helpSearch);
    QTRY_VERIFY(helpSearch->hasActiveFocus());
    QVERIFY(helpSearch->setProperty("text", "Ctrl+Shift+B"));
    QTRY_COMPARE(helpContent->property("controlResultCount").toInt(), 1);
    QVERIFY(helpSearch->setProperty("text", "no-such-help-shortcut"));
    QTRY_COMPARE(helpContent->property("controlResultCount").toInt(), 0);
    QVERIFY(helpSearch->setProperty("text", QString()));
    const auto sendWheel = [window](QQuickItem *item) {
        const auto point = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
        QWheelEvent wheel(point, window->mapToGlobal(point.toPoint()), QPoint(), QPoint(0, -120),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(window, &wheel);
    };
    auto *helpScroll = findItem(findItem, window->contentItem(), "help-controls-scroll");
    QVERIFY(helpScroll);
    auto *helpFlick = helpScroll->property("contentItem").value<QQuickItem *>();
    QVERIFY(helpFlick);
    QTRY_VERIFY(helpFlick->property("contentHeight").toDouble() > helpFlick->height());
    const auto helpStart = helpFlick->property("contentY").toDouble();
    for (int attempt = 0; attempt < 3 && helpFlick->property("contentY").toDouble() <= helpStart + 2; ++attempt) {
        sendWheel(helpScroll);
        QTest::qWait(70);
    }
    QTRY_VERIFY(helpFlick->property("contentY").toDouble() > helpStart + 2);
    auto *guideTab = findItem(findItem, window->contentItem(), "help-guide-tab");
    QVERIFY(guideTab);
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      guideTab->mapToScene(QPointF(20, guideTab->height() / 2)).toPoint());
    auto *sections = findItem(findItem, window->contentItem(), "help-section-2");
    QTRY_VERIFY(sections && sections->isVisible());
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                      sections->mapToScene(QPointF(20, sections->height() / 2)).toPoint());
    auto *topic = findItem(findItem, window->contentItem(), "help-guide-heading");
    QVERIFY(topic);
    QTRY_COMPARE(topic->property("text").toString(), "Link sessions");
    QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
    QTRY_VERIFY(helpSearch->hasActiveFocus());
    QVERIFY(helpSearch->setProperty("text", "first diverges"));
    QTRY_COMPARE(topic->property("text").toString(), QString("Work with workers"));
    auto *workerTopic = findItem(findItem, window->contentItem(), "help-section-4");
    QVERIFY(workerTopic && workerTopic->isVisible());
    QTest::keyClick(window, Qt::Key_Down);
    QTRY_VERIFY(workerTopic->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Return);
    QCOMPARE(topic->property("text").toString(), QString("Work with workers"));
    QVERIFY(helpSearch->setProperty("text", "no-such-guide-topic"));
    auto *emptyGuide = findItem(findItem, window->contentItem(), "help-guide-empty");
    QVERIFY(emptyGuide);
    QTRY_VERIFY(emptyGuide->isVisible());
    QVERIFY(helpSearch->setProperty("text", QString()));
    QVERIFY(QMetaObject::invokeMethod(help, "close"));
    QTRY_VERIFY(!help->property("opened").toBool());
    QTest::keyClick(window, Qt::Key_1, Qt::AltModifier);
    QTRY_COMPARE(window->property("workspaceMode").toInt(), 0);
    QVERIFY(QMetaObject::invokeMethod(window, "cleanArrange"));
    QTRY_VERIFY(backend.canUndoArrange());
    QTest::qWait(300);
    QVERIFY(QMetaObject::invokeMethod(window, "undoGraphLayout"));
    auto *graphFilters = findItem(findItem, window->contentItem(), "graph-session-filters");
    auto *graphBulk = findItem(findItem, window->contentItem(), "graph-bulk-action");
    QVERIFY(graphFilters && graphBulk);
    QCOMPARE(graphFilters->height(), graphBulk->height());
    QCOMPARE(graphFilters->mapToScene(QPointF()).y(), graphBulk->mapToScene(QPointF()).y());
    QVERIFY(window->setProperty("hideDoneWorkers", true));
    QTRY_VERIFY(!findItem(findItem, window->contentItem(), "agent-demo-worker"));
    QVERIFY(window->setProperty("runningOnly", true));
    QTRY_VERIFY(!findItem(findItem, window->contentItem(), "agent-demo-b"));
    QVERIFY(findItem(findItem, window->contentItem(), "agent-demo-a"));
    QTest::keyClick(window, Qt::Key_2, Qt::AltModifier);
    QTRY_COMPARE(window->property("workspaceMode").toInt(), 1);
    QTRY_COMPARE(grid->property("count").toInt(), 1);
    auto *terminalGlow = findItem(findItem, window->contentItem(), "terminal-approval-glow-demo-a");
    QVERIFY(terminalGlow && terminalGlow->property("active").toBool());
    auto *filters = findItem(findItem, window->contentItem(), "terminal-session-filters");
    auto *terminalLayout = findItem(findItem, window->contentItem(), "terminal-layout-menu");
    QVERIFY(filters && terminalLayout);
    QTest::keyClick(window, Qt::Key_T, Qt::AltModifier | Qt::ShiftModifier);
    QTRY_VERIFY(filters->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Tab);
    QTest::keyClick(window, Qt::Key_Tab);
    QTRY_VERIFY(terminalLayout->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Return);
    auto *terminalLayoutPopup = window->findChild<QObject *>("terminal-layout-popup");
    QVERIFY(terminalLayoutPopup);
    QTRY_VERIFY(terminalLayoutPopup->property("opened").toBool());
    const auto densityBefore = window->property("terminalDensity");
    auto *compact = findItem(findItem, window->contentItem(), "terminal-layout-compact");
    QVERIFY(compact && compact->isVisible() && QMetaObject::invokeMethod(compact, "clicked"));
    QTRY_COMPARE(window->property("terminalDensity").toString(), QString("compact"));
    QTRY_VERIFY(!terminalLayoutPopup->property("visible").toBool());
    QVERIFY(window->setProperty("terminalDensity", densityBefore));
    QVERIFY(filters->isVisible());
    QCOMPARE(filters->height(), terminalLayout->height());
    QCOMPARE(filters->mapToScene(QPointF(0, filters->height() / 2)).y(),
             terminalLayout->mapToScene(QPointF(0, terminalLayout->height() / 2)).y());
    QTest::keyClick(window, Qt::Key_T, Qt::AltModifier | Qt::ShiftModifier);
    QTRY_VERIFY(filters->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Return);
    auto *filterPopup = window->findChild<QObject *>("terminal-session-filters-popup");
    QVERIFY(filterPopup);
    QTRY_VERIFY(filterPopup->property("opened").toBool());
    auto *filterCreatedTime = findItem(findItem, window->contentItem(), "terminal-session-filters-created-time");
    auto *filterApprovals = findItem(findItem, window->contentItem(), "terminal-session-filters-approvals-first");
    QVERIFY(filterCreatedTime && filterApprovals && filterCreatedTime->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Tab);
    QTRY_VERIFY(filterApprovals->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(window->property("approvalsFirst").toBool());
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(!window->property("approvalsFirst").toBool());
    QTest::keyClick(window, Qt::Key_Tab);
    auto *terminalNewest = findItem(findItem, window->contentItem(), "terminal-session-filters-newest-first");
    QVERIFY(terminalNewest);
    QTRY_VERIFY(terminalNewest->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(window->property("showCreatedTimes").toBool());
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_VERIFY(!window->property("showCreatedTimes").toBool());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!filterPopup->property("visible").toBool());
    QTRY_VERIFY(filters->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Tab);
    auto *bulkControl = findItem(findItem, window->contentItem(), "terminal-bulk-action");
    QVERIFY(bulkControl);
    QTRY_VERIFY(bulkControl->hasActiveFocus());
    QTest::keyClick(window, Qt::Key_Return);
    auto *bulkFromToolbar = window->findChild<QObject *>("bulk-actions");
    QVERIFY(bulkFromToolbar);
    QTRY_VERIFY(bulkFromToolbar->property("opened").toBool());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!bulkFromToolbar->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(window, "clearSessionFilters"));
    QTRY_COMPARE(grid->property("count").toInt(), 3);
    auto *approvalTile = findItem(findItem, window->contentItem(), "terminal-tile-demo-a");
    QVERIFY(approvalTile);
    QVERIFY(QMetaObject::invokeMethod(window, "toggleViewNewest"));
    QTRY_COMPARE(approvalTile->property("index").toInt(), 2);
    QVERIFY(window->setProperty("approvalsFirst", true));
    QTRY_COMPARE(approvalTile->property("index").toInt(), 0);
    QVERIFY(window->setProperty("approvalsFirst", false));
    QVERIFY(QMetaObject::invokeMethod(window, "toggleViewNewest"));
    QTest::keyClick(window, Qt::Key_1, Qt::AltModifier);
    QTRY_COMPARE(window->property("workspaceMode").toInt(), 0);
    QTest::keyClick(window, Qt::Key_T, Qt::AltModifier | Qt::ShiftModifier);
    QTRY_VERIFY(graphFilters->hasActiveFocus());
    QVERIFY(QMetaObject::invokeMethod(window, "selectAgent", Q_ARG(QVariant, "demo-a"), Q_ARG(QVariant, false)));
    auto *sessionUsage = window->findChild<QQuickItem *>("selected-session-usage");
    auto *sessionTotal = window->findChild<QQuickItem *>("selected-session-token-total");
    QVERIFY(sessionUsage && sessionTotal);
    QTRY_VERIFY(sessionUsage->isVisible() && sessionTotal->isVisible());
    QCOMPARE(sessionTotal->property("text").toString(), QString("%1 tokens").arg(QLocale().toString(31600)));
    QVERIFY(QMetaObject::invokeMethod(window, "selectAgent", Q_ARG(QVariant, "demo-b"), Q_ARG(QVariant, false)));
    QTRY_VERIFY(!sessionTotal->isVisible());
    QVERIFY(window->setProperty("approvalsFirst", true));
    QTRY_VERIFY(window->property("approvalPositions").value<QJSValue>().property("demo-a").isObject());
    const auto pinnedY = window->property("approvalPositions").value<QJSValue>().property("demo-a").property("y").toNumber();
    QVERIFY(pinnedY < backend.agents().at(1).toMap().value("y").toDouble());
    QVERIFY(window->setProperty("approvalsFirst", false));
    QTest::keyClick(window, Qt::Key_T, Qt::AltModifier | Qt::ShiftModifier);
    QTest::keyClick(window, Qt::Key_Return);
    auto *graphFilterPopup = window->findChild<QObject *>("graph-session-filters-popup");
    QVERIFY(graphFilterPopup);
    QTRY_VERIFY(graphFilterPopup->property("opened").toBool());
    auto *graphNewest = findItem(findItem, window->contentItem(), "graph-session-filters-newest-first");
    QVERIFY(graphNewest && QMetaObject::invokeMethod(graphNewest, "clicked"));
    QVERIFY(window->property("showCreatedTimes").toBool());
    QVERIFY(QMetaObject::invokeMethod(graphNewest, "clicked"));
    QVERIFY(!window->property("showCreatedTimes").toBool());
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!graphFilterPopup->property("visible").toBool());
    auto *glow = findItem(findItem, window->contentItem(), "graph-approval-glow-demo-a");
    QVERIFY(glow && glow->property("active").toBool());
    auto *queueButton = findItem(findItem, window->contentItem(), "graph-approval-queue");
    QVERIFY(queueButton && queueButton->isVisible());
    QVERIFY(QMetaObject::invokeMethod(queueButton, "clicked"));
    auto *queue = window->findChild<QObject *>("approval-queue");
    QVERIFY(queue);
    QTRY_VERIFY(queue->property("opened").toBool());
    auto *queued = findItem(findItem, window->contentItem(), "queued-approval-demo-a");
    QVERIFY(queued && QMetaObject::invokeMethod(queued, "clicked"));
    QTRY_COMPARE(window->property("selected").toString(), QString("demo-a"));
    auto *badge = findItem(findItem, window->contentItem(), "graph-approval-demo-a");
    QVERIFY(badge && badge->isVisible());
    QTRY_VERIFY(!queue->property("visible").toBool());
    QTest::keyClick(window, Qt::Key_A, Qt::AltModifier | Qt::ShiftModifier);
    auto *review = window->findChild<QObject *>("approval-review");
    QVERIFY(review);
    QTRY_VERIFY(review->property("opened").toBool());
    auto *deny = findItem(findItem, window->contentItem(), "deny-approval");
    QVERIFY(deny && deny->isEnabled() && QMetaObject::invokeMethod(deny, "clicked"));
    QTRY_VERIFY(!queueButton->isVisible());
    QVERIFY(!glow->property("active").toBool());
    QTRY_VERIFY(!review->property("visible").toBool());
    QTest::keyClick(window, Qt::Key_B, Qt::ControlModifier | Qt::ShiftModifier);
    auto *bulk = window->findChild<QObject *>("bulk-actions");
    QVERIFY(bulk);
    QTRY_VERIFY(bulk->property("opened").toBool());
    auto *bulkStatus = findItem(findItem, window->contentItem(), "bulk-status");
    auto *bulkOrder = findItem(findItem, window->contentItem(), "bulk-order");
    auto *bulkList = findItem(findItem, window->contentItem(), "bulk-list");
    QVERIFY(bulkStatus && bulkOrder && bulkList);
    QVERIFY(bulkStatus->setProperty("currentIndex", 4));
    QTRY_COMPARE(bulkList->property("count").toInt(), 1);
    QVERIFY(bulkStatus->setProperty("currentIndex", 0));
    QVERIFY(bulkOrder->setProperty("currentIndex", 2));
    QTRY_COMPARE(bulk->property("matches").value<QJSValue>().property(0).property("id").toString(), QString("demo-worker"));
    QVERIFY(bulkOrder->setProperty("currentIndex", 1));
    QTRY_COMPARE(bulk->property("matches").value<QJSValue>().property(0).property("id").toString(), QString("demo-a"));
    QVERIFY(bulkOrder->setProperty("currentIndex", 0));
    QTest::keyClick(window, Qt::Key_Down);
    QTest::keyClick(window, Qt::Key_Space);
    QTRY_COMPARE(bulk->property("sessions").toInt(), 1);
    QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
    QTRY_COMPARE(bulk->property("sessions").toInt(), 3);
    QTRY_COMPARE(bulk->property("workers").toInt(), 1);
    auto *remove = window->findChild<QQuickItem *>("bulk-remove");
    QVERIFY(remove && QMetaObject::invokeMethod(remove, "clicked"));
    QVERIFY(bulk->property("confirming").toBool());
    QCOMPARE(backend.agents().size(), 4);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!bulk->property("visible").toBool());
    QTest::keyClick(window, Qt::Key_F6);
    QTRY_VERIFY(switcher->property("opened").toBool());
    auto *findResults = findItem(findItem, window->contentItem(), "find-results");
    QVERIFY(findResults);
    const auto findStart = findResults->property("contentY").toDouble();
    sendWheel(findResults);
    QTRY_VERIFY(findResults->property("contentY").toDouble() > findStart + 2);
    const auto findMid = findResults->property("contentY").toDouble();
    QTRY_VERIFY(findResults->property("contentY").toDouble() > findMid + 2);
    QTest::keyClick(window, Qt::Key_Escape);
    QTRY_VERIFY(!switcher->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(themeButton, "clicked"));
    QTRY_VERIFY(themePicker->property("opened").toBool());
    auto *layoutTab = findItem(findItem, window->contentItem(), "appearance-layout-tab");
    QVERIFY(layoutTab && QMetaObject::invokeMethod(layoutTab, "clicked"));
    const auto themeAccent = window->property("accent");
    auto *classicCards = findItem(findItem, window->contentItem(), "appearance-card-classic");
    auto *themeCards = findItem(findItem, window->contentItem(), "appearance-card-theme");
    auto *spaciousTiles = findItem(findItem, window->contentItem(), "appearance-terminal-spacious");
    auto *listLayout = findItem(findItem, window->contentItem(), "appearance-graph-list");
    QVERIFY(classicCards && themeCards && spaciousTiles && listLayout);
    QVERIFY(classicCards->isVisible() && QMetaObject::invokeMethod(classicCards, "clicked"));
    QCOMPARE(window->property("cardStyle").toString(), QString());
    QCOMPARE(window->property("accent"), themeAccent);
    QVERIFY(QMetaObject::invokeMethod(themeCards, "clicked"));
    QCOMPARE(window->property("cardStyle").toString(), QString("notes"));
    QVERIFY(QMetaObject::invokeMethod(spaciousTiles, "clicked"));
    QCOMPARE(window->property("terminalDensity").toString(), QString("spacious"));
    QTRY_COMPARE(QSettings().value("Interface/terminalDensity").toString(), QString("spacious"));
    QVERIFY(QMetaObject::invokeMethod(listLayout, "clicked"));
    QCOMPARE(backend.agents().first().toMap().value("x"), backend.agents().last().toMap().value("x"));
    auto *compactTiles = findItem(findItem, window->contentItem(), "appearance-terminal-compact");
    auto *resetLayout = findItem(findItem, window->contentItem(), "appearance-reset-layout");
    auto *profilesTab = findItem(findItem, window->contentItem(), "appearance-profiles-tab");
    auto *themeTab = findItem(findItem, window->contentItem(), "appearance-theme-tab");
    QVERIFY(compactTiles && resetLayout && profilesTab && themeTab);
    QVERIFY(QMetaObject::invokeMethod(classicCards, "clicked"));
    QVERIFY(QMetaObject::invokeMethod(compactTiles, "clicked"));
    backend.place("demo-a", 901, 383);
    QVERIFY(QMetaObject::invokeMethod(profilesTab, "clicked"));

    auto *profileName = findItem(findItem, window->contentItem(), "appearance-profile-name");
    auto *save = findItem(findItem, window->contentItem(), "appearance-profile-save");
    auto *load = findItem(findItem, window->contentItem(), "appearance-profile-load");
    auto *removeProfile = findItem(findItem, window->contentItem(), "appearance-profile-remove");
    QVERIFY(profileName && save && load && removeProfile);
    QVERIFY(profileName->setProperty("text", "Review desk"));
    QVERIFY(QMetaObject::invokeMethod(save, "clicked"));
    auto profile = window->property("appearanceProfiles").value<QJSValue>().property(0);
    QCOMPARE(profile.property("name").toString(), QString("Review desk"));
    QCOMPARE(profile.property("positions").property("demo-a").property(0).toInt(), 901);

    QVERIFY(QMetaObject::invokeMethod(layoutTab, "clicked"));
    QVERIFY(QMetaObject::invokeMethod(resetLayout, "clicked"));
    QCOMPARE(window->property("cardStyle").toString(), QString("notes"));
    QCOMPARE(window->property("terminalDensity").toString(), QString("spacious"));
    QVERIFY(backend.agents().first().toMap().value("x").toInt() != 901);

    QVERIFY(QMetaObject::invokeMethod(classicCards, "clicked"));
    QVERIFY(QMetaObject::invokeMethod(themeTab, "clicked"));
    auto *arcadeChoice = findItem(findItem, window->contentItem(), "theme-choice-arcade");
    QVERIFY(arcadeChoice && arcadeChoice->isVisible() && QMetaObject::invokeMethod(arcadeChoice, "clicked"));
    QTRY_VERIFY(!themePicker->property("visible").toBool());
    QCOMPARE(window->property("cardStyle").toString(), QString("arcade"));
    QCOMPARE(window->property("terminalDensity").toString(), QString("compact"));
    QVERIFY(QMetaObject::invokeMethod(themeButton, "clicked"));
    QTRY_VERIFY(themePicker->property("opened").toBool());
    QVERIFY(QMetaObject::invokeMethod(profilesTab, "clicked"));
    QVERIFY(load->isEnabled() && QMetaObject::invokeMethod(load, "clicked"));
    QCOMPARE(window->property("cardStyle").toString(), QString());
    QCOMPARE(window->property("terminalDensity").toString(), QString("compact"));
    QCOMPARE(backend.agents().first().toMap().value("x").toInt(), 901);
    QTRY_VERIFY(!themePicker->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(themeButton, "clicked"));
    QTRY_VERIFY(themePicker->property("opened").toBool());
    QVERIFY(removeProfile->isEnabled() && QMetaObject::invokeMethod(removeProfile, "clicked"));
    QVERIFY(window->property("appearanceProfiles").value<QJSValue>().property(0).isNull());
    QVERIFY(QMetaObject::invokeMethod(themePicker, "close"));
    QTRY_VERIFY(!themePicker->property("visible").toBool());
    QQmlComponent stripComponent(&engine, QUrl("qrc:/SessionStrip.qml"));
    QVERIFY2(stripComponent.isReady(), qPrintable(stripComponent.errorString()));
    QScopedPointer<QObject> narrowObject(stripComponent.createWithInitialProperties({
        {"shell", QVariant::fromValue(window)}, {"width", 235}, {"height", 43}}));
    auto *narrowStrip = qobject_cast<QQuickItem *>(narrowObject.data());
    QVERIFY2(narrowStrip, qPrintable(stripComponent.errorString()));
    narrowStrip->setParentItem(window->contentItem());
    narrowStrip->setZ(100);
    QVERIFY(window->setProperty("selected", "demo-a"));
    QTRY_VERIFY(narrowStrip->property("overflow").toBool());
    QTRY_COMPARE(narrowStrip->property("currentPage").toInt(), 0);
    auto *narrowViewport = findItem(findItem, narrowStrip, "session-tab-viewport");
    auto *narrowRow = findItem(findItem, narrowStrip, "session-tab-row");
    auto *nextTabs = findItem(findItem, narrowStrip, "next-session-tabs");
    QVERIFY(narrowViewport && narrowRow && nextTabs && nextTabs->isVisible());
    QTRY_VERIFY(narrowRow->width() > 0 && narrowRow->width() <= narrowViewport->width() + 0.01);
    QVERIFY(QMetaObject::invokeMethod(nextTabs, "clicked"));
    QTRY_COMPARE(narrowStrip->property("currentPage").toInt(), 1);
    QTRY_VERIFY(narrowRow->width() <= narrowViewport->width() + 0.01);
    QVERIFY(window->setProperty("selected", "demo-c"));
    QTRY_VERIFY(findItem(findItem, narrowStrip, "session-tab-demo-c"));
    narrowStrip->setWidth(900);
    QTRY_VERIFY(!narrowStrip->property("overflow").toBool());
    QTRY_COMPARE(narrowStrip->property("currentPage").toInt(), 0);
    QTRY_VERIFY(findItem(findItem, narrowStrip, "session-tab-demo-a"));
    auto *savedAgents = window->findChild<QObject *>("saved-agents");
    QVERIFY(savedAgents);
    QVERIFY(QMetaObject::invokeMethod(savedAgents, "openFor", Q_ARG(QVariant, QString())));
    QTRY_VERIFY(savedAgents->property("opened").toBool());
    auto *presets = findItem(findItem, window->contentItem(), "saved-agent-list");
    QVERIFY(presets);
    QTRY_VERIFY(presets->height() > 0 && presets->property("count").toInt() >= 12);
    const auto libraryHeight = savedAgents->property("height");
    const QVariantMap preset{{"name", "Fixture reviewer"}, {"provider", "codex"},
                             {"context", "Review fixture output."}, {"avatar", 1}};
    QVERIFY(QMetaObject::invokeMethod(savedAgents, "edit", Q_ARG(QVariant, preset), Q_ARG(QVariant, -1)));
    auto *savedContext = findItem(findItem, window->contentItem(), "saved-agent-context");
    auto *avatar = findItem(findItem, window->contentItem(), "saved-agent-avatar-4");
    auto *savePreset = findItem(findItem, window->contentItem(), "save-agent-preset");
    auto *contextHint = findItem(findItem, window->contentItem(), "saved-agent-context-hint");
    QVERIFY(savedContext && avatar && savePreset && contextHint);
    QVERIFY(!contextHint->isVisible());
    QVERIFY(savedContext->setProperty("text", ""));
    QTRY_VERIFY(contextHint->isVisible());
    QCOMPARE(savedAgents->property("height"), libraryHeight);
    QTRY_VERIFY(savedContext->isVisible() && savedContext->height() > 100);
    QVERIFY(savedContext->setProperty("text", "Use fixture evidence."));
    QTRY_VERIFY(!contextHint->isVisible());
    QVERIFY(QMetaObject::invokeMethod(avatar, "clicked"));
    QVERIFY(QMetaObject::invokeMethod(savePreset, "clicked"));
    auto saved = window->property("savedAgents").value<QJSValue>();
    const int last = saved.property("length").toInt() - 1;
    const auto entry = saved.property(last);
    QCOMPARE(entry.property("context").toString(), QString("Use fixture evidence."));
    QCOMPARE(entry.property("avatar").toInt(), 4);
    QVERIFY(QMetaObject::invokeMethod(savedAgents, "edit", Q_ARG(QVariant, entry.toVariant()), Q_ARG(QVariant, last)));
    QCOMPARE(savedContext->property("text").toString(), QString("Use fixture evidence."));
    QCOMPARE(savedAgents->property("avatarChoice").toInt(), 4);
    auto *launchReview = window->findChild<QObject *>("saved-agent-startup-context");
    QVERIFY(launchReview);
    QVERIFY(QMetaObject::invokeMethod(savedAgents, "launchPreset", Q_ARG(QVariant, entry.toVariant())));
    QTRY_VERIFY(launchReview->property("opened").toBool());
    QTRY_VERIFY(!savedAgents->property("visible").toBool());
    auto *launchContext = findItem(findItem, window->contentItem(), "saved-agent-launch-context");
    QVERIFY(launchContext);
    QCOMPARE(launchContext->property("text").toString(), QString("Use fixture evidence."));
    QVERIFY(launchContext->setProperty("text", "One-time context."));
    const auto savedAfterReview = window->property("savedAgents").value<QJSValue>().property(last);
    QCOMPARE(savedAfterReview.property("context").toString(), QString("Use fixture evidence."));
    QVERIFY(QMetaObject::invokeMethod(launchReview, "close"));
    QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
}

void BackendTest::savedAgentLaunch()
{
    QTemporaryDir settings;
    QVERIFY(settings.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    qputenv("RELAYGRID_LAUNCH", QFile::encodeName(settings.filePath("launch")));
    const auto deliveryPath = qEnvironmentVariable("RELAYGRID_DELIVERY");
    QFile::remove(deliveryPath);
    Backend backend(false);
    const auto source = [&backend] {
        for (const auto &entry : backend.agents()) {
            const auto node = entry.toMap();
            if (node.value("provider") == "claude" && !node.contains("kind"))
                return node.value("id").toString();
        }
        return QString();
    };
    QTRY_VERIFY(!source().isEmpty());
    QSignalSpy started(&backend, &Backend::sessionStarted);
    const QString context = "Review the fixture's evidence.\nList the remaining checks;";
    backend.launch("codex", settings.path(), "Fixture reviewer", "", 9, context, source());
    QTRY_COMPARE(started.size(), 1);
    const auto result = started.takeFirst();
    const auto id = result.at(0).toString();

    QCOMPARE(backend.wires(), QVariantList({QVariantMap{{"source", source()}, {"target", id}}}));
    const auto avatar = [&backend, &id] {
        for (const auto &entry : backend.agents()) {
            const auto node = entry.toMap();
            if (node.value("id") == id)
                return node.value("avatar");
        }
        return QVariant();
    };
    QCOMPARE(avatar(), QVariant(9));
    QVERIFY(!QFile::exists(deliveryPath));
    QFile command(settings.filePath("launch.command"));
    QVERIFY(command.open(QIODevice::ReadOnly));
    QVERIFY(command.readAll().endsWith("'--' 'Review the fixture'\\''s evidence.\nList the remaining checks;'"));
}

void BackendTest::closeSelectedProcess()
{
    QTemporaryDir settings;
    QVERIFY(settings.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    const int pid = qEnvironmentVariableIntValue("RELAYGRID_SOURCE");
    const int other = qEnvironmentVariableIntValue("RELAYGRID_TARGET");
    Backend backend(false);
    const auto find = [&backend](int wanted) {
        for (const auto &entry : backend.agents())
            if (entry.toMap().value("pid").toInt() == wanted)
                return entry.toMap().value("id").toString();
        return QString();
    };
    QTRY_VERIFY(!find(pid).isEmpty());
    const auto id = find(pid);
    QVERIFY(!find(other).isEmpty());
    backend.closeAgent(id);
    QTRY_VERIFY(find(pid).isEmpty());
    QVERIFY(!find(other).isEmpty());
}

QTEST_MAIN(BackendTest)
#include "backend_test.moc"
