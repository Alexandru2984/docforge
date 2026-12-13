#include "processing/ProcessRunner.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>
#include <limits>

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

    QProcess process;
    process.setProgram(spec.program);
    process.setArguments(spec.arguments);
    if (!spec.workingDirectory.isEmpty())
        process.setWorkingDirectory(spec.workingDirectory);
    process.setProcessEnvironment(
        controlledEnvironment(spec.workingDirectory, spec.extraEnvironment));
    process.setProcessChannelMode(QProcess::SeparateChannels);
#ifdef Q_OS_UNIX
    // Give each external tool its own process group so cancellation also stops
    // helper children (OCR, LibreOffice, Ghostscript) rather than orphaning them.
    process.setChildProcessModifier([] { ::setpgid(0, 0); });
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
    const qint64 processId = process.processId();

    const auto stopTree = [&process, processId](bool force) {
#ifdef Q_OS_UNIX
        const int signal = force ? SIGKILL : SIGTERM;
        if (processId > 0 && ::kill(-pid_t(processId), signal) == 0)
            return;
#endif
        if (force)
            process.kill();
        else
            process.terminate();
    };

    const int timeout =
        spec.timeoutMs > 0 ? spec.timeoutMs : std::numeric_limits<int>::max();
    bool stopping = false;
    QElapsedTimer stopTimer;
    while (process.state() != QProcess::NotRunning) {
        if (!stopping && cancel && cancel()) {
            result.canceled = true;
            stopping = true;
            stopTimer.start();
            stopTree(false);
        }
        if (!stopping && timer.elapsed() >= timeout) {
            result.timedOut = true;
            stopping = true;
            stopTimer.start();
            stopTree(false);
        }
        process.waitForFinished(50);
        appendBounded(result.standardOutput, process.readAllStandardOutput(),
                      spec.maxOutputBytes);
        appendBounded(result.standardError, process.readAllStandardError(),
                      spec.maxOutputBytes);
        if (stopping && process.state() != QProcess::NotRunning &&
            stopTimer.elapsed() > 2500) {
            stopTree(true);
            process.waitForFinished(2000);
            break;
        }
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
