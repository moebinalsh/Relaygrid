#pragma once
#include <QVariant>

QString codexThreadForProcess(int pid, const QList<int> &related = {});
void includeCodexThreads(QVariantList &agents, QVariantList &usage,
                         const QVariantMap &knownSessions = {}, const QVariantMap &delegations = {},
                         const QVariantMap &confirmedSessions = {});
QString codexThreadActivity(const QString &path);
