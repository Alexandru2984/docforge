#include <QtTest>

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QListWidget>
#include <QTableWidget>
#include <QSettings>
#include <QTabWidget>
#include <QTemporaryDir>

#include "app/Application.h"
#include "app/Icons.h"
#include "core/Database.h"
#include "editor/EditorDocument.h"
#include "editor/EditorOverlay.h"
#include "editor/NativeText.h"
#include "pdf/PdfTab.h"
#include "processing/HelperRuntime.h"
#include "ui/LibraryWidget.h"
#include "ui/PageOrganizerDialog.h"
#include "ui/MainWindow.h"

using namespace df;

namespace {

QString fixturePath(const QString &name)
{
    return QStringLiteral(DOCFORGE_FIXTURE_DIR) + QLatin1Char('/') + name;
}

QPointF pageCenter(const PdfTab *tab, int page, const QRectF &rect)
{
    const QPointF point(rect.center());
    return tab->view()->pageToViewport(page, point);
}

}  // namespace

class TestEditorUi : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();

    void createsAndMovesObject();
    void undoRedoFromOverlay();
    void editsNativeTextInPlace();
    void mainWindowEditorMode();
    void editorDraftAutosaves();
    void libraryWidgetShowsItems();
    void organizerDraftLoads();
    void providesThemeIcons();

private:
    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<Application> m_application;
};

void TestEditorUi::initTestCase()
{
    m_home = std::make_unique<QTemporaryDir>();
    QVERIFY(m_home->isValid());
    qputenv("DOCFORGE_DESKTOP_HOME", m_home->path().toUtf8());
    const QString venv = QStringLiteral(DOCFORGE_SOURCE_DIR) +
                         QStringLiteral("/.venv/bin/python");
    if (QFileInfo::exists(venv))
        qputenv("DOCFORGE_HELPER_PYTHON", venv.toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("DocForge"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("docforge.local"));
    QCoreApplication::setApplicationName(QStringLiteral("DocForge Desktop Test"));
    QSettings().clear();
    QString error;
    m_application = std::make_unique<Application>(*qApp);
    QVERIFY2(m_application->initialize(&error), qPrintable(error));
}

void TestEditorUi::cleanupTestCase()
{
    m_application.reset();
    m_home.reset();
}

void TestEditorUi::createsAndMovesObject()
{
    PdfTab tab;
    tab.resize(1000, 900);
    QString error;
    QVERIFY2(tab.openFile(fixturePath(QStringLiteral("simple.pdf")), &error),
             qPrintable(error));
    tab.show();
    QVERIFY(QTest::qWaitForWindowExposed(&tab));
    tab.setEditorActive(true);
    QTRY_VERIFY(tab.editorActive());
    QTRY_VERIFY(tab.editorOverlay()->isVisible());

    EditorOverlay *overlay = tab.editorOverlay();
    overlay->setTool(EditorOverlay::Tool::Rectangle);
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, QPoint(400, 260));
    QTest::mouseMove(overlay, QPoint(520, 330), 20);
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, QPoint(520, 330));
    QTRY_COMPARE(tab.editor()->objects().size(), 1);
    const QRectF original = tab.editor()->objects().first().rect;
    QVERIFY(original.width() > 20);
    QVERIFY(original.height() > 20);
    QCOMPARE(overlay->tool(), EditorOverlay::Tool::Select);

    const QPointF center = pageCenter(&tab, 0, original);
    overlay->setTool(EditorOverlay::Tool::Select);
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, center.toPoint());
    QTest::mouseMove(overlay, (center + QPointF(40, 30)).toPoint(), 20);
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier,
                        (center + QPointF(40, 30)).toPoint());
    const QRectF moved = tab.editor()->objects().first().rect;
    QVERIFY(moved.topLeft() != original.topLeft());
    QVERIFY(tab.editor()->isModified());
    QVERIFY(tab.isEditorModified());
}

void TestEditorUi::undoRedoFromOverlay()
{
    PdfTab tab;
    tab.resize(900, 800);
    QString error;
    QVERIFY2(tab.openFile(fixturePath(QStringLiteral("simple.pdf")), &error),
             qPrintable(error));
    tab.show();
    QVERIFY(QTest::qWaitForWindowExposed(&tab));
    tab.setEditorActive(true);
    tab.editor()->addText(0, QRectF(40, 40, 200, 40), QStringLiteral("Undo me"));
    QCOMPARE(tab.editor()->objects().size(), 1);
    QVERIFY(tab.editor()->canUndo());
    QVERIFY(tab.editor()->undo());
    QCOMPARE(tab.editor()->objects().size(), 0);
    QVERIFY(tab.editor()->redo());
    QCOMPARE(tab.editor()->objects().size(), 1);
}

void TestEditorUi::editsNativeTextInPlace()
{
    if (!HelperRuntime::instance().available()) {
        if (qEnvironmentVariableIsSet("DOCFORGE_REQUIRE_HELPERS"))
            QFAIL("The helper runtime is required");
        QSKIP("The helper runtime is not available");
    }
    PdfTab tab;
    tab.resize(1000, 900);
    QString error;
    QVERIFY2(tab.openFile(fixturePath(QStringLiteral("simple.pdf")), &error),
             qPrintable(error));
    tab.show();
    QVERIFY(QTest::qWaitForWindowExposed(&tab));
    tab.setEditorActive(true);
    QVERIFY2(tab.loadNativeText(&error), qPrintable(error));
    EditorOverlay *overlay = tab.editorOverlay();
    overlay->setNativeTextMode(true);
    NativeTextRun heading;
    for (const NativeTextRun &run : overlay->nativeRuns()) {
        if (run.text == QStringLiteral("Page one heading"))
            heading = run;
    }
    QVERIFY(heading.editable);
    const QPointF center = pageCenter(&tab, 0, heading.rect);
    QTest::mouseDClick(overlay, Qt::LeftButton, Qt::NoModifier,
                       center.toPoint());
    auto *editor = overlay->findChild<QLineEdit *>(
        QStringLiteral("InlineTextEditor"));
    QVERIFY(editor);
    QCOMPARE(editor->text(), QStringLiteral("Page one heading"));
    editor->setText(QStringLiteral("Inline replacement"));
    QTest::keyClick(editor, Qt::Key_Return);
    QTRY_COMPARE(tab.editor()->replacements().size(), 1);
    QCOMPARE(tab.editor()->replacements().first().newText,
             QStringLiteral("Inline replacement"));
    QCOMPARE(tab.editor()->replacements().first().instruction,
             heading.instruction);
}

void TestEditorUi::mainWindowEditorMode()
{
    MainWindow window(*m_application);
    window.resize(1200, 850);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.openPaths({fixturePath(QStringLiteral("simple.pdf"))});
    auto *tabs = window.findChild<QTabWidget *>(QStringLiteral("MainTabs"));
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), 3);
    auto *tab = qobject_cast<PdfTab *>(tabs->currentWidget());
    QVERIFY(tab);

    auto *editMode = window.findChild<QAction *>(QStringLiteral("EditModeAction"));
    QVERIFY(editMode);
    QVERIFY(editMode->isEnabled());
    editMode->setChecked(true);
    QTRY_VERIFY(tab->editorActive());
    auto *inspector = window.findChild<QDockWidget *>(QStringLiteral("InspectorDock"));
    auto *layers = window.findChild<QDockWidget *>(QStringLiteral("LayersDock"));
    QVERIFY(inspector);
    QVERIFY(layers);
    QTRY_VERIFY(inspector->isVisible());

    auto *imageAction = window.findChild<QAction *>(QStringLiteral("InsertImageAction"));
    QVERIFY(imageAction);
    QVERIFY(imageAction->isEnabled());
    auto *selectTool = window.findChild<QAction *>(QStringLiteral("SelectToolAction"));
    QVERIFY(selectTool);
    QVERIFY(selectTool->isChecked());

    tab->editor()->addShape(0, EditorObjectType::Rectangle,
                            QRectF(30, 30, 100, 60));
    QVERIFY(!layers->isHidden());
    editMode->setChecked(false);
    QTRY_VERIFY(!tab->editorActive());
    QTRY_VERIFY(!inspector->isVisible());
}

void TestEditorUi::editorDraftAutosaves()
{
    Database *database = m_application->database();
    QVERIFY(database);
    const int before = database->drafts().size();
    MainWindow window(*m_application);
    window.resize(1100, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.openPaths({fixturePath(QStringLiteral("simple.pdf"))});
    auto *tabs = window.findChild<QTabWidget *>(QStringLiteral("MainTabs"));
    QVERIFY(tabs);
    auto *tab = qobject_cast<PdfTab *>(tabs->currentWidget());
    QVERIFY(tab);
    tab->setEditorActive(true);
    tab->editor()->addText(0, QRectF(40, 40, 220, 50),
                           QStringLiteral("Draft autosave"));
    QTRY_VERIFY_WITH_TIMEOUT(database->drafts().size() > before, 4000);
    const DraftRecord record = database->draftForSource(
        QStringLiteral("editor"), tab->filePath());
    QVERIFY(record.id > 0);
    QVERIFY(QFileInfo::exists(record.draftPath));
    window.close();
}

void TestEditorUi::libraryWidgetShowsItems()
{
    Database *database = m_application->database();
    QVERIFY(database);
    const QString path = m_home->filePath(QStringLiteral("library.pdf"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("pdf");
    file.close();
    QVERIFY(database->addLibraryItem(path, QString(),
                                     QStringLiteral("Library test"), 2) > 0);
    LibraryWidget widget;
    widget.setDatabase(database);
    auto *table = widget.findChild<QTableWidget *>();
    QVERIFY(table);
    QTRY_VERIFY(table->rowCount() >= 1);
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("Library test"));
    for (const LibraryItem &item : database->libraryItems()) {
        if (item.title == QStringLiteral("Library test"))
            database->removeLibraryItem(item.id);
    }
}

void TestEditorUi::organizerDraftLoads()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QJsonArray pages;
    pages.append(QJsonObject{{QStringLiteral("source"), fixturePath(QStringLiteral("simple.pdf"))},
                             {QStringLiteral("page"), 1}});
    pages.append(QJsonObject{{QStringLiteral("blank"), true},
                             {QStringLiteral("size"), QJsonArray{200, 300}}});
    QJsonObject plan;
    plan.insert(QStringLiteral("pages"), pages);
    const QString path = directory.filePath(QStringLiteral("organizer.json"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(plan).toJson(QJsonDocument::Compact));
    file.close();

    PageOrganizerDialog dialog(nullptr, m_application->database(), {},
                               directory.path());
    QString error;
    QVERIFY2(dialog.loadPlanFile(path, &error), qPrintable(error));
    auto *list = dialog.findChild<QListWidget *>();
    QVERIFY(list);
    QCOMPARE(list->count(), 2);
}

void TestEditorUi::providesThemeIcons()
{
    for (const QString &name :
         {QStringLiteral("open"), QStringLiteral("save"), QStringLiteral("edit-text"),
          QStringLiteral("rect"), QStringLiteral("layers"), QStringLiteral("lock"),
          QStringLiteral("eye"), QStringLiteral("undo"), QStringLiteral("redo")}) {
        const QPixmap pixmap = themePixmap(name, 24);
        QVERIFY2(!pixmap.isNull(), qPrintable(name));
        QVERIFY(!themeIcon(name).isNull());
    }
}

QTEST_MAIN(TestEditorUi)

#include "tst_editorui.moc"
