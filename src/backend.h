#pragma once

#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QNetworkAccessManager>
#include <QTimer>
#include <QObject>
#include <QSettings>
#include <QSet>
#include <QThreadPool>
#include <QVariant>
#include <QString>
#include <functional>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(int hiddenWorkerCount READ hiddenWorkerCount NOTIFY agentsChanged)
    Q_PROPERTY(QVariantList agents READ agents NOTIFY agentsChanged)
    Q_PROPERTY(QVariantList codexUsage READ codexUsage NOTIFY usageChanged)
    Q_PROPERTY(QVariantList wires READ wires NOTIFY wiresChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool demo READ demo CONSTANT)
    Q_PROPERTY(QVariantMap updateInfo READ updateInfo NOTIFY updateInfoChanged)
    Q_PROPERTY(bool canUndoArrange READ canUndoArrange NOTIFY arrangementChanged)
    Q_PROPERTY(bool demoWorkerRunning READ demoWorkerRunning NOTIFY demoWorkerChanged)

public:
    explicit Backend(bool demo, QObject *parent = nullptr);
    int hiddenWorkerCount() const { return m_hiddenWorkers.size(); }
    QVariantList agents() const { return m_agents; }
    QVariantList codexUsage() const { return m_codexUsage; }
    QVariantList wires() const { return m_wires; }
    QString message() const { return m_message; }
    bool busy() const { return m_actionBusy; }
    bool demo() const { return m_demo; }
    bool canUndoArrange() const { return !m_previousLayout.isEmpty(); }
    bool demoWorkerRunning() const { return m_demoWorkerRunning; }

    QVariantMap updateInfo() const { return m_updateInfo; }
    Q_INVOKABLE void checkForUpdates();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void trackProcess(int pid, const QString &title);
    Q_INVOKABLE void untrackProcess(const QString &id);
    Q_INVOKABLE void arrange(bool byProvider = false, const QString &layout = {});
    Q_INVOKABLE void undoArrange();
    Q_INVOKABLE void resetArrange();
    Q_INVOKABLE QVariantMap graphLayoutSnapshot() const;
    Q_INVOKABLE void restoreGraphLayout(const QVariantMap &snapshot);
    Q_INVOKABLE void runDemoWorker();
    Q_INVOKABLE void renameAgent(const QString &id, const QString &title);
    Q_INVOKABLE void setNewestLayout(bool enabled);
    Q_INVOKABLE void removeAgents(const QStringList &ids);
    Q_INVOKABLE void restoreHiddenWorkers();
    Q_INVOKABLE void closeAgent(const QString &id);
    Q_INVOKABLE void place(const QString &id, double x, double y);
    Q_INVOKABLE void link(const QString &source, const QString &target);
    Q_INVOKABLE void unlink(const QString &source, const QString &target);
    Q_INVOKABLE QVariant contextDraft(const QString &source, const QString &target) const;
    Q_INVOKABLE void saveContextDraft(const QString &source, const QString &target, const QString &text);
    Q_INVOKABLE void requestTerminalFrames(const QStringList &ids, const QString &view = {},
                                           const QStringList &missing = {});
    Q_INVOKABLE bool hasWindowFrame(const QString &id) const;
    Q_INVOKABLE bool renderWindowFrame(const QString &id, QObject *surface) const;
    Q_INVOKABLE void paneHistory(const QString &id);
    Q_INVOKABLE void inspectThread(const QString &id);
    Q_INVOKABLE void capture(const QString &source);
    Q_INVOKABLE void copyContext(const QString &source, const QString &text);
    Q_INVOKABLE void prepareDelegation(const QString &id, const QString &task);
    Q_INVOKABLE void pasteContext(const QString &source, const QString &target, const QString &text);
    Q_INVOKABLE void resolveApproval(const QString &id, const QString &fingerprint, bool approve);
    Q_INVOKABLE QVariantMap terminalTarget(const QString &id) const;
    Q_INVOKABLE void requestWindowPreviewPermission();
    Q_INVOKABLE void focusTerminal(const QString &id, const QString &address);
    Q_INVOKABLE void openPane(const QString &id);
    Q_INVOKABLE void requestModels(int request, const QString &provider, const QString &directory);
    Q_INVOKABLE void launchPrivate(const QString &directory, const QString &title, const QString &model = {});
    Q_INVOKABLE void launch(const QString &provider, const QString &directory, const QString &title,
                            const QString &model = {}, int avatar = -1, const QString &context = {},
                            const QString &source = {});

signals:
    void updateInfoChanged();
    void modelsReady(int request, const QVariantList &models);
    void agentsChanged();
    void arrangementChanged();
    void demoWorkerChanged();
    void wiresChanged();
    void usageChanged();
    void messageChanged();
    void busyChanged();
    void savedLaunchAccepted();
    void sessionStarted(const QString &id);
    void terminalFramesReady(const QVariantMap &frames);
    void paneHistoryLoaded(const QString &id, const QString &text);
    void threadInspected(const QString &id, const QString &text);
    void captured(const QString &id, const QString &text);

private:
    QNetworkAccessManager m_updateNetwork;
    QVariantMap m_updateInfo;
    void setUpdateInfo(const QString &state, const QVariantMap &details = {});
    using Work = std::function<QVariantMap()>;
    QVariantMap agent(const QString &id) const;
    void commitArrangement(QVariantMap positions);
    void applyDiscovery(QVariantList result);
    void restoreResumedSessions(const QVariantList &agents);
    void applyActivitySamples(QVariantList &agents, const QVariantMap &samples);
    void setMessage(const QString &text);
    void saveGraph();
    void run(Work work);
    void publishFrames(const QVariantMap &frames);
    void startFrameRefresh();
    void pasteInto(const QVariantMap &destination, QString payload);

    QSettings m_settings;
    QVariantList m_agents;
    QVariantList m_wires;
    QVariantMap m_positions;
    QVariantMap m_beforeNewest;
    bool m_newestLayout = false;
    QSet<QString> m_hiddenWorkers;
    QVariantList m_demoHiddenWorkers;
    QVariantMap m_titles;
    QVariantMap m_tracked;
    QVariantMap m_contextDrafts;
    QVariantMap m_codexSessionIds;
    QVariantMap m_pendingDelegations;
    QVariantMap m_confirmedCodexSessionIds;
    QVariantMap m_cpuSamples;
    QHash<QString, qint64> m_recentCpuWork;
    QSet<QString> m_privateIds;
    QSet<QString> m_missedAgents;
    bool m_scanBusy = false;
    bool m_scanQueued = false;
    QVariantMap m_previousLayout;
    QString m_message;
    QVariantMap m_pendingLaunches;
    QVariantMap m_sessionAvatars;
    bool m_demo;
    bool m_actionBusy = false;
    bool m_activityBusy = false;
    bool m_demoWorkerRunning = false;
    QString m_demoActivity;
    QVariantList m_codexUsage;
    QTimer m_scanTimer;
    QFutureWatcher<QVariantMap> m_scan;
    QFutureWatcher<QVariantMap> m_action;
    QFutureWatcher<QVariantMap> m_activity;
    QString m_requestedActivity;
    QThreadPool m_framePool;
    QFutureWatcher<QVariantMap> m_paneFrames;
    QFutureWatcher<QVariantMap> m_windowFrames;
    QStringList m_visibleFrames;
    QString m_frameView;
    QElapsedTimer m_frameClock;
    QHash<QString, qint64> m_windowRefreshTimes;
    QStringList m_pendingPaneFrames;
    QStringList m_pendingWindowFrames;
    QVariantMap m_lastFrames;
    QStringList m_frameOrder;
    QFutureWatcher<QString> m_focus;
    bool m_focusBusy = false;
    QString m_focusQueuedId;
    QString m_focusQueuedAddress;
    bool m_paneFramesBusy = false;
    bool m_windowFramesBusy = false;
};
