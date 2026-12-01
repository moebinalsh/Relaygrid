#include "process-info.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <ctime>
#include <unistd.h>

namespace {
QByteArray readFile(const QString &path, qint64 limit = 65536)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.read(limit) : QByteArray();
}

QString processPath(int pid)
{
    return QString("/proc/%1").arg(pid);
}
}

QList<int> ownedProcessIds()
{
    QList<int> pids;
    const auto entries = QDir("/proc").entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Unsorted);
    for (const auto &entry : entries) {
        bool numeric;
        const int pid = entry.toInt(&numeric);
        if (numeric && isOwnedProcess(pid))
            pids.append(pid);
    }
    return pids;
}

bool isOwnedProcess(int pid)
{
    static const auto uid = getuid();
    return QFileInfo(processPath(pid)).ownerId() == uid;
}

ProcessStamp processStamp(int pid)
{
    const auto stat = readFile(processPath(pid) + "/stat", 8192);
    const auto end = stat.lastIndexOf(')');
    if (end < 0)
        return {};
    const auto fields = stat.mid(end + 2).split(' ');
    if (fields.size() < 20 || fields[0] == "Z")
        return {};
    static const auto boot = []() -> qint64 {
        timespec uptime{};
        return clock_gettime(CLOCK_BOOTTIME, &uptime) == 0 ? QDateTime::currentSecsSinceEpoch() - uptime.tv_sec : 0;
    }();
    const auto start = QString::fromLatin1(fields[19]);
    return {fields[1].toInt(), start, fields[11].toULongLong() + fields[12].toULongLong(),
            QString::fromLatin1(fields[2]), QString::fromLatin1(fields[5]),
            boot > 0 ? boot + start.toLongLong() / processCpuTicksPerSecond() : 0};
}

ProcessArguments processArguments(int pid, bool includeEnvironment)
{
    const auto root = processPath(pid);
    return {readFile(root + "/cmdline").split('\0'),
            includeEnvironment ? readFile(root + "/environ").split('\0') : QList<QByteArray>{}};
}

QString processExecutable(int pid) { return QFile::symLinkTarget(processPath(pid) + "/exe"); }
QString processDirectory(int pid) { return QFile::symLinkTarget(processPath(pid) + "/cwd"); }

QString processTerminal(int pid)
{
    for (int fd = 0; fd <= 2; ++fd) {
        const auto device = QFile::symLinkTarget(processPath(pid) + QString("/fd/%1").arg(fd));
        if (device.startsWith("/dev/pts/"))
            return device;
    }
    return {};
}

QStringList processOpenFiles(int pid)
{
    QStringList files;
    const QDir descriptors(processPath(pid) + "/fd");
    for (const auto &entry : descriptors.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System))
        files.append(entry.symLinkTarget());
    return files;
}

QString processBootId()
{
    static const auto boot = QString::fromLatin1(readFile("/proc/sys/kernel/random/boot_id").trimmed());
    return boot;
}

long processCpuTicksPerSecond()
{
    static const auto rate = qMax(1L, sysconf(_SC_CLK_TCK));
    return rate;
}
