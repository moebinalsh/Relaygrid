#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

struct ProcessStamp {
    int parent = 0;
    QString start;
    quint64 cpuTicks = 0;
    QString group;
    QString foreground;
    qint64 startedAt = 0;
};

struct ProcessArguments {
    QList<QByteArray> words;
    QList<QByteArray> environment;
};

QList<int> ownedProcessIds();
bool isOwnedProcess(int pid);
ProcessStamp processStamp(int pid);
ProcessArguments processArguments(int pid, bool includeEnvironment = false);
QString processExecutable(int pid);
QString processDirectory(int pid);
QString processTerminal(int pid);
QStringList processOpenFiles(int pid);
QString processBootId();
long processCpuTicksPerSecond();
