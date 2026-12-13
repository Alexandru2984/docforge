#include <QtTest>

#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>

#ifdef Q_OS_UNIX
#include <csignal>
#include <unistd.h>
#endif

#include "processing/ProcessRunner.h"

using namespace df;

class TestProcessRunner : public QObject
{
    Q_OBJECT

private slots:
    void runsProgram();
    void reportsMissingProgram();
    void timesOutLongProgram();
    void cancelsLongProgram();
    void stopsHelperChildren();
    void boundsOutput();
    void buildsControlledEnvironment();
};

void TestProcessRunner::runsProgram()
{
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (qpdf.isEmpty())
        QSKIP("qpdf is not installed");
    ProcessSpec spec;
    spec.program = qpdf;
    spec.arguments = {QStringLiteral("--version")};
    spec.timeoutMs = 10000;
    const ProcessResult result = runProcess(spec);
    QVERIFY(result.started);
    QVERIFY(!result.failedToStart);
    QVERIFY(!result.timedOut);
    QVERIFY(!result.canceled);
    QCOMPARE(result.exitCode, 0);
    QVERIFY(result.standardOutput.contains(QStringLiteral("qpdf")));
}

void TestProcessRunner::reportsMissingProgram()
{
    ProcessSpec spec;
    spec.program = QStringLiteral("/nonexistent/docforge-missing-tool");
    spec.timeoutMs = 1000;
    const ProcessResult result = runProcess(spec);
    QVERIFY(!result.started);
    QVERIFY(result.failedToStart);
}

void TestProcessRunner::timesOutLongProgram()
{
    const QString sleep = QStandardPaths::findExecutable(QStringLiteral("sleep"));
    if (sleep.isEmpty())
        QSKIP("sleep is not available");
    ProcessSpec spec;
    spec.program = sleep;
    spec.arguments = {QStringLiteral("5")};
    spec.timeoutMs = 250;
    const ProcessResult result = runProcess(spec);
    QVERIFY(result.started);
    QVERIFY(result.timedOut);
    QVERIFY(!result.canceled);
    QVERIFY(result.durationMs < 6000);
}

void TestProcessRunner::cancelsLongProgram()
{
    const QString sleep = QStandardPaths::findExecutable(QStringLiteral("sleep"));
    if (sleep.isEmpty())
        QSKIP("sleep is not available");
    ProcessSpec spec;
    spec.program = sleep;
    spec.arguments = {QStringLiteral("5")};
    spec.timeoutMs = 10000;
    const ProcessResult result =
        runProcess(spec, [] { return true; });
    QVERIFY(result.started);
    QVERIFY(result.canceled);
    QVERIFY(!result.timedOut);
    QVERIFY(result.durationMs < 6000);
}

void TestProcessRunner::stopsHelperChildren()
{
#ifndef Q_OS_UNIX
    QSKIP("Process-group cancellation is verified on Unix only");
#else
    const QString shell = QStandardPaths::findExecutable(QStringLiteral("sh"));
    if (shell.isEmpty())
        QSKIP("sh is not available");
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString pidFile = directory.filePath(QStringLiteral("child.pid"));
    ProcessSpec spec;
    spec.program = shell;
    spec.arguments = {QStringLiteral("-c"),
                      QStringLiteral("sh -c 'trap \"\" TERM; echo $$ > \"$1\"; exec sleep 5' "
                                     "sh \"$1\" & wait"),
                      QStringLiteral("sh"), pidFile};
    spec.timeoutMs = 10000;
    const ProcessResult result = runProcess(spec, [&pidFile] {
        QFile file(pidFile);
        return file.open(QIODevice::ReadOnly) && !file.readAll().trimmed().isEmpty();
    });
    QVERIFY(result.started);
    QVERIFY(result.canceled);
    QFile file(pidFile);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const qint64 child = QString::fromLatin1(file.readAll()).trimmed().toLongLong();
    QVERIFY(child > 1);
    const auto stopped = [child] {
        if (::kill(pid_t(child), 0) != 0)
            return true;
#ifdef Q_OS_LINUX
        // An orphaned child may wait for its new parent to reap it.
        QFile status(QStringLiteral("/proc/%1/status").arg(child));
        return status.open(QIODevice::ReadOnly) && status.readAll().contains("State:\tZ");
#else
        return false;
#endif
    };
    QVERIFY2(QTest::qWaitFor(stopped, 2000), "The helper child process survived cancellation");
#endif
}

void TestProcessRunner::boundsOutput()
{
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (qpdf.isEmpty())
        QSKIP("qpdf is not installed");
    ProcessSpec spec;
    spec.program = qpdf;
    spec.arguments = {QStringLiteral("--help")};
    spec.timeoutMs = 10000;
    spec.maxOutputBytes = 64;
    const ProcessResult result = runProcess(spec);
    QVERIFY(result.started);
    QVERIFY(result.standardOutput.size() <= 64);
}

void TestProcessRunner::buildsControlledEnvironment()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QProcessEnvironment environment =
        controlledEnvironment(directory.path());
    QCOMPARE(environment.value(QStringLiteral("HOME")), directory.path());
    QCOMPARE(environment.value(QStringLiteral("LANG")), QStringLiteral("C.UTF-8"));
    QVERIFY(environment.contains(QStringLiteral("PATH")));
    QVERIFY(QFileInfo::exists(
        QDir(directory.path()).filePath(QStringLiteral("tmp"))));
}

QTEST_GUILESS_MAIN(TestProcessRunner)

#include "tst_processrunner.moc"
