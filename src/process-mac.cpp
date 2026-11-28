#include "process-info.h"

#include <QFile>
#include <libproc.h>
#include <sys/proc.h>
#include <sys/proc_info.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <vector>

namespace {
bool bsdInfo(int pid, proc_bsdinfo &info)
{
    return proc_pidinfo(pid, PROC_PIDTBSDINFO, 0, &info, sizeof(info)) == sizeof(info);
}
}

QList<int> ownedProcessIds()
{
    QList<int> result;
    const int bytes = proc_listpids(PROC_UID_ONLY, getuid(), nullptr, 0);
    if (bytes <= 0)
        return result;
    std::vector<pid_t> pids(size_t(bytes) / sizeof(pid_t) + 32);
    const int filled = proc_listpids(PROC_UID_ONLY, getuid(), pids.data(), int(pids.size() * sizeof(pid_t)));
    for (int index = 0; index < filled / int(sizeof(pid_t)); ++index) {
        if (pids[index] > 1)
            result.append(pids[index]);
    }
    return result;
}

bool isOwnedProcess(int pid)
{
    proc_bsdinfo info{};
    return bsdInfo(pid, info) && info.pbi_uid == getuid() && info.pbi_status != SZOMB;
}

ProcessStamp processStamp(int pid)
{
    proc_bsdinfo info{};
    if (!bsdInfo(pid, info) || info.pbi_status == SZOMB || !info.pbi_start_tvsec)
        return {};
    proc_taskinfo task{};
    quint64 cpu = 0;
    if (proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &task, sizeof(task)) == sizeof(task))
        cpu = (task.pti_total_user + task.pti_total_system) / 1000;
    return {int(info.pbi_ppid), QString("%1.%2").arg(info.pbi_start_tvsec).arg(info.pbi_start_tvusec),
            cpu, QString::number(info.pbi_pgid), QString::number(static_cast<int>(info.e_tpgid)),
            qint64(info.pbi_start_tvsec)};
}

ProcessArguments processArguments(int pid, bool includeEnvironment)
{
    static const int bufferSize = [] {
        int maximum = 0;
        size_t length = sizeof(maximum);
        return sysctlbyname("kern.argmax", &maximum, &length, nullptr, 0) == 0
            ? qBound(4096, maximum, 2 * 1024 * 1024) : 262144;
    }();
    QByteArray buffer(bufferSize, '\0');
    size_t length = size_t(buffer.size());
    int mib[] = {CTL_KERN, KERN_PROCARGS2, pid};
    if (sysctl(mib, 3, buffer.data(), &length, nullptr, 0) != 0 || length <= sizeof(int))
        return {};
    int argc = 0;
    std::memcpy(&argc, buffer.constData(), sizeof(argc));
    const char *start = buffer.constData() + sizeof(argc);
    const char *end = buffer.constData() + length;
    // The kernel places the executable path and padding before argv.
    const auto *pathEnd = static_cast<const char *>(std::memchr(start, 0, size_t(end - start)));
    if (!pathEnd || argc < 1 || argc > end - pathEnd)
        return {};
    start = pathEnd + 1;
    while (start < end && !*start)
        ++start;
    ProcessArguments arguments;
    while (start < end) {
        const auto *wordEnd = static_cast<const char *>(std::memchr(start, 0, size_t(end - start)));
        if (!wordEnd)
            break;
        if (arguments.words.size() < argc)
            arguments.words.append(QByteArray(start, wordEnd - start));
        else if (includeEnvironment && wordEnd != start)
            arguments.environment.append(QByteArray(start, wordEnd - start));
        else
            break;
        start = wordEnd + 1;
    }
    return arguments;
}

QString processExecutable(int pid)
{
    char path[PROC_PIDPATHINFO_MAXSIZE]{};
    return proc_pidpath(pid, path, sizeof(path)) > 0 ? QFile::decodeName(path) : QString();
}

QString processDirectory(int pid)
{
    proc_vnodepathinfo info{};
    return proc_pidinfo(pid, PROC_PIDVNODEPATHINFO, 0, &info, sizeof(info)) == sizeof(info)
        ? QFile::decodeName(info.pvi_cdir.vip_path) : QString();
}

QString processTerminal(int pid)
{
    for (int fd = 0; fd <= 2; ++fd) {
        vnode_fdinfowithpath info{};
        if (proc_pidfdinfo(pid, fd, PROC_PIDFDVNODEPATHINFO, &info, sizeof(info)) != sizeof(info))
            continue;
        const auto path = QFile::decodeName(info.pvip.vip_path);
        if (path.startsWith("/dev/ttys") || path.startsWith("/dev/pts/"))
            return path;
    }
    return {};
}

QStringList processOpenFiles(int pid)
{
    QStringList paths;
    const int size = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, nullptr, 0);
    if (size <= 0)
        return paths;
    std::vector<proc_fdinfo> descriptors(size_t(size) / sizeof(proc_fdinfo) + 16);
    const int copied = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, descriptors.data(),
                                   int(descriptors.size() * sizeof(proc_fdinfo)));
    for (int index = 0; index < copied / int(sizeof(proc_fdinfo)); ++index) {
        const auto &entry = descriptors[index];
        if (entry.proc_fdtype != PROX_FDTYPE_VNODE)
            continue;
        vnode_fdinfowithpath info{};
        if (proc_pidfdinfo(pid, entry.proc_fd, PROC_PIDFDVNODEPATHINFO, &info, sizeof(info)) == sizeof(info))
            paths.append(QFile::decodeName(info.pvip.vip_path));
    }
    return paths;
}

QString processBootId()
{
    static const auto boot = [] {
        char id[128]{};
        size_t length = sizeof(id);
        if (sysctlbyname("kern.bootsessionuuid", id, &length, nullptr, 0) == 0)
            return QString::fromLatin1(id);
        timeval bootTime{};
        length = sizeof(bootTime);
        return sysctlbyname("kern.boottime", &bootTime, &length, nullptr, 0) == 0
            ? QString::number(bootTime.tv_sec) : QString("mac");
    }();
    return boot;
}

long processCpuTicksPerSecond() { return 1000000; }
