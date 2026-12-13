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
#else
    process.setChildProcessModifier([] {
        if (::setpgid(0, 0) != 0)
            ::_exit(127);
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
