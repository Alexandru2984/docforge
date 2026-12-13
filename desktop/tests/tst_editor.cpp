#include <QtTest>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "editor/EditorDocument.h"
#include "editor/EditorExport.h"
#include "editor/EditorObject.h"

using namespace df;

class TestEditor : public QObject
{
    Q_OBJECT

private slots:
    void objectJsonRoundTrip();
    void rotatesHitTest();
    void editsObjects();
    void groupsAndOrders();
    void alignsAndDistributes();
    void undoRedo();
    void savesAndLoadsDraft();
    void buildsExportPlan();
    void loadsLegacyDraftWithoutNewFields();
};

void TestEditor::objectJsonRoundTrip()
{
    EditorObject object;
    object.id = QStringLiteral("obj-1");
    object.page = 2;
    object.type = EditorObjectType::Text;
    object.rect = QRectF(10, 20, 200, 60);
    object.rotation = 15;
    object.text = QStringLiteral("Șir cu diacritice: ăâîșț");
    object.fontFamily = QStringLiteral("DejaVu Sans");
    object.pointSize = 18;
    object.bold = true;
    object.fill = QColor(250, 240, 200, 128);
    object.points = QPolygonF{QPointF(1, 1), QPointF(2, 2)};

    const EditorObject restored = EditorObject::fromJson(object.toJson());
    QCOMPARE(restored.id, object.id);
    QCOMPARE(restored.page, 2);
    QCOMPARE(restored.type, EditorObjectType::Text);
    QCOMPARE(restored.rect, object.rect);
    QCOMPARE(restored.text, object.text);
    QCOMPARE(restored.pointSize, 18.0);
    QVERIFY(restored.bold);
    QCOMPARE(restored.fill.alpha(), 128);
    QCOMPARE(restored.points.size(), 2);
}

void TestEditor::rotatesHitTest()
{
    EditorObject object;
    object.rect = QRectF(0, 0, 100, 20);
    object.rotation = 90;
    const QRectF bounds = object.bounds();
    QCOMPARE(bounds.width(), 20.0);
    QCOMPARE(bounds.height(), 100.0);
    QVERIFY(object.hitTest(QPointF(50, 50)));
    QVERIFY(!object.hitTest(QPointF(5, 50)));
}

void TestEditor::editsObjects()
{
    EditorDocument document;
    document.setSource(QStringLiteral("/tmp/source.pdf"),
                       {QSizeF(595, 842), QSizeF(595, 842)});
    const QString id = document.addText(0, QRectF(50, 60, 200, 50),
                                        QStringLiteral("Text"));
    QVERIFY(!id.isEmpty());
    QCOMPARE(document.objects().size(), 1);
    QVERIFY(document.hasSelection());
    document.selectAllOnPage();
    document.duplicateSelected();
    QCOMPARE(document.objects().size(), 2);
    QVERIFY(document.objects().at(1).rect.topLeft() !=
            document.objects().at(0).rect.topLeft());
    QVERIFY(document.copySelected());
    document.clearSelection();
    QVERIFY(document.paste());
    QCOMPARE(document.objects().size(), 3);
    QVERIFY(document.removeSelected());
    QCOMPARE(document.objects().size(), 2);
    document.setModified(false);
    QVERIFY(!document.isModified());
}

void TestEditor::groupsAndOrders()
{
    EditorDocument document;
    document.setSource(QStringLiteral("/tmp/source.pdf"), {QSizeF(595, 842)});
    const QString first = document.addText(0, QRectF(10, 10, 80, 30));
    const QString second = document.addText(0, QRectF(120, 10, 80, 30));
    document.select(first);
    document.select(second, true);
    QVERIFY(document.groupSelected());
    QCOMPARE(document.object(first)->group, document.object(second)->group);
    QVERIFY(document.object(first)->group > 0);
    document.selectGroupOf(first);
    QCOMPARE(document.selection().size(), 2);
    QVERIFY(document.ungroupSelected());
    QCOMPARE(document.object(first)->group, 0);

    document.select(first);
    QVERIFY(document.raiseSelected());
    QCOMPARE(document.objects().last().id, first);
    QVERIFY(document.sendSelectedToBack());
    QCOMPARE(document.objects().first().id, first);
    QVERIFY(document.setLocked(true));
    QCOMPARE(document.hitObject(0, QPointF(20, 20)), -1);
    QVERIFY(document.setLocked(false));
    QVERIFY(document.setVisible(false));
    QCOMPARE(document.hitObject(0, QPointF(20, 20)), -1);
}

void TestEditor::alignsAndDistributes()
{
    EditorDocument document;
    document.setSource(QStringLiteral("/tmp/source.pdf"), {QSizeF(595, 842)});
    const QString a = document.addText(0, QRectF(10, 10, 50, 40));
    const QString b = document.addText(0, QRectF(30, 90, 60, 40));
    const QString c = document.addText(0, QRectF(80, 180, 70, 40));
    document.clearSelection();
    for (const QString &id : {a, b, c})
        document.select(id, true);
    QVERIFY(document.alignSelected(EditorAlign::Left));
    QCOMPARE(document.object(a)->bounds().left(), document.object(b)->bounds().left());
    QCOMPARE(document.object(b)->bounds().left(), document.object(c)->bounds().left());
    QVERIFY(document.distributeSelected(false));
    QVERIFY(document.distributeSelected(true));
}

void TestEditor::undoRedo()
{
    EditorDocument document;
    document.setSource(QStringLiteral("/tmp/source.pdf"), {QSizeF(595, 842)});
    document.addText(0, QRectF(10, 10, 100, 30), QStringLiteral("One"));
    QCOMPARE(document.objects().size(), 1);
    document.addText(0, QRectF(10, 60, 100, 30), QStringLiteral("Two"));
    QCOMPARE(document.objects().size(), 2);
    QVERIFY(document.canUndo());
    QVERIFY(document.undo());
    QCOMPARE(document.objects().size(), 1);
    QVERIFY(document.canRedo());
    QVERIFY(document.redo());
    QCOMPARE(document.objects().size(), 2);
    QVERIFY(!document.canRedo());
}

void TestEditor::savesAndLoadsDraft()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    EditorDocument document;
    document.setSource(QStringLiteral("/tmp/source.pdf"),
                       {QSizeF(595, 842), QSizeF(420, 595)});
    document.addText(0, QRectF(10, 10, 100, 30), QStringLiteral("Draft text"));
    const QString path = directory.filePath(QStringLiteral("draft.json"));
    QString error;
    QVERIFY2(document.saveToFile(path, &error), qPrintable(error));

    EditorDocument loaded;
    QVERIFY2(loaded.loadFromFile(path, &error), qPrintable(error));
    QCOMPARE(loaded.pageCount(), 2);
    QCOMPARE(loaded.objects().size(), 1);
    QCOMPARE(loaded.objects().first().text, QStringLiteral("Draft text"));
    QCOMPARE(loaded.sourcePath(), QStringLiteral("/tmp/source.pdf"));
    QVERIFY(!loaded.isModified());
}

void TestEditor::loadsLegacyDraftWithoutNewFields()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QJsonObject legacy{
        {QStringLiteral("version"), 1},
        {QStringLiteral("source"), QStringLiteral("/tmp/legacy.pdf")},
        {QStringLiteral("sourceModified"), 0},
        {QStringLiteral("sourceSize"), 0},
        {QStringLiteral("activePage"), 0},
        {QStringLiteral("nextGroup"), 1},
        {QStringLiteral("pageSizes"), QJsonArray{QJsonArray{595, 842}}},
        {QStringLiteral("objects"),
         QJsonArray{QJsonObject{
             {QStringLiteral("id"), QStringLiteral("legacy-object")},
             {QStringLiteral("page"), 0},
             {QStringLiteral("type"), QStringLiteral("text")},
             {QStringLiteral("rect"), QJsonArray{10, 10, 100, 30}},
             {QStringLiteral("text"), QStringLiteral("Legacy draft text")}}}},
        {QStringLiteral("replacements"),
         QJsonArray{QJsonObject{
             {QStringLiteral("page"), 0},
             {QStringLiteral("instruction"), 3},
             {QStringLiteral("old"), QStringLiteral("Old")},
             {QStringLiteral("new"), QStringLiteral("New")}}}},
    };
    const QString path = directory.filePath(QStringLiteral("legacy.json"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(legacy).toJson(QJsonDocument::Compact));
    file.close();

    EditorDocument document;
    QString error;
    QVERIFY2(document.loadFromFile(path, &error), qPrintable(error));
    QCOMPARE(document.objects().size(), 1);
    const EditorObject &object = document.objects().first();
    QCOMPARE(object.text, QStringLiteral("Legacy draft text"));
    QCOMPARE(object.paragraphSpacing, 0.0);
    QCOMPARE(object.indent, 0.0);
    QVERIFY(!object.autoHeight);
    QCOMPARE(document.replacements().size(), 1);
    QCOMPARE(document.replacements().first().instruction, 3);
    QCOMPARE(document.replacements().first().instructions, QList<int>{3});

    QJsonObject future = legacy;
    future.insert(QStringLiteral("version"), 99);
    const QString futurePath = directory.filePath(QStringLiteral("future.json"));
    QFile futureFile(futurePath);
    QVERIFY(futureFile.open(QIODevice::WriteOnly));
    futureFile.write(QJsonDocument(future).toJson(QJsonDocument::Compact));
    futureFile.close();
    EditorDocument rejected;
    QVERIFY(!rejected.loadFromFile(futurePath, &error));
    QVERIFY(!error.isEmpty());
}

void TestEditor::buildsExportPlan()
{
    EditorDocument document;
    document.setSource(QStringLiteral("/tmp/source.pdf"), {QSizeF(595, 842)});
    EditorObject text;
    text.type = EditorObjectType::Text;
    text.page = 0;
    text.rect = QRectF(40, 50, 300, 60);
    text.text = QStringLiteral("Overlay text");
    text.pointSize = 20;
    document.addObject(text);
    TextReplacement replacement;
    replacement.page = 0;
    replacement.instruction = 3;
    replacement.oldText = QStringLiteral("Old");
    replacement.newText = QStringLiteral("New");
    const QJsonObject plan = buildEditorPlan(document, {replacement});
    QCOMPARE(plan.value(QStringLiteral("source")).toString(),
             QStringLiteral("/tmp/source.pdf"));
    QCOMPARE(plan.value(QStringLiteral("pages")).toArray().size(), 1);
    const QJsonObject object = plan.value(QStringLiteral("pages"))
                                   .toArray()
                                   .first()
                                   .toObject()
                                   .value(QStringLiteral("objects"))
                                   .toArray()
                                   .first()
                                   .toObject();
    QVERIFY(object.contains(QStringLiteral("lines")));
    QCOMPARE(plan.value(QStringLiteral("replacements")).toArray().size(), 1);
}

QTEST_MAIN(TestEditor)

#include "tst_editor.moc"
