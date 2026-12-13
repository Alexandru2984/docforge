#include <QtTest>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDoubleSpinBox>
#include <QFile>
#include <QImage>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPdfDocument>
#include <QSpinBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>

#include "TestJobs.h"
#include "app/Application.h"
#include "core/Database.h"
#include "editor/EditorDocument.h"
#include "editor/EditorInspector.h"
#include "editor/EditorOverlay.h"
#include "editor/EditorText.h"
#include "pdf/PdfTab.h"
#include "processing/HelperRuntime.h"
#include "ui/MainWindow.h"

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

bool qpdfCheck(const QString &path)
{
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (qpdf.isEmpty())
        return false;
    QProcess process;
    process.start(qpdf, {QStringLiteral("--check"), path});
    return process.waitForFinished(30000) && process.exitCode() == 0;
}

PdfTab *openEditor(MainWindow &window, const QString &path)
{
    window.openPaths({path});
    auto *tabs = window.findChild<QTabWidget *>(QStringLiteral("MainTabs"));
    if (!tabs)
        return nullptr;
    auto *tab = qobject_cast<PdfTab *>(tabs->currentWidget());
    if (!tab)
        return nullptr;
    auto *editMode = window.findChild<QAction *>(QStringLiteral("EditModeAction"));
    if (editMode)
        editMode->setChecked(true);
    for (int attempt = 0; attempt < 250 && !tab->editorActive(); ++attempt)
        QTest::qWait(20);
    if (!tab->editorActive())
        return nullptr;
    return tab;
}

PdfTab *currentPdf(MainWindow &window)
{
    auto *tabs = window.findChild<QTabWidget *>(QStringLiteral("MainTabs"));
    return tabs ? qobject_cast<PdfTab *>(tabs->currentWidget()) : nullptr;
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

QAction *action(MainWindow &window, const char *name)
{
    return window.findChild<QAction *>(QString::fromLatin1(name));
}

}  // namespace

class TestEditorWorkflow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void completeEditorWorkflow();
    void editorDraftRecoversObjects();
    void collisionAndParagraphLayout();

private:
    std::unique_ptr<QTemporaryDir> m_home;
    std::unique_ptr<Application> m_application;
};

void TestEditorWorkflow::initTestCase()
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
            QFAIL("The document helper runtime is required for editor workflows");
        QSKIP("The document helper runtime is not available");
    }
    QCoreApplication::setOrganizationName(QStringLiteral("DocForge"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("docforge.local"));
    QCoreApplication::setApplicationName(QStringLiteral("DocForge Desktop Test"));
    QSettings().clear();
    QString error;
    m_application = std::make_unique<Application>(*qApp);
    QVERIFY2(m_application->initialize(&error), qPrintable(error));
}

void TestEditorWorkflow::cleanupTestCase()
{
    m_application.reset();
    m_home.reset();
}

void TestEditorWorkflow::completeEditorWorkflow()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    const QByteArray sourceHash = hashFile(source);
    MainWindow window(*m_application);
    window.resize(1280, 900);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    PdfTab *tab = openEditor(window, source);
    QVERIFY(tab);
    EditorDocument *document = tab->editor();
    EditorOverlay *overlay = tab->editorOverlay();

    // Add a rectangle through the actual overlay drag.
    QPointF rectPage(120, 180);
    QPointF viewPoint = tab->view()->pageToViewport(0, rectPage);
    overlay->setTool(EditorOverlay::Tool::Rectangle);
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier,
                      (viewPoint - QPointF(24, 18)).toPoint());
    QTest::mouseMove(overlay, (viewPoint + QPointF(36, 24)).toPoint(), 20);
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier,
                        (viewPoint + QPointF(36, 24)).toPoint());
    QTRY_COMPARE(document->objects().size(), 1);
    const QString rectangleId = document->objects().first().id;
    QCOMPARE(document->objects().first().type, EditorObjectType::Rectangle);

    // Add a text object with the text tool.
    overlay->setTool(EditorOverlay::Tool::Text);
    QPointF textView = tab->view()->pageToViewport(0, QPointF(120, 330));
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier,
                      textView.toPoint());
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier,
                        textView.toPoint());
    QTRY_COMPARE(document->objects().size(), 2);
    QString textId;
    for (const EditorObject &object : document->objects()) {
        if (object.type == EditorObjectType::Text)
            textId = object.id;
    }
    QVERIFY(!textId.isEmpty());

    // Insert an image through the main-window action seam.
    QImage image(180, 90, QImage::Format_RGB32);
    image.fill(QColor(240, 30, 30));
    const QString imagePath = m_home->filePath(QStringLiteral("overlay.png"));
    QVERIFY(image.save(imagePath));
    QString error;
    const QString imageId = window.insertImageObjectFrom(imagePath, &error);
    QVERIFY2(!imageId.isEmpty(), qPrintable(error));
    QCOMPARE(document->objects().size(), 3);

    // Format the text through the properties inspector.
    document->select(textId);
    QTRY_VERIFY(window.findChild<EditorInspector *>());
    auto *textEdit = window.findChild<QPlainTextEdit *>(QStringLiteral("InspectorText"));
    auto *sizeEdit =
        window.findChild<QDoubleSpinBox *>(QStringLiteral("InspectorSize"));
    auto *boldButton =
        window.findChild<QToolButton *>(QStringLiteral("InspectorBold"));
    auto *autoHeight =
        window.findChild<QCheckBox *>(QStringLiteral("InspectorAutoHeight"));
    auto *overflow =
        window.findChild<QLabel *>(QStringLiteral("InspectorOverflow"));
    auto *fitText =
        window.findChild<QPushButton *>(QStringLiteral("InspectorFitText"));
    auto *heightEdit =
        window.findChild<QSpinBox *>(QStringLiteral("InspectorHeight"));
    auto *widthEdit =
        window.findChild<QSpinBox *>(QStringLiteral("InspectorWidth"));
    QVERIFY(textEdit);
    QVERIFY(sizeEdit);
    QVERIFY(boldButton);
    QVERIFY(autoHeight);
    QVERIFY(overflow);
    QVERIFY(fitText);
    QVERIFY(heightEdit);
    QVERIFY(widthEdit);

    textEdit->setPlainText(QStringLiteral("Formatting through the inspector"));
    QTRY_COMPARE(document->object(textId)->text,
                 QStringLiteral("Formatting through the inspector"));
    sizeEdit->setValue(20);
    QMetaObject::invokeMethod(sizeEdit, "editingFinished");
    QTRY_COMPARE(document->object(textId)->pointSize, 20.0);
    boldButton->click();
    QVERIFY(document->object(textId)->bold);

    // Fixed-height overflow is visible and the explicit Fit text action shrinks
    // the font until it fits.
    widthEdit->setValue(120);
    QMetaObject::invokeMethod(widthEdit, "editingFinished");
    heightEdit->setValue(48);
    QMetaObject::invokeMethod(heightEdit, "editingFinished");
    textEdit->setPlainText(QStringLiteral(
        "This is a deliberately long paragraph that overflows a small box and "
        "must trigger the fixed-height warning."));
    QTRY_VERIFY_WITH_TIMEOUT(overflow->isVisible(), 5000);
    const qreal beforeFit = document->object(textId)->pointSize;
    fitText->click();
    QTRY_VERIFY(document->object(textId)->pointSize < beforeFit);

    // Auto-height grows the box for a longer text.
    autoHeight->setChecked(true);
    document->mutateSelected([](EditorObject &object) {
        object.rect.setHeight(30);
        object.text = QStringLiteral(
            "A longer paragraph that would not fit into thirty points and must "
            "therefore grow the object height automatically.");
    });
    QTest::qWait(600);
    QVERIFY(document->object(textId)->rect.height() > 30);

    // Move the rectangle with a drag.
    document->select(rectangleId);
    const QRectF originalRect = document->object(rectangleId)->rect;
    const QPointF moveStart =
        tab->view()->pageToViewport(0, originalRect.center());
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier,
                      moveStart.toPoint());
    QTest::mouseMove(overlay, (moveStart + QPointF(40, 30)).toPoint(), 20);
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier,
                        (moveStart + QPointF(40, 30)).toPoint());
    QTRY_VERIFY(document->object(rectangleId)->rect.topLeft() !=
                originalRect.topLeft());

    // Resize with the bottom-right handle.
    const QRectF movedRect = document->object(rectangleId)->rect;
    const QPointF resizeHandle =
        tab->view()->pageToViewport(0, movedRect.bottomRight());
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier,
                      resizeHandle.toPoint());
    QTest::mouseMove(overlay, (resizeHandle + QPointF(30, 20)).toPoint(), 20);
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier,
                        (resizeHandle + QPointF(30, 20)).toPoint());
    QTRY_VERIFY(document->object(rectangleId)->rect.width() > movedRect.width());

    // Rotate with the rotation handle.
    const QRectF resizedRect = document->object(rectangleId)->rect;
    const QPointF rotateHandle = tab->view()->pageToViewport(
        0, QPointF(resizedRect.center().x(), resizedRect.top() - 26));
    QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier,
                      rotateHandle.toPoint());
    QTest::mouseMove(overlay, (rotateHandle + QPointF(80, 20)).toPoint(), 20);
    QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier,
                        (rotateHandle + QPointF(80, 20)).toPoint());
    QTRY_VERIFY(document->object(rectangleId)->rotation > 5.0);

    // Multi-selection, grouping and alignment through the actual actions.
    document->clearSelection();
    document->select(rectangleId);
    document->select(textId, true);
    auto *groupAction = action(window, "GroupAction");
    auto *ungroupAction = action(window, "UngroupAction");
    auto *alignLeft = action(window, "AlignLeftAction");
    auto *distribute = action(window, "DistributeHAction");
    auto *frontAction = action(window, "FrontAction");
    auto *lockAction = action(window, "LockObjectAction");
    auto *visibleAction = action(window, "VisibleObjectAction");
    auto *undoAction = action(window, "UndoAction");
    auto *redoAction = action(window, "RedoAction");
    QVERIFY(groupAction && ungroupAction && alignLeft && distribute &&
            frontAction && lockAction && visibleAction && undoAction &&
            redoAction);
    groupAction->trigger();
    QCOMPARE(document->object(rectangleId)->group,
             document->object(textId)->group);
    QVERIFY(document->object(rectangleId)->group > 0);
    ungroupAction->trigger();
    QCOMPARE(document->object(rectangleId)->group, 0);

    document->selectAllOnPage();
    alignLeft->trigger();
    const qreal left = document->object(rectangleId)->bounds().left();
    QCOMPARE(document->object(textId)->bounds().left(), left);
    QCOMPARE(document->object(imageId)->bounds().left(), left);
    distribute->trigger();

    document->select(rectangleId);
    frontAction->trigger();
    QCOMPARE(document->objects().last().id, rectangleId);

    lockAction->setChecked(true);
    QVERIFY(document->object(rectangleId)->locked);
    QCOMPARE(document->hitObject(0,
                                 document->object(rectangleId)->rect.center()),
             -1);
    lockAction->setChecked(false);
    QVERIFY(!document->object(rectangleId)->locked);

    visibleAction->setChecked(false);
    QVERIFY(!document->object(rectangleId)->visible);
    undoAction->trigger();
    QVERIFY(document->object(rectangleId)->visible);
    redoAction->trigger();
    QVERIFY(!document->object(rectangleId)->visible);
    undoAction->trigger();
    QVERIFY(document->object(rectangleId)->visible);

    // Export through the application workflow, then reopen the result.
    const QString exported = m_home->filePath(QStringLiteral("edited-workflow.pdf"));
    const quint64 jobId = window.exportEditedPdfTo(exported, &error);
    QVERIFY2(jobId != 0, qPrintable(error));
    JobInfo info;
    QVERIFY(test::waitForJob(window.jobManager(), jobId, &info));
    QCOMPARE(info.state, JobState::Succeeded);
    QVERIFY(qpdfCheck(info.outputs.value(0)));
    const QString output = info.outputs.value(0);

    const QRectF imageRect = document->object(imageId)->rect;
    QPdfDocument rendered;
    rendered.load(output);
    QTRY_COMPARE(rendered.status(), QPdfDocument::Status::Ready);
    QCOMPARE(rendered.pageCount(), 3);
    const QImage pageImage = rendered.render(
        0, QSize(595, 842));
    QVERIFY(!pageImage.isNull());
    const QColor imagePixel = pageImage.pixelColor(
        qRound(imageRect.center().x()), qRound(imageRect.center().y()));
    QVERIFY2(imagePixel.red() > 150 && imagePixel.green() < 100,
             qPrintable(imagePixel.name()));
    QVERIFY(rendered.getAllText(0).text().contains(
        QStringLiteral("Page one heading")));

    const int tabsBefore = window.findChild<QTabWidget *>(
                                   QStringLiteral("MainTabs"))
                               ->count();
    window.openPaths({output});
    QTRY_COMPARE(window.findChild<QTabWidget *>(QStringLiteral("MainTabs"))->count(),
                 tabsBefore + 1);
    auto *reopened = qobject_cast<PdfTab *>(
        window.findChild<QTabWidget *>(QStringLiteral("MainTabs"))->currentWidget());
    QVERIFY(reopened);
    QCOMPARE(reopened->pageCount(), 3);
    QCOMPARE(hashFile(source), sourceHash);
    window.close();
}

void TestEditorWorkflow::editorDraftRecoversObjects()
{
    clearDrafts(m_application->database());
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    MainWindow window(*m_application);
    window.resize(1100, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    PdfTab *tab = openEditor(window, source);
    QVERIFY(tab);
    EditorDocument *document = tab->editor();
    const QString textId = document->addText(
        0, QRectF(50, 60, 260, 70),
        QStringLiteral("Draft object with formatting"));
    document->mutateSelected([](EditorObject &object) {
        object.bold = true;
        object.pointSize = 18;
        object.fill = QColor(250, 240, 200);
    });
    document->addShape(0, EditorObjectType::Ellipse,
                       QRectF(330, 60, 90, 50));
    document->selectAllOnPage();
    document->groupSelected();
    document->setLocked(false);
    QTRY_VERIFY_WITH_TIMEOUT(
        m_application->database()->draftForSource(QStringLiteral("editor"),
                                                  source)
                .id > 0,
        5000);
    const DraftRecord draft = m_application->database()->draftForSource(
        QStringLiteral("editor"), source);
    QVERIFY(draft.id > 0);
    const int group = document->object(textId)->group;
    QVERIFY(group > 0);
    window.close();

    MainWindow recoveredWindow(*m_application);
    recoveredWindow.resize(1100, 800);
    recoveredWindow.show();
    QVERIFY(QTest::qWaitForWindowExposed(&recoveredWindow));
    recoveredWindow.recoverDraft(draft.id);
    PdfTab *recovered = currentPdf(recoveredWindow);
    QVERIFY(recovered);
    QTRY_VERIFY(recovered->editorActive());
    QCOMPARE(recovered->editor()->objects().size(), 2);
    QString recoveredTextId;
    for (const EditorObject &object : recovered->editor()->objects()) {
        if (object.type == EditorObjectType::Text)
            recoveredTextId = object.id;
    }
    QVERIFY(!recoveredTextId.isEmpty());
    const EditorObject *restored = recovered->editor()->object(recoveredTextId);
    QVERIFY(restored);
    QCOMPARE(restored->text, QStringLiteral("Draft object with formatting"));
    QVERIFY(restored->bold);
    QCOMPARE(restored->pointSize, 18.0);
    QCOMPARE(restored->fill.alpha(), 255);
    QCOMPARE(restored->group, group);
    recoveredWindow.close();
}

void TestEditorWorkflow::collisionAndParagraphLayout()
{
    clearDrafts(m_application->database());
    MainWindow window(*m_application);
    window.resize(1100, 800);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    PdfTab *tab = openEditor(window, fixturePath(QStringLiteral("simple.pdf")));
    QVERIFY(tab);
    EditorDocument *document = tab->editor();
    const QString id = document->addText(
        0, QRectF(60, 82, 190, 50),
        QStringLiteral("Collision text\nSecond paragraph"));
    document->select(id);
    auto *collision =
        window.findChild<QLabel *>(QStringLiteral("InspectorCollision"));
    QVERIFY(collision);
    QTRY_VERIFY(collision->isVisible());
    QVERIFY(collision->text().contains(QStringLiteral("text")));

    auto *paragraphSpacing = window.findChild<QDoubleSpinBox *>(
        QStringLiteral("InspectorParagraphSpacing"));
    auto *indent =
        window.findChild<QDoubleSpinBox *>(QStringLiteral("InspectorIndent"));
    QVERIFY(paragraphSpacing && indent);
    paragraphSpacing->setValue(12);
    QMetaObject::invokeMethod(paragraphSpacing, "editingFinished");
    indent->setValue(14);
    QMetaObject::invokeMethod(indent, "editingFinished");
    const EditorObject *object = document->object(id);
    QCOMPARE(object->paragraphSpacing, 12.0);
    QCOMPARE(object->indent, 14.0);
    const QList<EditorTextLine> lines = layoutEditorText(*object);
    QCOMPARE(lines.size(), 2);
    QVERIFY(lines.first().x >= 14.0);
    const qreal baselineGap = lines.at(1).baseline - lines.at(0).baseline;
    QVERIFY(baselineGap > object->pointSize * object->lineSpacing);

    // Move beyond the page edge and add an overlapping object; both warnings
    // remain advisory and never modify the page.
    document->mutateSelected([](EditorObject &object) {
        object.rect.moveLeft(700);
    });
    QTRY_VERIFY(collision->isVisible());
    QVERIFY(collision->text().contains(QStringLiteral("page edge")));
    document->addShape(0, EditorObjectType::Rectangle,
                       QRectF(620, 100, 120, 80));
    document->select(id);
    QTRY_VERIFY(collision->isVisible());
    QVERIFY(collision->text().contains(QStringLiteral("overlay")));
    window.close();
}

QTEST_MAIN(TestEditorWorkflow)

#include "tst_editorworkflow.moc"
