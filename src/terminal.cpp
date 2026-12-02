#include "terminal.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QStandardPaths>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <fcntl.h>
#ifdef Q_OS_MACOS
#include <util.h>
#else
#include <pty.h>
#endif
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>

namespace {
#ifdef Q_OS_MACOS
// Qt maps the physical Control key to Meta on macOS.
constexpr auto terminalControl = Qt::MetaModifier;
#else
constexpr auto terminalControl = Qt::ControlModifier;
#endif

bool clipboardShortcut(Qt::KeyboardModifiers modifiers)
{
#ifdef Q_OS_MACOS
    if (modifiers == Qt::ControlModifier)
        return true;
#endif
    return modifiers == (Qt::ControlModifier | Qt::ShiftModifier);
}

VTermModifier modifiers(Qt::KeyboardModifiers keys)
{
    return VTermModifier((keys.testFlag(Qt::ShiftModifier) ? VTERM_MOD_SHIFT : 0)
                         | (keys.testFlag(terminalControl) ? VTERM_MOD_CTRL : 0)
                         | (keys.testFlag(Qt::AltModifier) ? VTERM_MOD_ALT : 0));
}

VTermColor terminalColor(const QColor &color)
{
    VTermColor result;
    vterm_color_rgb(&result, color.red(), color.green(), color.blue());
    return result;
}

int terminalButton(Qt::MouseButton button)
{
    switch (button) {
    case Qt::LeftButton: return 1;
    case Qt::MiddleButton: return 2;
    case Qt::RightButton: return 3;
    default: return 0;
    }
}
}

Terminal::Terminal(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    m_font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    m_font.setStyleHint(QFont::Monospace);
    m_font.setPixelSize(13);
    const QFontMetricsF metrics(m_font);
    m_cell = QSizeF(std::ceil(metrics.horizontalAdvance('M')), std::ceil(metrics.height()) + 2);
    m_baseline = metrics.ascent() + 1;
    setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
    setFlag(ItemAcceptsInputMethod);
    setActiveFocusOnTab(true);
    connect(this, &QQuickItem::activeFocusChanged, this, [this] {
        if (hasActiveFocus())
            vterm_state_focus_in(vterm_obtain_state(m_terminal));
        else
            vterm_state_focus_out(vterm_obtain_state(m_terminal));
        update();
    });
    m_reaper.setInterval(100);
    connect(&m_reaper, &QTimer::timeout, this, &Terminal::reapChildren);
    connect(&m_scrollProcess, &QProcess::finished, this, [this] { scrollTmux(); });
    resetTerminal();
}

Terminal::~Terminal()
{
    detach();
    for (const int pid : m_reap) {
        if (waitpid(pid, nullptr, WNOHANG) == 0) {
            kill(pid, SIGKILL);
            while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
        }
    }
    vterm_free(m_terminal);
}

void Terminal::resetTerminal()
{
    if (m_terminal)
        vterm_free(m_terminal);
    m_anchor = m_end = QPoint(-1, -1);
    m_history.clear();
    m_historyOffset = 0;
    m_cursor = true;
    m_mouseMode = m_mouseButton = 0;
    m_terminal = vterm_new(m_rows, m_columns);
    vterm_set_utf8(m_terminal, 1);
    m_screen = vterm_obtain_screen(m_terminal);
    vterm_screen_enable_altscreen(m_screen, 1);
    vterm_screen_enable_reflow(m_screen, true);
    static const VTermScreenCallbacks callbacks = [] {
        VTermScreenCallbacks result{};
        result.settermprop = [](VTermProp property, VTermValue *value, void *user) {
            auto *term = static_cast<Terminal *>(user);
            if (property == VTERM_PROP_CURSORVISIBLE)
                term->m_cursor = value->boolean != 0;
            if (property == VTERM_PROP_MOUSE)
                term->m_mouseMode = value->number;
            return 1;
        };
        result.sb_pushline = [](int cols, const VTermScreenCell *cells, void *user) {
            auto *term = static_cast<Terminal *>(user);
            if (term->m_history.size() >= 1600)
                term->m_history.removeFirst();
            term->m_history.append(QList<VTermScreenCell>(cells, cells + cols));
            if (term->m_historyOffset)
                term->m_historyOffset = qMin(term->m_historyOffset + 1, int(term->m_history.size()));
            return 1;
        };
        result.sb_popline = [](int cols, VTermScreenCell *cells, void *user) {
            auto *term = static_cast<Terminal *>(user);
            if (term->m_history.isEmpty())
                return 0;
            const auto line = term->m_history.takeLast();
            term->m_historyOffset = qMin(term->m_historyOffset, int(term->m_history.size()));
            for (int col = 0; col < cols; ++col) {
                if (col < line.size()) {
                    cells[col] = line[col];
                } else {
                    cells[col] = {};
                    cells[col].width = 1;
                    vterm_state_get_default_colors(vterm_obtain_state(term->m_terminal), &cells[col].fg, &cells[col].bg);
                }
            }
            return 1;
        };
        result.sb_clear = [](void *user) {
            auto *term = static_cast<Terminal *>(user);
            term->m_history.clear();
            term->m_historyOffset = 0;
            return 1;
        };
        return result;
    }();
    vterm_screen_set_callbacks(m_screen, &callbacks, this);
    vterm_output_set_callback(m_terminal, [](const char *data, size_t size, void *user) {
        static_cast<Terminal *>(user)->send(data, size);
    }, this);
    vterm_screen_reset(m_screen, 1);
    applyColors();
}

void Terminal::applyColors()
{
    const auto fg = terminalColor(m_foreground);
    const auto bg = terminalColor(m_background);
    vterm_screen_set_default_colors(m_screen, &fg, &bg);
    auto *state = vterm_obtain_state(m_terminal);
    for (int i = 0; i < qMin(16, m_palette.size()); ++i) {
        const auto value = m_palette[i].value<QColor>();
        if (value.isValid()) {
            const auto color = terminalColor(value);
            vterm_state_set_palette_color(state, i, &color);
        }
    }
    update();
}

void Terminal::setForeground(const QColor &color)
{
    if (color == m_foreground || !color.isValid())
        return;
    m_foreground = color;
    applyColors();
    emit colorsChanged();
}

void Terminal::setBackground(const QColor &color)
{
    if (color == m_background || !color.isValid())
        return;
    m_background = color;
    applyColors();
    emit colorsChanged();
}

void Terminal::setPalette(const QVariantList &palette)
{
    if (palette == m_palette)
        return;
    m_palette = palette;
    applyColors();
    emit colorsChanged();
}

bool Terminal::connectTarget(const QVariantMap &target)
{
    const auto pane = target.value("pane").toString();
    const auto session = target.value("session").toString();
    if (target.value("transport") == "tmux") {
        static const QRegularExpression tmuxPane("^%[0-9]+$");
        static const QRegularExpression tmuxSession("^\\$[0-9]+$");
        const auto socket = target.value("socket").toString();
        if (!tmuxPane.match(pane).hasMatch() || !tmuxSession.match(session).hasMatch()
                || (!socket.isEmpty() && !QDir::isAbsolutePath(socket)))
            return false;
        QStringList arguments;
        if (!socket.isEmpty())
            arguments << "-S" << socket;
        arguments << "attach-session" << "-t" << session << ";" << "switch-client" << "-t" << pane;
        if (!attach("tmux", arguments, {}))
            return false;
        m_tmuxPane = pane;
        m_tmuxSocket = socket;
        return true;
    }
    if (target.value("transport") == "herdr" && !pane.isEmpty()) {
        auto env = QProcessEnvironment::systemEnvironment();
        for (const auto &key : {"HERDR_SOCKET_PATH", "HERDR_CLIENT_SOCKET_PATH", "HERDR_SESSION",
                                "HERDR_PANE_ID", "HERDR_TAB_ID", "HERDR_WORKSPACE_ID"})
            env.remove(QString::fromLatin1(key));
        const auto socket = target.value("socket").toString();
        if (!socket.isEmpty())
            env.insert("HERDR_SOCKET_PATH", socket);
        if (!session.isEmpty())
            env.insert("HERDR_SESSION", session);
        m_herdr = attach("herdr", {"agent", "attach", pane}, env);
        return m_herdr;
    }
    return false;
}

bool Terminal::openCodexAgents()
{
    auto codex = QStandardPaths::findExecutable("codex");
    if (codex.isEmpty())
        codex = QDir::homePath() + "/.local/share/mise/command-wrappers/bin/codex";
    return attach(codex, {"agents"}, {});
}

bool Terminal::attach(const QString &program, const QStringList &args, QProcessEnvironment environment)
{
    detach();
    const QString executable = QStandardPaths::findExecutable(program);
    if (executable.isEmpty())
        return false;
    if (environment.isEmpty())
        environment = QProcessEnvironment::systemEnvironment();
    environment.insert("TERM", "xterm-256color");
    environment.insert("COLORTERM", "truecolor");
    environment.remove("TMUX");
    environment.remove("TMUX_PANE");

    // The process is multithreaded. Prepare arguments in the parent so the
    // child only performs async-signal-safe operations after forkpty.
    QList<QByteArray> argBytes{QFile::encodeName(executable)};
    QList<QByteArray> envBytes;
    for (const auto &arg : args)
        argBytes << arg.toUtf8();
    for (const auto &entry : environment.toStringList())
        envBytes << entry.toUtf8();
    QList<char *> argv, envp;
    for (auto &entry : argBytes) argv << entry.data();
    for (auto &entry : envBytes) envp << entry.data();
    argv << nullptr;
    envp << nullptr;
    char **argvData = argv.data();
    char **envData = envp.data();
    const char *path = argvData[0];
    winsize size{static_cast<unsigned short>(m_rows), static_cast<unsigned short>(m_columns), 0, 0};
    int fd = -1;
    const int pid = forkpty(&fd, nullptr, nullptr, &size);
    if (pid == 0) {
        execve(path, argvData, envData);
        constexpr char error[] = "Unable to start the terminal client.\r\n";
        const auto written = ::write(STDERR_FILENO, error, sizeof(error) - 1);
        Q_UNUSED(written);
        _exit(127);
    }
    if (pid < 0)
        return false;

    m_pid = pid;
    m_fd = fd;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    m_reader = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    m_writer = new QSocketNotifier(fd, QSocketNotifier::Write, this);
    m_writer->setEnabled(false);
    connect(m_reader, &QSocketNotifier::activated, this, &Terminal::receive);
    connect(m_writer, &QSocketNotifier::activated, this, &Terminal::flush);
    m_reaper.start();
    emit connectedChanged();
    return true;
}

void Terminal::closePty()
{
    if (m_fd < 0)
        return;
    for (QSocketNotifier *notifier : {m_reader.data(), m_writer.data()}) {
        notifier->setEnabled(false);
        notifier->deleteLater();
    }
    m_reader = m_writer = nullptr;
    close(m_fd);
    m_fd = -1;
    m_pending.clear();
    emit connectedChanged();
}

void Terminal::detach()
{
    m_snapshot.clear();
    m_windowFrame = {};
    m_tmuxPane.clear();
    m_tmuxSocket.clear();
    m_herdr = false;
    m_tmuxScroll = 0;
    closePty();
    if (m_pid > 0) {
        if (waitpid(m_pid, nullptr, WNOHANG) == 0) {
            kill(m_pid, SIGHUP);
            m_reap << m_pid;
        }
        m_pid = -1;
    }
    resetTerminal();
}

void Terminal::reapChildren()
{
    for (auto it = m_reap.begin(); it != m_reap.end();) {
        const auto status = waitpid(*it, nullptr, WNOHANG);
        if (status > 0 || (status < 0 && errno == ECHILD))
            it = m_reap.erase(it);
        else
            ++it;
    }
    if (m_pid > 0 && waitpid(m_pid, nullptr, WNOHANG) == m_pid) {
        m_pid = -1;
        receive();
    }
    if (m_reap.isEmpty() && m_pid < 0)
        m_reaper.stop();
}

void Terminal::receive()
{
    if (m_fd < 0)
        return;
    char bytes[16384];
    for (int i = 0; i < 16; ++i) {
        const auto count = ::read(m_fd, bytes, sizeof(bytes));
        if (count > 0)
            vterm_input_write(m_terminal, bytes, count);
        else if (count < 0 && errno == EINTR)
            continue;
        else {
            if (count == 0 || errno != EAGAIN)
                closePty();
            break;
        }
    }
    vterm_screen_flush_damage(m_screen);
    update();
}

void Terminal::send(const char *data, qsizetype size)
{
    if (m_fd < 0 || size <= 0 || m_pending.size() + size > 262144)
        return;
    m_pending.append(data, size);
    flush();
}

void Terminal::flush()
{
    while (m_fd >= 0 && !m_pending.isEmpty()) {
        const auto count = ::write(m_fd, m_pending.constData(), m_pending.size());
        if (count > 0)
            m_pending.remove(0, count);
        else if (count < 0 && errno == EINTR)
            continue;
        else if (count < 0 && errno == EAGAIN)
            break;
        else {
            closePty();
            return;
        }
    }
    if (m_writer)
        m_writer->setEnabled(!m_pending.isEmpty());
}

void Terminal::geometryChange(const QRectF &now, const QRectF &before)
{
    QQuickPaintedItem::geometryChange(now, before);
    resizeTerminal();
}

void Terminal::resizeTerminal()
{
    if (!m_terminal)
        return;
    const int rows = qBound(3, int((height() - 2 * padding) / m_cell.height()), 160);
    const int columns = qBound(10, int((width() - 2 * padding) / m_cell.width()), 300);
    if (rows == m_rows && columns == m_columns)
        return;
    m_rows = rows;
    m_columns = columns;
    m_anchor = m_end = QPoint(-1, -1);
    vterm_set_size(m_terminal, rows, columns);
    if (m_fd >= 0) {
        const winsize size{static_cast<unsigned short>(rows), static_cast<unsigned short>(columns), 0, 0};
        ioctl(m_fd, TIOCSWINSZ, &size);
    }
    if (!m_snapshot.isEmpty() && !connected())
        paintSnapshot();
    update();
}

QString Terminal::cellText(const VTermScreenCell &cell) const
{
    if (cell.chars[0] == UINT32_MAX)
        return {};
    char32_t chars[VTERM_MAX_CHARS_PER_CELL];
    int count = 0;
    while (count < VTERM_MAX_CHARS_PER_CELL && cell.chars[count] != 0) {
        chars[count] = cell.chars[count];
        ++count;
    }
    return QString::fromUcs4(chars, count);
}

QColor Terminal::cellColor(VTermColor color) const
{
    vterm_screen_convert_color_to_rgb(m_screen, &color);
    return QColor(color.rgb.red, color.rgb.green, color.rgb.blue);
}

bool Terminal::displayCell(int row, int col, VTermScreenCell &cell) const
{
    if (row >= m_historyOffset)
        return vterm_screen_get_cell(m_screen, {row - m_historyOffset, col}, &cell);
    const auto &line = m_history[m_history.size() - m_historyOffset + row];
    if (col >= line.size())
        return false;
    cell = line[col];
    return true;
}

void Terminal::paint(QPainter *painter)
{
    painter->fillRect(boundingRect(), m_background);
    if (!m_windowFrame.isNull()) {
        const auto size = QSizeF(m_windowFrame.size()).scaled(boundingRect().size(), Qt::KeepAspectRatio);
        const QRectF target((width() - size.width()) / 2, (height() - size.height()) / 2,
                            size.width(), size.height());
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        painter->drawImage(target, m_windowFrame);
        return;
    }
    const int start = qMin(m_anchor.y() * m_columns + m_anchor.x(), m_end.y() * m_columns + m_end.x());
    const int end = qMax(m_anchor.y() * m_columns + m_anchor.x(), m_end.y() * m_columns + m_end.x());
    VTermPos cursor{};
    vterm_state_get_cursorpos(vterm_obtain_state(m_terminal), &cursor);
    painter->setRenderHint(QPainter::TextAntialiasing);
    for (int row = 0; row < m_rows; ++row) {
        for (int col = 0; col < m_columns; ++col) {
            VTermScreenCell cell{};
            if (!displayCell(row, col, cell) || cell.chars[0] == UINT32_MAX)
                continue;
            const QRectF rect(padding + col * m_cell.width(), padding + row * m_cell.height(),
                              m_cell.width() * qMax(1, int(cell.width)), m_cell.height());
            const int index = row * m_columns + col;
            const bool selected = start != end && index >= start && index <= end;
            const bool caret = connected() && !m_historyOffset && m_cursor && row == cursor.row && col == cursor.col;
            QColor fg = VTERM_COLOR_IS_DEFAULT_FG(&cell.fg) ? m_foreground : cellColor(cell.fg);
            QColor bg = VTERM_COLOR_IS_DEFAULT_BG(&cell.bg) ? m_background : cellColor(cell.bg);
            if (cell.attrs.reverse)
                qSwap(fg, bg);
            if (selected || (caret && hasActiveFocus()))
                qSwap(fg, bg);
            if (bg != m_background)
                painter->fillRect(rect, bg);
            if (caret && !hasActiveFocus()) {
                painter->setPen(fg);
                painter->drawRect(rect.adjusted(0, 0, -1, -1));
            }
            if (!cell.chars[0] || cell.attrs.conceal)
                continue;
            QFont font = m_font;
            font.setBold(cell.attrs.bold);
            font.setItalic(cell.attrs.italic);
            font.setUnderline(cell.attrs.underline);
            font.setStrikeOut(cell.attrs.strike);
            painter->setFont(font);
            painter->setPen(fg);
            painter->drawText(QPointF(rect.x(), rect.y() + m_baseline), cellText(cell));
        }
    }
}

void Terminal::keyPressEvent(QKeyEvent *event)
{
    const auto key = event->key();
    const auto mods = event->modifiers();
    if (clipboardShortcut(mods) && key == Qt::Key_C) {
        copy();
        return;
    }
    if (clipboardShortcut(mods) && key == Qt::Key_V) {
        paste();
        return;
    }
    if (mods == Qt::ShiftModifier && (key == Qt::Key_PageUp || key == Qt::Key_PageDown)) {
        scroll((key == Qt::Key_PageUp ? 1 : -1) * qMax(3, m_rows - 2), true);
        return;
    }
    if (m_historyOffset) {
        m_historyOffset = 0;
        m_anchor = m_end = QPoint(-1, -1);
        update();
    }
    static const QHash<int, VTermKey> keys{
        {Qt::Key_Return,VTERM_KEY_ENTER}, {Qt::Key_Enter,VTERM_KEY_ENTER},
        {Qt::Key_Tab,VTERM_KEY_TAB}, {Qt::Key_Backtab,VTERM_KEY_TAB},
        {Qt::Key_Backspace,VTERM_KEY_BACKSPACE}, {Qt::Key_Escape,VTERM_KEY_ESCAPE},
        {Qt::Key_Up,VTERM_KEY_UP}, {Qt::Key_Down,VTERM_KEY_DOWN},
        {Qt::Key_Left,VTERM_KEY_LEFT}, {Qt::Key_Right,VTERM_KEY_RIGHT},
        {Qt::Key_Home,VTERM_KEY_HOME}, {Qt::Key_End,VTERM_KEY_END},
        {Qt::Key_PageUp,VTERM_KEY_PAGEUP}, {Qt::Key_PageDown,VTERM_KEY_PAGEDOWN},
        {Qt::Key_Delete,VTERM_KEY_DEL}, {Qt::Key_Insert,VTERM_KEY_INS}
    };
    if (keys.contains(key))
        vterm_keyboard_key(m_terminal, keys.value(key), modifiers(mods));
    else if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
        vterm_keyboard_key(m_terminal, VTermKey(VTERM_KEY_FUNCTION(key - Qt::Key_F1 + 1)), modifiers(mods));
    else if (mods.testFlag(terminalControl) && key >= Qt::Key_A && key <= Qt::Key_Z)
        vterm_keyboard_unichar(m_terminal, 'a' + key - Qt::Key_A, modifiers(mods));
    else if (!event->text().isEmpty()) {
        for (const auto codepoint : event->text().toUcs4())
            vterm_keyboard_unichar(m_terminal, codepoint, modifiers(mods & ~Qt::ShiftModifier));
    } else {
        event->ignore();
        return;
    }
    event->accept();
}

void Terminal::inputMethodEvent(QInputMethodEvent *event)
{
    for (const auto codepoint : event->commitString().toUcs4())
        vterm_keyboard_unichar(m_terminal, codepoint, VTERM_MOD_NONE);
    event->accept();
}

QVariant Terminal::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (query == Qt::ImCursorRectangle) {
        VTermPos position{};
        vterm_state_get_cursorpos(vterm_obtain_state(m_terminal), &position);
        return QRectF(padding + position.col * m_cell.width(), padding + position.row * m_cell.height(),
                      m_cell.width(), m_cell.height());
    }
    return QQuickPaintedItem::inputMethodQuery(query);
}

QPoint Terminal::cellAt(const QPointF &position) const
{
    return {qBound(0, int((position.x() - padding) / m_cell.width()), m_columns - 1),
            qBound(0, int((position.y() - padding) / m_cell.height()), m_rows - 1)};
}

void Terminal::mousePressEvent(QMouseEvent *event)
{
    forceActiveFocus();
    const auto point = cellAt(event->position());
    if (connected() && !m_historyOffset && m_mouseMode && !event->modifiers().testFlag(Qt::ShiftModifier)) {
        m_mouseButton = terminalButton(event->button());
        vterm_mouse_move(m_terminal, point.y(), point.x(), modifiers(event->modifiers()));
        vterm_mouse_button(m_terminal, m_mouseButton, true, modifiers(event->modifiers()));
    } else if (event->button() == Qt::LeftButton) {
        m_anchor = m_end = point;
        update();
    }
}

void Terminal::mouseMoveEvent(QMouseEvent *event)
{
    const auto point = cellAt(event->position());
    if (m_mouseButton)
        vterm_mouse_move(m_terminal, point.y(), point.x(), modifiers(event->modifiers()));
    else if (event->buttons().testFlag(Qt::LeftButton)) {
        m_end = point;
        update();
    }
}

void Terminal::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_mouseButton) {
        vterm_mouse_button(m_terminal, m_mouseButton, false, modifiers(event->modifiers()));
        m_mouseButton = 0;
    }
}

void Terminal::scrollTmux()
{
    if (!connected() || m_tmuxPane.isEmpty() || !m_tmuxScroll || m_scrollProcess.state() != QProcess::NotRunning)
        return;
    const int amount = std::exchange(m_tmuxScroll, 0);
    const auto count = QString::number(qAbs(amount));
    const QString action = amount > 0 ? "scroll-up" : "scroll-down";
    const QString scrollCommand = QString("send-keys -t %1 -X -N %2 %3").arg(m_tmuxPane, count, action);
    // The target is a validated tmux pane ID. -F tests the server format
    // directly, so no command passes through a shell.
    const QString enter = amount > 0
        ? QString("copy-mode -e -t %1 ; %2").arg(m_tmuxPane, scrollCommand)
        : QString();
    QStringList arguments;
    if (!m_tmuxSocket.isEmpty())
        arguments << "-S" << m_tmuxSocket;
    arguments << "if-shell" << "-F" << "-t" << m_tmuxPane << "#{pane_in_mode}" << scrollCommand << enter;
    m_scrollProcess.start("tmux", arguments);
}

void Terminal::scroll(int steps, bool local)
{
    if (!steps)
        return;
    if (connected() && !m_tmuxPane.isEmpty() && (local || !m_mouseMode)) {
        m_tmuxScroll = qBound(-120, m_tmuxScroll + steps, 120);
        scrollTmux();
        return;
    }
    if (!local && connected() && m_mouseMode) {
        for (int i = 0; i < qMin(qAbs(steps), 8); ++i)
            vterm_mouse_button(m_terminal, steps > 0 ? 4 : 5, true, VTERM_MOD_NONE);
        return;
    }
    if (m_herdr && steps > 0 && m_history.isEmpty()) {
        emit historyRequested();
        return;
    }
    m_historyOffset = qBound(0, m_historyOffset + steps, int(m_history.size()));
    m_anchor = m_end = QPoint(-1, -1);
    update();
}

void Terminal::wheelEvent(QWheelEvent *event)
{
    if (m_wheelScrollsParent && event->modifiers() == Qt::NoModifier) {
        event->ignore();
        return;
    }
    const int delta = event->angleDelta().y() ? event->angleDelta().y() : event->pixelDelta().y() * 4;
    if (!delta) {
        event->ignore();
        return;
    }
    const auto point = cellAt(event->position());
    if (connected() && m_mouseMode)
        vterm_mouse_move(m_terminal, point.y(), point.x(), modifiers(event->modifiers()));
    scroll((delta > 0 ? 1 : -1) * qBound(1, qAbs(delta) / 40, 15),
           event->modifiers().testFlag(Qt::ShiftModifier));
    event->accept();
}

void Terminal::paste()
{
    // A copied escape or newline must not become a terminal keypress.
    QString text = QGuiApplication::clipboard()->text().left(65536);
    for (auto &ch : text) {
        if (ch.unicode() < 32 || (ch.unicode() >= 127 && ch.unicode() <= 159)
            || ch.unicode() == 0x2028 || ch.unicode() == 0x2029)
            ch = ' ';
    }
    const auto bytes = text.toUtf8();
    vterm_keyboard_start_paste(m_terminal);
    send(bytes.constData(), bytes.size());
    vterm_keyboard_end_paste(m_terminal);
}

void Terminal::copy()
{
    if (m_anchor == m_end)
        return;
    const int a = m_anchor.y() * m_columns + m_anchor.x();
    const int b = m_end.y() * m_columns + m_end.x();
    QString result, line;
    for (int index = qMin(a, b); index <= qMax(a, b); ++index) {
        VTermScreenCell cell{};
        displayCell(index / m_columns, index % m_columns, cell);
        if (!cell.chars[0])
            line += ' ';
        else
            line += cellText(cell);
        if (index % m_columns == m_columns - 1) {
            result += line.trimmed() + '\n';
            line.clear();
        }
    }
    QGuiApplication::clipboard()->setText(result + line.trimmed());
}

void Terminal::feed(const QByteArray &input)
{
    vterm_input_write(m_terminal, input.constData(), input.size());
    vterm_screen_flush_damage(m_screen);
    update();
}

void Terminal::showSnapshot(const QString &text)
{
    if (connected() || (text == m_snapshot && m_windowFrame.isNull()))
        return;
    m_windowFrame = {};
    m_snapshot = text;
    paintSnapshot();
}

void Terminal::showWindowImage(const QVariant &value)
{
    if (connected())
        return;
    const auto image = value.value<QImage>();
    if (image.isNull() || image.cacheKey() == m_windowFrame.cacheKey())
        return;
    m_windowFrame = image;
    m_snapshot.clear();
    update();
}

void Terminal::paintSnapshot()
{
    resetTerminal();
    QString normalized = m_snapshot;
    normalized.replace("\r\n", "\n");
    while (normalized.endsWith('\n'))
        normalized.chop(1);
    const auto lines = normalized.split('\n');
    feed(lines.mid(qMax(qsizetype(0), lines.size() - m_rows)).join("\r\n").toUtf8());
}

void Terminal::preview()
{
    detach();
    feed("\x1b[38;5;4mclaude\x1b[0m  ~/work/api-service\r\n\r\n"
         "\x1b[1mReview the API migration handoff.\x1b[0m\r\n\r\n"
         "The schema matches the migration plan.\r\n"
         "The retry policy is the last open item.\r\n\r\n"
         "\x1b[32m> \x1b[0m");
}
