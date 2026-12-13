#include <QtTest>

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPdfDocument>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>

#include "TestJobs.h"
#include "app/Application.h"
#include "core/Database.h"
#include "editor/EditorDocument.h"
#include "editor/EditorOverlay.h"
#include "pdf/PdfTab.h"
#include "processing/HelperRuntime.h"
#include "ui/MainWindow.h"

using namespace df;

namespace {

QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}

PdfTab *currentPdf(MainWindow &window)
{
    auto *tabs = window.findChild<QTabWidget *>(QStringLiteral("MainTabs"));
    return tabs ? qobject_cast<PdfTab *>(tabs->currentWidget()) : nullptr;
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

void clearDrafts(Database *database)
{
    if (!database)
        return;
    for (const DraftRecord &draft : database->drafts()) {
        database->removeDraft(draft.id);
        if (!draft.draftPath.isEmpty())
            QFile::remove(draft.draftPath);
    }
}

bool enableNativeText(MainWindow &window, PdfTab *tab)
{
    auto *native = window.findChild<QAction *>(QStringLiteral("NativeTextAction"));
    if (!native)
        return false;
    native->setChecked(true);
    for (int attempt = 0; attempt < 250 &&
                        !tab->editorOverlay()->nativeTextMode();
         ++attempt)
        QTest::qWait(20);
    return tab->editorOverlay()->nativeTextMode();
}

}  // namespace

class TestNativeTextWorkflow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void completeNativeTextWorkflow();
    void rejectsUnsupportedUnicode();
    void unsupportedFontStaysReadOnly();
    void editsMultiRunLineThroughUi();

private:
    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<Application> m_application;
};

void TestNativeTextWorkflow::initTestCase()
{
    m_home = std::make_unique<QTemporaryDir>();
    QVERIFY(m_home->isValid());
    qputenv("DOCFORGE_DESKTOP_HOME", m_home->path().toUtf8());
    const QString venv =
        QStringLiteral(DOCFORGE_SOURCE_DIR) + QStringLiteral("/.venv/bin/python");
    if (QFileInfo::exists(venv))
        qputenv("DOCFORGE_HELPER_PYTHON", venv.toUtf8());
    if (!HelperRuntime::instance().available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The native text helper is required");
        QSKIP("The helper runtime is not available");
    }
    QCoreApplication::setOrganizationName(QStringLiteral("DocForge"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("docforge.local"));
    QCoreApplication::setApplicationName(QStringLiteral("DocForge Desktop Test"));
    QSettings().clear();
    QString error;
    m_application = std::make_unique<Application>(*qApp);
    QVERIFY2(m_application->initialize(&error), qPrintable(error));
}

void TestNativeTextWorkflow::cleanupTestCase()
{
    m_application.reset();
    m_home.reset();
}

void TestNativeTextWorkflow::completeNativeTextWorkflow()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    MainWindow window(*m_application);
    window.resize(1200, 850);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.openPaths({source});
    PdfTab *tab = currentPdf(window);
    QVERIFY(tab);
    tab->setEditorActive(true);
    QTRY_VERIFY(tab->editorActive());
    QVERIFY(enableNativeText(window, tab));

    NativeTextRun heading;
    for (const NativeTextRun &run : tab->editorOverlay()->nativeRuns()) {
        if (run.text == QStringLiteral("Page one heading"))
            heading = run;
    }
    QVERIFY(heading.editable);
    const QPointF center = tab->view()->pageToViewport(0, heading.rect.center());
    QTest::mouseDClick(tab->editorOverlay(), Qt::LeftButton, Qt::NoModifier,
                       center.toPoint());
    auto *editor = tab->editorOverlay()->findChild<QLineEdit *>(
        QStringLiteral("InlineTextEditor"));
    QVERIFY(editor);
    editor->setText(QStringLiteral("Workflow replacement heading"));
    QTest::keyClick(editor, Qt::Key_Return);
    QTRY_COMPARE(tab->editor()->replacements().size(), 1);
    QCOMPARE(tab->editor()->replacements().first().newText,
             QStringLiteral("Workflow replacement heading"));

    // Undo and redo act on the staged replacement.
    QVERIFY(tab->editor()->undo());
    QCOMPARE(tab->editor()->replacements().size(), 0);
    QVERIFY(tab->editor()->redo());
    QCOMPARE(tab->editor()->replacements().size(), 1);

    // Autosave the draft, then recover it in a new window.
    QTRY_VERIFY_WITH_TIMEOUT(
        m_application->database()->draftForSource(QStringLiteral("editor"),
                                                  source)
                .id > 0,
        5000);
    const DraftRecord draft = m_application->database()->draftForSource(
        QStringLiteral("editor"), source);
    QVERIFY(draft.id > 0);
    QVERIFY(QFileInfo::exists(draft.draftPath));
    window.close();

    MainWindow recoveredWindow(*m_application);
    recoveredWindow.resize(1200, 850);
    recoveredWindow.show();
    QVERIFY(QTest::qWaitForWindowExposed(&recoveredWindow));
    recoveredWindow.recoverDraft(draft.id);
    QTRY_VERIFY(recoveredWindow.findChild<QTabWidget *>(
                    QStringLiteral("MainTabs"))->count() >= 3);
    PdfTab *recovered = currentPdf(recoveredWindow);
    QVERIFY(recovered);
    QTRY_VERIFY(recovered->editorActive());
    QTRY_COMPARE(recovered->editor()->replacements().size(), 1);
    QCOMPARE(recovered->editor()->replacements().first().newText,
             QStringLiteral("Workflow replacement heading"));

    const QString exported = m_home->filePath(QStringLiteral("native-workflow.pdf"));
    QString error;
    const quint64 jobId = recoveredWindow.exportEditedPdfTo(exported, &error);
    QVERIFY2(jobId != 0, qPrintable(error));
    JobInfo info;
    QVERIFY(test::waitForJob(recoveredWindow.jobManager(), jobId, &info));
    QCOMPARE(info.state, JobState::Succeeded);
    const QString output = info.outputs.value(0);
    const QString text = extracted(output, 0);
    QVERIFY2(text.contains(QStringLiteral("Workflow replacement heading")),
             qPrintable(text));
    QVERIFY2(!text.contains(QStringLiteral("Page one heading")), qPrintable(text));
    QVERIFY(text.contains(QStringLiteral("Second line of synthetic text")));
    QVERIFY(extracted(output, 1).contains(QStringLiteral("Page two heading")));
    recoveredWindow.close();
}

void TestNativeTextWorkflow::rejectsUnsupportedUnicode()
{
    clearDrafts(m_application->database());
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    MainWindow window(*m_application);
    window.resize(1100, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.openPaths({source});
    PdfTab *tab = currentPdf(window);
    QVERIFY(tab);
    tab->setEditorActive(true);
    QVERIFY(enableNativeText(window, tab));

    NativeTextRun heading;
    for (const NativeTextRun &run : tab->editorOverlay()->nativeRuns()) {
        if (run.text == QStringLiteral("Page one heading"))
            heading = run;
    }
    QVERIFY(heading.editable);
    TextReplacement replacement;
    replacement.page = 0;
    replacement.instruction = heading.instruction;
    replacement.oldText = heading.text;
    replacement.newText = QStringLiteral("Text cu ș și ț");
    replacement.rect = heading.rect;
    tab->editor()->setTextReplacement(replacement);

    const QString target = m_home->filePath(QStringLiteral("unicode-fail.pdf"));
    QString error;
    const quint64 jobId = window.exportEditedPdfTo(target, &error);
    QVERIFY2(jobId != 0, qPrintable(error));
    JobInfo info;
    QVERIFY(test::waitForJob(window.jobManager(), jobId, &info));
    QCOMPARE(info.state, JobState::Failed);
    QVERIFY2(info.message.contains(QStringLiteral("cannot represent")),
             qPrintable(info.message));
    QVERIFY(!QFileInfo::exists(target));
    // The original source remains unchanged.
    QVERIFY(extracted(source, 0).contains(QStringLiteral("Page one heading")));
    window.close();
}

void TestNativeTextWorkflow::editsMultiRunLineThroughUi()
{
    clearDrafts(m_application->database());
    MainWindow window(*m_application);
    window.resize(1100, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.openPaths({fixturePath(QStringLiteral("multirun.pdf"))});
    PdfTab *tab = currentPdf(window);
    QVERIFY(tab);
    tab->setEditorActive(true);
    QVERIFY(enableNativeText(window, tab));
    NativeTextRun run;
    for (const NativeTextRun &candidate : tab->editorOverlay()->nativeRuns()) {
        if (candidate.text == QStringLiteral("Multi run heading"))
            run = candidate;
    }
    QVERIFY(run.editable);
    QCOMPARE(run.instructions.size(), 2);
    const QPointF center = tab->view()->pageToViewport(0, run.rect.center());
    QTest::mouseDClick(tab->editorOverlay(), Qt::LeftButton, Qt::NoModifier,
                       center.toPoint());
    auto *editor = tab->editorOverlay()->findChild<QLineEdit *>(
        QStringLiteral("InlineTextEditor"));
    QVERIFY(editor);
    editor->setText(QStringLiteral("UI multi run replacement"));
    QTest::keyClick(editor, Qt::Key_Return);
    QTRY_COMPARE(tab->editor()->replacements().size(), 1);
    QCOMPARE(tab->editor()->replacements().first().instructions.size(), 2);

    const QString target = m_home->filePath(QStringLiteral("multirun-ui.pdf"));
    QString error;
    const quint64 jobId = window.exportEditedPdfTo(target, &error);
    QVERIFY2(jobId != 0, qPrintable(error));
    JobInfo info;
    QVERIFY(test::waitForJob(window.jobManager(), jobId, &info));
    QCOMPARE(info.state, JobState::Succeeded);
    const QString text = extracted(info.outputs.value(0), 0);
    QVERIFY(text.contains(QStringLiteral("UI multi run replacement")));
    QVERIFY(!text.contains(QStringLiteral("Multi run heading")));
    QVERIFY(text.contains(QStringLiteral("Mixed font sizes")));
    window.close();
}

void TestNativeTextWorkflow::unsupportedFontStaysReadOnly()
{
    clearDrafts(m_application->database());
    MainWindow window(*m_application);
    window.resize(1000, 780);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.openPaths({fixturePath(QStringLiteral("simple-unsupported.pdf"))});
    PdfTab *tab = currentPdf(window);
    QVERIFY(tab);
    tab->setEditorActive(true);
    QVERIFY(enableNativeText(window, tab));
    bool found = false;
    NativeTextRun run;
    for (const NativeTextRun &candidate : tab->editorOverlay()->nativeRuns()) {
        if (candidate.text == QStringLiteral("Unsupported font heading")) {
            run = candidate;
            found = true;
        }
    }
    QVERIFY(found);
    QVERIFY(!run.editable);
    QVERIFY(!run.reason.isEmpty());
    const QPointF center = tab->view()->pageToViewport(0, run.rect.center());
    QTest::mouseDClick(tab->editorOverlay(), Qt::LeftButton, Qt::NoModifier,
                       center.toPoint());
    QVERIFY(!tab->editorOverlay()->findChild<QLineEdit *>(
        QStringLiteral("InlineTextEditor")));
    QCOMPARE(tab->editor()->replacements().size(), 0);
    window.close();
}

QTEST_MAIN(TestNativeTextWorkflow)

#include "tst_nativeworkflow.moc"
