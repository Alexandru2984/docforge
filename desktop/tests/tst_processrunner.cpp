#include <QtTest>

#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>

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
