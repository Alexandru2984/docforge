#include "processing/ProcessRunner.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <algorithm>
#include <limits>
#include <optional>

#ifdef Q_OS_UNIX
#include <csignal>
#include <unistd.h>
#endif

#if defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
#include <cstddef>
#include <cerrno>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#endif

namespace df {
namespace {

void appendBounded(QString &target, const QByteArray &data, int limit)
{
    if (data.isEmpty())
        return;
    const int remaining = limit - int(target.size());
    if (remaining <= 0)
        return;
    target.append(QString::fromLocal8Bit(data.constData(),
                                         std::min<int>(data.size(), remaining)));
}

#if defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
bool restrictInternetSockets()
{
    // Applied to the child and inherited by its descendants. Local IPC,
    // including the Unix sockets needed by some toolkits, still works.
    constexpr unsigned denied = SECCOMP_RET_ERRNO | EAFNOSUPPORT;
    sock_filter filters[] = {
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, arch)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AUDIT_ARCH_X86_64, 1, 0),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, nr)),
        BPF_JUMP(BPF_JMP | BPF_JGE | BPF_K, 0x40000000, 0, 1),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_socket, 0, 4),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, args[0])),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AF_INET, 1, 0),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AF_INET6, 0, 1),
        BPF_STMT(BPF_RET | BPF_K, denied),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
    };
    sock_fprog program{static_cast<unsigned short>(std::size(filters)), filters};
    return ::prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0 &&
           ::prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program) == 0;
}
#endif

}  // namespace

QProcessEnvironment controlledEnvironment(const QString &workingDirectory,
                                          const QProcessEnvironment &extra)
{
    QProcessEnvironment environment;
    const QProcessEnvironment system = QProcessEnvironment::systemEnvironment();

    QString path = system.value(QStringLiteral("PATH"));
    if (path.isEmpty())
        path = QStringLiteral("/usr/local/bin:/usr/bin:/bin");
    environment.insert(QStringLiteral("PATH"), path);

    const QString temp = QDir(workingDirectory).filePath(QStringLiteral("tmp"));
    QDir().mkpath(temp);
    environment.insert(QStringLiteral("HOME"), workingDirectory);
    environment.insert(QStringLiteral("XDG_CONFIG_HOME"), QDir(workingDirectory).filePath(QStringLiteral("config")));
    environment.insert(QStringLiteral("XDG_CACHE_HOME"), QDir(workingDirectory).filePath(QStringLiteral("cache")));
    environment.insert(QStringLiteral("XDG_DATA_HOME"), QDir(workingDirectory).filePath(QStringLiteral("data")));
    environment.insert(QStringLiteral("GSETTINGS_BACKEND"), QStringLiteral("memory"));
    environment.insert(QStringLiteral("TMPDIR"), temp);
    environment.insert(QStringLiteral("TMP"), temp);
    environment.insert(QStringLiteral("TEMP"), temp);
    environment.insert(QStringLiteral("LANG"), QStringLiteral("C.UTF-8"));
    environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    environment.insert(QStringLiteral("PYTHONDONTWRITEBYTECODE"), QStringLiteral("1"));
    environment.insert(QStringLiteral("PYTHONIOENCODING"), QStringLiteral("utf-8"));

#ifdef Q_OS_WIN
    for (const char *name : {"SystemRoot", "windir", "ComSpec", "PATHEXT",
                             "USERPROFILE", "APPDATA", "LOCALAPPDATA"}) {
        const QString key = QString::fromLatin1(name);
        if (system.contains(key))
            environment.insert(key, system.value(key));
    }
#endif

    for (const QString &key : extra.keys())
        environment.insert(key, extra.value(key));
    return environment;
}

ProcessResult runProcess(const ProcessSpec &spec, const CancelCheck &cancel)
{
    ProcessResult result;
    if (spec.program.trimmed().isEmpty()) {
        result.failedToStart = true;
        return result;
    }

    std::optional<QTemporaryDir> temporaryDirectory;
    QString workingDirectory = spec.workingDirectory;
    if (workingDirectory.isEmpty()) {
        temporaryDirectory.emplace();
        if (!temporaryDirectory->isValid()) {
            result.failedToStart = true;
            result.standardError = temporaryDirectory->errorString();
            return result;
        }
        workingDirectory = temporaryDirectory->path();
    }

    QProcess process;
    process.setProgram(spec.program);
    process.setArguments(spec.arguments);
    process.setWorkingDirectory(workingDirectory);
    process.setProcessEnvironment(
        controlledEnvironment(workingDirectory, spec.extraEnvironment));
    process.setProcessChannelMode(QProcess::SeparateChannels);
#ifdef Q_OS_UNIX
    // Give each external tool its own process group so cancellation also stops
    // helper children (OCR, LibreOffice, Ghostscript) rather than orphaning them.
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
    process.setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession |
                                     QProcess::UnixProcessFlag::CloseFileDescriptors);
#if defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
    process.setChildProcessModifier([&process] {
        if (!restrictInternetSockets())
            process.failChildProcessModifier("seccomp", errno);
    });
#endif
#else
    process.setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
    process.setChildProcessModifier([] {
        if (::setpgid(0, 0) != 0)
            ::_exit(127);
#if defined(Q_OS_LINUX) && defined(Q_PROCESSOR_X86_64)
        if (!restrictInternetSockets())
            ::_exit(127);
#endif
    });
#endif
#endif

    QElapsedTimer timer;
    timer.start();
    process.start();
    if (!process.waitForStarted(5000)) {
        result.failedToStart = true;
        result.standardError = process.errorString();
        result.durationMs = timer.elapsed();
        return result;
    }
    result.started = true;
    if (!spec.standardInput.isEmpty())
        process.write(spec.standardInput);
    process.closeWriteChannel();
    const auto stopTree = [&process] {
#ifdef Q_OS_UNIX
        // Stop the group before QProcess reaps its leader. A graceful signal
        // can stop the leader first and leave other members running.
        const qint64 processId = process.processId();
        if (processId > 0 && ::kill(-pid_t(processId), SIGKILL) == 0)
            return;
#endif
        process.kill();
    };

    const int timeout =
        spec.timeoutMs > 0 ? spec.timeoutMs : std::numeric_limits<int>::max();
    while (process.state() != QProcess::NotRunning) {
        if (cancel && cancel()) {
            result.canceled = true;
        } else if (timer.elapsed() >= timeout) {
            result.timedOut = true;
        }
        if (result.canceled || result.timedOut) {
            stopTree();
            process.waitForFinished(2000);
            break;
        }
        process.waitForFinished(50);
        appendBounded(result.standardOutput, process.readAllStandardOutput(),
                      spec.maxOutputBytes);
        appendBounded(result.standardError, process.readAllStandardError(),
                      spec.maxOutputBytes);
    }
    appendBounded(result.standardOutput, process.readAllStandardOutput(),
                  spec.maxOutputBytes);
    appendBounded(result.standardError, process.readAllStandardError(),
                  spec.maxOutputBytes);

    result.durationMs = timer.elapsed();
    if (process.exitStatus() == QProcess::CrashExit)
        result.crashed = true;
    else
        result.exitCode = process.exitCode();
    return result;
}

}  // namespace df
