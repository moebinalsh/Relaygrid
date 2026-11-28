#pragma once

#include <QColor>
#include <QFont>
#include <QImage>
#include <QPoint>
#include <QPointer>
#include <QProcessEnvironment>
#include <QProcess>
#include <QQuickPaintedItem>
#include <QSocketNotifier>
#include <QTimer>
#include <QVariant>
#include <vterm.h>

class Terminal : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QColor foreground READ foreground WRITE setForeground NOTIFY colorsChanged)
    Q_PROPERTY(QColor background READ background WRITE setBackground NOTIFY colorsChanged)
    Q_PROPERTY(QVariantList ansiColors READ palette WRITE setPalette NOTIFY colorsChanged)
    Q_PROPERTY(bool wheelScrollsParent MEMBER m_wheelScrollsParent)
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)

public:
    explicit Terminal(QQuickItem *parent = nullptr);
    ~Terminal() override;

    QColor foreground() const { return m_foreground; }
    QColor background() const { return m_background; }
    QVariantList palette() const { return m_palette; }
    bool connected() const { return m_fd >= 0; }
    void setForeground(const QColor &value);
    void setBackground(const QColor &value);
    void setPalette(const QVariantList &value);
    void paint(QPainter *painter) override;

    bool attach(const QString &program, const QStringList &args, QProcessEnvironment environment);
    Q_INVOKABLE bool connectTarget(const QVariantMap &target);
    Q_INVOKABLE void detach();
    Q_INVOKABLE void preview();
    Q_INVOKABLE void showSnapshot(const QString &text);
    Q_INVOKABLE void showWindowImage(const QVariant &image);
    Q_INVOKABLE bool openCodexAgents();

signals:
    void connectedChanged();
    void colorsChanged();
    void historyRequested();

protected:
    void geometryChange(const QRectF &now, const QRectF &before) override;
    void keyPressEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    void resizeTerminal();
    void resetTerminal();
    void paintSnapshot();
    void applyColors();
    void receive();
    void send(const char *data, qsizetype size);
    void flush();
    void paste();
    void copy();
    void feed(const QByteArray &input);
    void closePty();
    void reapChildren();
    bool displayCell(int row, int col, VTermScreenCell &cell) const;
    void scroll(int steps, bool local);
    void scrollTmux();
    QPoint cellAt(const QPointF &position) const;
    QString cellText(const VTermScreenCell &cell) const;
    QColor cellColor(VTermColor color) const;

    static constexpr int padding = 8;
    bool m_wheelScrollsParent = false;
    int m_rows = 24;
    int m_columns = 80;
    int m_fd = -1;
    int m_pid = -1;
    QList<int> m_reap;
    QByteArray m_pending;
    QString m_snapshot;
    QImage m_windowFrame;
    QPointer<QSocketNotifier> m_reader;
    QPointer<QSocketNotifier> m_writer;
    QTimer m_reaper;
    VTerm *m_terminal = nullptr;
    VTermScreen *m_screen = nullptr;
    QColor m_foreground{"#a9b1d6"};
    QColor m_background{"#13141c"};
    QVariantList m_palette;
    QFont m_font;
    QSizeF m_cell;
    double m_baseline;
    bool m_cursor = true;
    QList<QList<VTermScreenCell>> m_history;
    int m_historyOffset = 0;
    QString m_tmuxPane;
    QString m_tmuxSocket;
    bool m_herdr = false;
    int m_tmuxScroll = 0;
    QProcess m_scrollProcess;
    int m_mouseMode = 0;
    int m_mouseButton = 0;
    QPoint m_anchor{-1, -1};
    QPoint m_end{-1, -1};
};
