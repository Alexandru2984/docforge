#include <QtTest>

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QListWidget>
#include <QPdfDocument>
#include <QTemporaryDir>

#include "TestJobs.h"
#include "core/Database.h"
#include "processing/Capabilities.h"
#include "processing/HelperRuntime.h"
#include "processing/JobManager.h"
#include "ui/PageOrganizerDialog.h"

using namespace df;

namespace {

QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}

QByteArray hashFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(&file);
    return hash.result();
}

QString extracted(const QString &path, int page)
{
    QPdfDocument document;
    document.load(path);
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (document.status() == QPdfDocument::Status::Ready)
            break;
        QTest::qWait(20);
    }
    return document.getAllText(page).text();
}

}  // namespace

class TestOrganizerWorkflow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void completeOrganizerWorkflow();
};

void TestOrganizerWorkflow::initTestCase()
{
    const QString venv =
        QStringLiteral(DOCFORGE_SOURCE_DIR) + QStringLiteral("/.venv/bin/python");
    if (QFileInfo::exists(venv))
        qputenv("DOCFORGE_HELPER_PYTHON", venv.toUtf8());
    if (!HelperRuntime::instance().available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The organizer helper runtime is required");
        QSKIP("The helper runtime is not available");
    }
}

void TestOrganizerWorkflow::cleanupTestCase() {}

void TestOrganizerWorkflow::completeOrganizerWorkflow()
{
    QTemporaryDir home;
    QTemporaryDir output;
    QVERIFY(home.isValid());
    QVERIFY(output.isValid());
    qputenv("DOCFORGE_DESKTOP_HOME", home.path().toUtf8());

    const QString simple = fixturePath(QStringLiteral("simple.pdf"));
    const QString rotated = fixturePath(QStringLiteral("rotated.pdf"));
    const QByteArray simpleHash = hashFile(simple);
    const QByteArray rotatedHash = hashFile(rotated);

    Database database;
    QString error;
    QVERIFY2(database.open(home.filePath(QStringLiteral("organizer.db")), &error),
             qPrintable(error));
    JobManager jobs(&database, Capabilities::detect());
    PageOrganizerDialog dialog(&jobs, &database, {simple, rotated}, output.path());
    QCOMPARE(dialog.pageRowCount(), 6);

    // Rotate simple page 3, duplicate it, remove two pages, crop, insert and
    // move a blank page; verify the actual page plan after each UI action.
    dialog.selectPageRows({2});
    dialog.rotateSelectedPages(90);
    QCOMPARE(dialog.pages().at(2).rotation, 90);
    dialog.duplicateSelectedPages();
    QCOMPARE(dialog.pageRowCount(), 7);
    dialog.selectPageRows({0, 5});
    dialog.removeSelectedPages();
    QCOMPARE(dialog.pageRowCount(), 5);
    dialog.selectPageRows({1});
    dialog.cropSelectedPages(10, 20, 30, 40);
    QCOMPARE(dialog.pages().at(1).crop[0], 10.0);
    dialog.insertBlankPage(QSizeF(200, 300));
    QCOMPARE(dialog.pageRowCount(), 6);
    QVERIFY(dialog.pages().at(2).blank);
    dialog.selectPageRows({2});
    dialog.moveSelectedPages(1);
    QVERIFY(dialog.pages().at(3).blank);
    dialog.moveSelectedPages(-1);
    QVERIFY(dialog.pages().at(2).blank);
    dialog.undoOrganizer();
    QVERIFY(!dialog.pages().at(2).blank);
    dialog.redoOrganizer();
    QVERIFY(dialog.pages().at(2).blank);
    QCOMPARE(dialog.pageRowCount(), 6);

    const QList<OrganizerPage> expected = dialog.pages();
    QCOMPARE(expected.at(0).blank, false);
    QVERIFY(!expected.at(1).blank);
    QCOMPARE(expected.at(1).rotation, 90);
    QCOMPARE(expected.at(1).crop[0], 10.0);
    QCOMPARE(expected.at(2).blank, true);
    QCOMPARE(expected.at(2).blankSize, QSizeF(200, 300));

    // Save and reload an organizer draft.
    const QString draftPath = home.filePath(QStringLiteral("organizer-draft.json"));
    QVERIFY2(dialog.saveDraftToFile(QStringLiteral("Acceptance plan"), draftPath,
                                    &error),
             qPrintable(error));
    QVERIFY(QFileInfo::exists(draftPath));
    QVERIFY(database.draftForSource(QStringLiteral("organizer"), QString())
                .id > 0);
    PageOrganizerDialog restored(&jobs, &database, {}, output.path());
    QVERIFY2(restored.loadPlanFile(draftPath, &error), qPrintable(error));
    QCOMPARE(restored.pageRowCount(), expected.size());
    for (int index = 0; index < expected.size(); ++index) {
        QCOMPARE(restored.pages().at(index).blank, expected.at(index).blank);
        QCOMPARE(restored.pages().at(index).rotation,
                 expected.at(index).rotation);
        QCOMPARE(restored.pages().at(index).crop[0], expected.at(index).crop[0]);
    }

    const QString target = output.filePath(QStringLiteral("organized.pdf"));
    const quint64 jobId = restored.exportTo(target, &error);
    QVERIFY2(jobId != 0, qPrintable(error));
    JobInfo info;
    QVERIFY(test::waitForJob(&jobs, jobId, &info));
    QCOMPARE(info.state, JobState::Succeeded);
    QCOMPARE(info.outputs.size(), 1);
    const QString exported = info.outputs.front();
    QVERIFY(QFileInfo::exists(exported));

    QPdfDocument document;
    document.load(exported);
    QTRY_COMPARE(document.status(), QPdfDocument::Status::Ready);
    QCOMPARE(document.pageCount(), expected.size());
    QCOMPARE(document.pagePointSize(0), QSizeF(595, 842));
    QCOMPARE(document.pagePointSize(2), QSizeF(200, 300));
    QVERIFY(document.pagePointSize(1).width() >
            document.pagePointSize(1).height());
    QVERIFY(extracted(exported, 0).contains(QStringLiteral("Page two heading")));
    QVERIFY(extracted(exported, 1).contains(QStringLiteral("Page three heading")));
    QVERIFY(extracted(exported, 2).trimmed().isEmpty());
    QVERIFY(extracted(exported, 3).contains(QStringLiteral("Page three heading")));
    QVERIFY(extracted(exported, 4).contains(QStringLiteral("Rotated ninety")));
    QVERIFY(extracted(exported, 5).contains(QStringLiteral("Rotated two seventy")));
    QCOMPARE(hashFile(simple), simpleHash);
    QCOMPARE(hashFile(rotated), rotatedHash);
}

QTEST_MAIN(TestOrganizerWorkflow)

#include "tst_organizerworkflow.moc"
