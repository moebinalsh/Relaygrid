#include "threads.h"
#include "process-info.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace {
QString sessionsDirectory()
{
    return qEnvironmentVariable("CODEX_HOME", QDir::homePath() + "/.codex") + "/sessions";
}

QJsonObject sessionMeta(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const auto first = QJsonDocument::fromJson(file.readLine(262144)).object();
    return first.value("type") == "session_meta" ? first.value("payload").toObject() : QJsonObject();
}

const QRegularExpression uuid(
    "^[0-9a-fA-F]{8}(?:-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}$");

QJsonObject spawnInfo(const QJsonObject &meta)
{
    return meta.value("source").toObject().value("subagent").toObject().value("thread_spawn").toObject();
}

QString workerParent(const QJsonObject &meta)
{
    return spawnInfo(meta).value("parent_thread_id").toString(meta.value("parent_thread_id").toString());
}

QString workerLabel(const QJsonObject &meta)
{
    const auto spawn = spawnInfo(meta);
    const auto path = meta.value("agent_path").toString(spawn.value("agent_path").toString());
    auto task = path.section('/', -1).trimmed().left(64);
    task.replace('_', ' ');
    task.replace('-', ' ');
    if (!task.isEmpty() && task != "root") {
        task[0] = task.at(0).toUpper();
        return task;
    }
    const auto role = spawn.value("agent_role").toString(meta.value("agent_role").toString());
    return role.isEmpty() || role == "default" ? QObject::tr("Codex worker")
                                               : QObject::tr("%1 worker").arg(role.left(44));
}

void collectTaskRefs(const QJsonObject &row, QSet<QString> &refs)
{
    const auto payload = row.value("payload").toObject();
    const auto type = payload.value("type").toString();
    QStringList messages;
    if (row.value("type") == "event_msg" && type == "user_message")
        messages << payload.value("message").toString();
    else if (row.value("type") == "response_item" && type == "message" && payload.value("role") == "user") {
        for (const auto &part : payload.value("content").toArray())
            messages << part.toObject().value("text").toString();
    }
    static const QRegularExpression reference(R"(\[RelayGrid task ([a-f0-9-]{36})\])");
    for (const auto &message : messages) {
        auto matches = reference.globalMatch(message);
        while (matches.hasNext())
            refs.insert(matches.next().captured(1));
    }
}

struct TurnEvent {
    QString type;
    qint64 timestamp = 0;
};

TurnEvent scanTail(const QString &path, QStringList *activity = nullptr, QJsonObject *limits = nullptr, QSet<QString> *taskRefs = nullptr, QVariantMap *tokens = nullptr)
{
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
        return {};
    if (file.size() > 524288) {
        file.seek(file.size() - 524288);
        file.readLine(524288);
    }
    TurnEvent lastEvent;
    while (!file.atEnd()) {
        const auto row = QJsonDocument::fromJson(file.readLine(524288)).object();
        if (taskRefs)
            collectTaskRefs(row, *taskRefs);
        const auto payload = row.value("payload").toObject();
        const auto type = payload.value("type").toString();
        if (row.value("type") == "event_msg"
                && (type == "task_started" || type == "task_complete" || type == "turn_aborted")) {
            const auto timestamp = QDateTime::fromString(row.value("timestamp").toString(), Qt::ISODateWithMs);
            lastEvent = {type, timestamp.isValid() ? timestamp.toSecsSinceEpoch() : 0};
        }
        if (row.value("type") == "event_msg" && type == "token_count") {
            const auto sample = payload.value("rate_limits").toObject();
            if (limits && sample.value("limit_id") == "codex"
                    && (sample.value("primary").isObject() || sample.value("secondary").isObject()))
                *limits = sample;
            if (tokens) {
                const auto total = payload.value("info").toObject().value("total_token_usage").toObject();
                const auto input = total.value("input_tokens").toInteger(-1);
                const auto output = total.value("output_tokens").toInteger(-1);
                const auto count = total.value("total_tokens").toInteger(-1);
                if (input >= 0 && output >= 0 && count >= 0)
                    *tokens = {{"input", input}, {"output", output}, {"total", count}};
            }
        }
        if (activity && row.value("type") == "response_item" && type == "message") {
            const auto role = payload.value("role").toString();
            if (role != "assistant")
                continue;
            QStringList paragraphs;
            for (const auto &item : payload.value("content").toArray()) {
                const auto text = item.toObject().value("text").toString();
                if (!text.trimmed().isEmpty())
                    paragraphs << text.left(5500);
            }
            if (!paragraphs.isEmpty()) {
                activity->append(paragraphs.join("\n"));
                if (activity->size() > 10)
                    activity->removeFirst();
            }
        }
    }
    return lastEvent;
}
struct CachedThread {
    QDateTime modified;
    qint64 size = -1;
    QJsonObject meta;
    TurnEvent event;
    bool eventRead = false;
    QJsonObject limits;
    QSet<QString> taskRefs;
    QVariantMap tokens;
};

CachedThread cachedThread(const QFileInfo &file, bool includeEvent)
{
    static QMutex mutex;
    static QHash<QString, CachedThread> cache;
    QMutexLocker lock(&mutex);
    if (cache.size() > 280)
        cache.clear();
    auto &entry = cache[file.absoluteFilePath()];
    if (entry.size != file.size() || entry.modified != file.lastModified()) {
        const auto meta = sessionMeta(file.absoluteFilePath());
        const auto previousTokens = file.size() > entry.size && meta.value("id") == entry.meta.value("id")
            ? entry.tokens : QVariantMap{};
        entry = {file.lastModified(), file.size(), meta, {}, false, {}, {}, previousTokens};
    }
    if (includeEvent && !entry.eventRead) {
        entry.event = scanTail(file.absoluteFilePath(), nullptr, &entry.limits, &entry.taskRefs, &entry.tokens);
        entry.eventRead = true;
    }
    return entry;
}

bool hasFreshTurn(const CachedThread &thread, qint64 now, qint64 startedAt = 0)
{
    const auto recorded = thread.event.timestamp > 0 ? thread.event.timestamp : thread.modified.toSecsSinceEpoch();
    return thread.event.type == "task_started" && recorded + 2 >= startedAt
        && thread.modified.isValid() && now - thread.modified.toSecsSinceEpoch() <= 600;
}

}

QString codexThreadForProcess(int pid, const QList<int> &related)
{
    const auto directory = sessionsDirectory();
    const auto canonical = QFileInfo(directory).canonicalFilePath();
    const auto root = (canonical.isEmpty() ? QDir::cleanPath(directory) : canonical) + '/';
    QSet<QString> roots;
    QSet<QString> parents;
    auto inspect = [&](int owner) {
        for (const auto &path : processOpenFiles(owner)) {
            if (!path.startsWith(root) || !path.endsWith(".jsonl"))
                continue;
            const QFileInfo info(path);
            const auto meta = cachedThread(info, false).meta;
            const auto id = meta.value("id").toString();
            if (!uuid.match(id).hasMatch())
                continue;
            if (!spawnInfo(meta).isEmpty() || uuid.match(workerParent(meta)).hasMatch()) {
                const auto session = meta.value("session_id").toString();
                const auto parent = uuid.match(session).hasMatch() && session != id ? session : workerParent(meta);
                if (uuid.match(parent).hasMatch() && parent != id)
                    parents.insert(parent);
            } else {
                roots.insert(id);
            }
        }
    };
    inspect(pid);
    for (const auto owner : related)
        inspect(owner);

    if (roots.size() == 1)
        return *roots.cbegin();
    if (roots.isEmpty() && parents.size() == 1)
        return *parents.cbegin();

    const auto words = processArguments(pid).words;
    const auto resume = words.indexOf("resume");
    if (resume > 0 && resume + 1 < words.size()) {
        const auto id = QString::fromLatin1(words[resume + 1]);
        if (uuid.match(id).hasMatch())
            return id;
    }
    return {};
}

void includeCodexThreads(QVariantList &agents, QVariantList &usage,
                         const QVariantMap &knownSessions, const QVariantMap &delegations,
                         const QVariantMap &confirmedSessions)
{
    const auto today = QDateTime::currentDateTimeUtc().date();
    const auto limit = QDateTime::currentDateTime().addDays(-1);
    QFileInfoList files;
    for (int offset = 0; offset <= 2; ++offset) {
        const QDir day(sessionsDirectory() + '/' + today.addDays(-offset).toString("yyyy/MM/dd"));
        files.append(day.entryInfoList({"rollout-*.jsonl"}, QDir::Files | QDir::Readable, QDir::Time));
    }
    std::sort(files.begin(), files.end(), [](const QFileInfo &a, const QFileInfo &b) {
        return a.lastModified() > b.lastModified();
    });

    const bool anyCodex = std::any_of(agents.begin(), agents.end(), [](const QVariant &item) {
        const auto agent = item.toMap();
        return agent.value("provider") == "codex" && !agent.value("privateSession").toBool();
    });
    const auto now = QDateTime::currentSecsSinceEpoch();
    if (anyCodex) {
        for (const auto &file : files.mid(0, 12)) {
            const auto limits = cachedThread(file, true).limits;
            for (const auto &key : {"primary", "secondary"}) {
                const auto window = limits.value(key).toObject();
                const auto minutes = window.value("window_minutes").toInt();
                const auto used = window.value("used_percent").toDouble(-1);
                if (minutes > 0 && used >= 0 && used <= 100 && window.value("resets_at").toInteger() > now)
                    usage.append(QVariantMap{{"minutes", minutes}, {"percent", used},
                                             {"resetsAt", window.value("resets_at").toInteger()}});
            }
            if (!usage.isEmpty())
                break;
        }
    }

    QHash<QString, QVariantMap> threads;
    QStringList workerOrder;
    for (const auto &file : files.mid(0, 140)) {
        if (file.lastModified() < limit)
            break;
        const auto path = file.absoluteFilePath();
        const auto meta = cachedThread(file, false).meta;
        const auto id = meta.value("id").toString();
        if (!uuid.match(id).hasMatch())
            continue;
        if (threads.contains(id))
            continue;
        const auto parent = workerParent(meta);
        const bool worker = uuid.match(parent).hasMatch() && parent != id;
        const auto title = worker ? workerLabel(meta) : QObject::tr("Codex thread");
        const auto cwd = meta.value("cwd").toString();
        QVariantMap node{{"id", "thread:" + id}, {"kind", worker ? "worker" : "thread"},
                         {"name", title}, {"provider", "codex"}, {"codexThread", id},
                         {"project", QFileInfo(cwd).fileName()}, {"cwd", cwd},
                         {"rollout", path}, {"parentThread", parent},
                         {"rootThread", meta.value("session_id").toString()}};
        if (worker && workerOrder.size() < 36) {
            const auto cached = cachedThread(file, true);
            const auto created = QDateTime::fromString(meta.value("timestamp").toString(), Qt::ISODateWithMs);
            if (created.isValid() && created.toSecsSinceEpoch() > 0)
                node.insert("createdAt", created.toSecsSinceEpoch());
            const auto event = cached.event.type;
            node.insert("workerState", event == "task_complete" ? "done" : event == "turn_aborted"
                        ? "stopped" : hasFreshTurn(cached, now) ? "working" : "unknown");
            workerOrder.append(id);
        }
        threads.insert(id, node);
    }

    QHash<QString, qsizetype> activeById;
    QHash<QString, QStringList> claims;
    for (qsizetype i = 0; i < agents.size(); ++i) {
        const auto node = agents.at(i).toMap();
        if (node.value("provider") != "codex" || node.value("privateSession").toBool())
            continue;
        const auto id = node.value("id").toString();
        activeById.insert(id, i);
        const auto thread = node.value("codexThread").toString();
        if (!thread.isEmpty())
            claims[thread].append(id);
    }

    const auto associate = [&](const QString &thread, const QString &id) {
        if (!activeById.contains(id) || claims.contains(thread))
            return;
        auto node = agents.at(activeById.value(id)).toMap();
        if (!node.value("codexThread").toString().isEmpty())
            return;
        node.insert("codexThread", thread);
        agents[activeById.value(id)] = node;
        claims[thread].append(id);
    };

    // A submitted task reference identifies the selected terminal even when
    // a different terminal is holding the same transcript open.
    QHash<QString, QSet<QString>> referenceClaims;
    if (!delegations.isEmpty()) {
        QSet<QString> parentsChecked;
        const auto addRefs = [&](const QString &parent, const QString &path) {
            if (path.isEmpty())
                return;
            for (const auto &ref : cachedThread(QFileInfo(path), true).taskRefs) {
                const auto saved = delegations.value(ref).toMap();
                const auto agentId = saved.value("agent").toString();
                if (saved.value("expires").toLongLong() > now && activeById.contains(agentId))
                    referenceClaims[parent].insert(agentId);
            }
        };
        for (const auto &id : workerOrder) {
            const auto worker = threads.value(id);
            const auto parent = worker.value("parentThread").toString();
            if (!parentsChecked.contains(parent)) {
                parentsChecked.insert(parent);
                addRefs(parent, threads.value(parent).value("rollout").toString());
            }
            // Direct workers may retain the submitted message in their
            // inherited history after it has left the parent's recent tail.
            if (worker.value("rootThread") == parent)
                addRefs(parent, worker.value("rollout").toString());
        }
    }

    QHash<QString, QStringList> verifiedByAgent;
    for (auto it = referenceClaims.cbegin(); it != referenceClaims.cend(); ++it) {
        if (it.value().size() == 1)
            verifiedByAgent[*it.value().cbegin()].append(it.key());
    }

    const auto confirm = [&](const QString &thread, const QString &id) {
        for (const auto &other : claims.value(thread)) {
            if (other == id)
                continue;
            auto node = agents.at(activeById.value(other)).toMap();
            node.remove("codexThread");
            agents[activeById.value(other)] = node;
        }
        auto node = agents.at(activeById.value(id)).toMap();
        const auto previous = node.value("codexThread").toString();
        if (!previous.isEmpty() && previous != thread) {
            claims[previous].removeAll(id);
            if (claims.value(previous).isEmpty())
                claims.remove(previous);
        }
        node.insert("codexThread", thread);
        node.insert("confirmedCodexThread", true);
        agents[activeById.value(id)] = node;
        claims[thread] = {id};
    };

    QSet<QString> verifiedThreads;
    for (auto it = verifiedByAgent.cbegin(); it != verifiedByAgent.cend(); ++it) {
        if (it.value().size() != 1)
            continue;
        const auto thread = it.value().first();
        confirm(thread, it.key());
        verifiedThreads.insert(thread);
    }

    for (auto it = confirmedSessions.cbegin(); it != confirmedSessions.cend(); ++it) {
        const auto id = it.value().toString();
        if (!activeById.contains(id) || verifiedByAgent.contains(id) || verifiedThreads.contains(it.key()))
            continue;
        const auto detected = agents.at(activeById.value(id)).toMap().value("codexThread").toString();
        if (detected.isEmpty() || detected == it.key())
            confirm(it.key(), id);
    }

    QHash<QString, QStringList> knownByAgent;
    for (auto it = knownSessions.cbegin(); it != knownSessions.cend(); ++it) {
        const auto id = it.value().toString();
        if (activeById.contains(id))
            knownByAgent[id].append(it.key());
    }
    for (auto it = knownByAgent.cbegin(); it != knownByAgent.cend(); ++it) {
        if (it.value().size() == 1)
            associate(it.value().first(), it.key());
    }

    for (auto it = activeById.cbegin(); it != activeById.cend(); ++it) {
        auto node = agents.at(it.value()).toMap();
        const auto path = threads.value(node.value("codexThread").toString()).value("rollout").toString();
        if (path.isEmpty())
            continue;
        const auto cached = cachedThread(QFileInfo(path), true);
        const auto created = QDateTime::fromString(cached.meta.value("timestamp").toString(), Qt::ISODateWithMs);
        if (created.isValid() && created.toSecsSinceEpoch() > 0)
            node.insert("createdAt", created.toSecsSinceEpoch());
        if (!cached.tokens.isEmpty())
            node.insert("tokenUsage", cached.tokens);
        if (cached.event.type == "task_complete" || cached.event.type == "turn_aborted")
            node.insert("activityState", "idle");
        else if (hasFreshTurn(cached, now, node.value("processStartedAt").toLongLong()))
            node.insert("activityState", "working");
        agents[it.value()] = node;
    }

    const QSet<QString> workers(workerOrder.cbegin(), workerOrder.cend());
    for (const auto &id : workerOrder) {
        auto worker = threads.value(id);
        worker.remove("rootThread");
        const auto parent = worker.value("parentThread").toString();
        const auto live = claims.value(parent);
        if (live.size() == 1)
            worker.insert("parent", live.first());
        else if (workers.contains(parent))
            worker.insert("parent", "thread:" + parent);
        agents.append(worker);
    }
}

QString codexThreadActivity(const QString &path)
{
    if (!QDir::cleanPath(path).startsWith(QDir::cleanPath(sessionsDirectory()) + '/')
            || !path.endsWith(".jsonl"))
        return {};
    QStringList messages;
    scanTail(path, &messages);
    return messages.join("\n\n").right(18000);
}
