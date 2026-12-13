#include <QtTest>

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QImage>
#include "core/Database.h"
#include <QLineEdit>
#include <QSpinBox>
#include <QProcess>
#include <QCheckBox>
#include <QPdfDocument>
#include <QTextCursor>
#include <QTextEdit>

namespace {
QString squashed(const QString &text)
{
    return text.simplified().remove(QLatin1Char(' '));
}
}  // namespace
#include <QStandardPaths>
#include <QTemporaryDir>

#include "ui/NewDocumentDialog.h"

using namespace df;

class TestNewDocument : public QObject
{
    Q_OBJECT

private slots:
    void exportsFlowingDocument();
    void paginatesLongDocument();
    void rejectsEmptyDocument();
    void exportsImagesTablesAndPageSetup();
    void headersFootersAndPageNumbers();
    void explicitPageBreak();
    void skipsFirstPageHeader();
    void pageCountFollowsContentChanges();
    void flowDraftRoundTrip();
};

namespace {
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

void TestNewDocument::exportsFlowingDocument()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NewDocumentDialog dialog;
    dialog.setHtml(QStringLiteral(
        "<p style='font-size:14pt'><b>Document nou</b></p>"
        "<p>Text cu diacritice românești: ăâîșț ĂÂÎȘȚ.</p>"
        "<p>A second paragraph that should wrap automatically inside the page "
        "margins and remain searchable in the exported PDF.</p>"));
    const QString path = directory.filePath(QStringLiteral("document.pdf"));
    QString error;
    QVERIFY2(dialog.exportToPdf(path, &error), qPrintable(error));
    QVERIFY(QFileInfo::exists(path));
    const QString qpdf = QStandardPaths::findExecutable(QStringLiteral("qpdf"));
    if (!qpdf.isEmpty()) {
        QProcess process;
        process.start(qpdf, {QStringLiteral("--check"), path});
        QVERIFY(process.waitForFinished(30000));
        QCOMPARE(process.exitCode(), 0);
    }
    const QString text = extracted(path, 0);
    QVERIFY(text.contains(QStringLiteral("diacritice românești")));
    QVERIFY(text.contains(QStringLiteral("ăâîșț")));
    QVERIFY(text.contains(QStringLiteral("A second paragraph")));
    dialog.setHtml(QStringLiteral("<p>Replacement text</p>"));
    QVERIFY(!dialog.exportToPdf(path, &error));
    QCOMPARE(extracted(path, 0), text);
}

void TestNewDocument::paginatesLongDocument()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NewDocumentDialog dialog;
    QString html = QStringLiteral("<p style='font-size:12pt'>");
    for (int index = 0; index < 180; ++index) {
        html += QStringLiteral("Paragraph %1 with enough text to occupy a full "
                               "line of the flowing document layout.<br>")
                    .arg(index + 1);
    }
    html += QStringLiteral("</p>");
    dialog.setHtml(html);
    const QString path = directory.filePath(QStringLiteral("long.pdf"));
    QString error;
    QVERIFY2(dialog.exportToPdf(path, &error), qPrintable(error));
    QPdfDocument document;
    document.load(path);
    QTRY_COMPARE_WITH_TIMEOUT(document.status(), QPdfDocument::Status::Ready,
                              10000);
    QVERIFY2(document.pageCount() >= 2, "Expected automatic pagination");
}

void TestNewDocument::exportsImagesTablesAndPageSetup()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NewDocumentDialog dialog;
    auto *pageSize =
        dialog.findChild<QComboBox *>(QStringLiteral("NewDocumentPageSize"));
    auto *orientation =
        dialog.findChild<QComboBox *>(QStringLiteral("NewDocumentOrientation"));
    auto *margin =
        dialog.findChild<QDoubleSpinBox *>(QStringLiteral("NewDocumentMargin"));
    QVERIFY(pageSize && orientation && margin);
    pageSize->setCurrentIndex(pageSize->findText(QStringLiteral("A5")));
    orientation->setCurrentIndex(1);
    margin->setValue(10);
    dialog.setHtml(QStringLiteral(
        "<p style='font-size:12pt'>Document cu imagine și tabel.</p>"));

    QImage image(140, 70, QImage::Format_RGB32);
    image.fill(QColor(230, 20, 20));
    const QString imagePath = directory.filePath(QStringLiteral("image.png"));
    QVERIFY(image.save(imagePath));
    QString error;
    QVERIFY2(dialog.insertImageFile(imagePath, &error), qPrintable(error));
    dialog.insertTableRows(2, 2);

    const QString path = directory.filePath(QStringLiteral("rich.pdf"));
    QVERIFY2(dialog.exportToPdf(path, &error), qPrintable(error));
    QPdfDocument document;
    document.load(path);
    QTRY_COMPARE_WITH_TIMEOUT(document.status(), QPdfDocument::Status::Ready,
                              10000);
    QVERIFY(document.pageCount() >= 1);
    QCOMPARE(document.pagePointSize(0), QSizeF(595, 420));
    const QString text = document.getAllText(0).text();
    QVERIFY(text.contains(QStringLiteral("imagine")));
    QVERIFY(text.contains(QStringLiteral("tabel")));
    const QSizeF size = document.pagePointSize(0);
    const QImage rendered = document.render(
        0, QSize(qRound(size.width()), qRound(size.height())));
    QVERIFY(!rendered.isNull());
    int red = 0;
    for (int y = 0; y < rendered.height(); y += 2) {
        for (int x = 0; x < rendered.width(); x += 2) {
            const QColor color = rendered.pixelColor(x, y);
            if (color.red() > 150 && color.green() < 100 && color.blue() < 100)
                ++red;
        }
    }
    QVERIFY2(red > 20, "The inserted image is missing from the exported PDF");
}

void TestNewDocument::headersFootersAndPageNumbers()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NewDocumentDialog dialog;
    auto *header = dialog.findChild<QLineEdit *>(QStringLiteral("HeaderCenter"));
    auto *footer = dialog.findChild<QLineEdit *>(QStringLiteral("FooterCenter"));
    auto *start = dialog.findChild<QSpinBox *>(QStringLiteral("NewDocumentStartPage"));
    QVERIFY(header && footer && start);
    header->setText(QStringLiteral("DocForge acceptance header"));
    footer->setText(QStringLiteral("Page {page} of {pages}"));
    start->setValue(3);
    QString html = QStringLiteral("<p style='font-size:12pt'>");
    for (int index = 0; index < 90; ++index) {
        html += QStringLiteral("Paragraph %1 with enough text to fill the page "
                               "and force a second page.<br>")
                    .arg(index + 1);
    }
    html += QStringLiteral("</p>");
    dialog.setHtml(html);
    const QString path = directory.filePath(QStringLiteral("headers.pdf"));
    QString error;
    QVERIFY2(dialog.exportToPdf(path, &error), qPrintable(error));
    QPdfDocument document;
    document.load(path);
    QTRY_COMPARE_WITH_TIMEOUT(document.status(), QPdfDocument::Status::Ready,
                              10000);
    QVERIFY(document.pageCount() >= 2);
    const QString first = squashed(document.getAllText(0).text());
    QVERIFY(first.contains(QStringLiteral("DocForgeacceptanceheader")));
    QVERIFY(first.contains(QStringLiteral("Page3of")));
    const QString second = squashed(document.getAllText(1).text());
    QVERIFY(second.contains(QStringLiteral("Page4of")));
    const QSizeF size = document.pagePointSize(0);
    QVERIFY(size.height() > 700);
}

void TestNewDocument::explicitPageBreak()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NewDocumentDialog dialog;
    dialog.setHtml(QStringLiteral("<p>First page content</p>"));
    auto *editor = dialog.findChild<QTextEdit *>(QStringLiteral("NewDocumentEditor"));
    QVERIFY(editor);
    editor->moveCursor(QTextCursor::End);
    dialog.insertPageBreak();
    editor->insertPlainText(QStringLiteral("Second page after break"));
    const QString path = directory.filePath(QStringLiteral("break.pdf"));
    QString error;
    QVERIFY2(dialog.exportToPdf(path, &error), qPrintable(error));
    QPdfDocument document;
    document.load(path);
    QTRY_COMPARE_WITH_TIMEOUT(document.status(), QPdfDocument::Status::Ready,
                              10000);
    QVERIFY2(document.pageCount() >= 2, "The explicit page break was ignored");
    QStringList texts;
    for (int page = 0; page < document.pageCount(); ++page)
        texts.append(document.getAllText(page).text());
    QVERIFY2(texts.join(QStringLiteral(" | ")).contains(QStringLiteral("First page")),
             qPrintable(texts.join(QStringLiteral(" | "))));
    bool foundSecond = false;
    for (const QString &text : texts) {
        if (text.contains(QStringLiteral("Second page after break")))
            foundSecond = true;
    }
    QVERIFY2(foundSecond, qPrintable(texts.join(QStringLiteral(" | "))));
}

void TestNewDocument::skipsFirstPageHeader()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NewDocumentDialog dialog;
    auto *header = dialog.findChild<QLineEdit *>(QStringLiteral("HeaderCenter"));
    auto *skip = dialog.findChild<QCheckBox *>(QStringLiteral("NewDocumentSkipFirst"));
    QVERIFY(header && skip);
    header->setText(QStringLiteral("Only later header"));
    skip->setChecked(true);
    QString html;
    for (int index = 0; index < 80; ++index) {
        html += QStringLiteral("Line %1 to force pagination.<br>").arg(index);
    }
    dialog.setHtml(html);
    const QString path = directory.filePath(QStringLiteral("skip.pdf"));
    QString error;
    QVERIFY2(dialog.exportToPdf(path, &error), qPrintable(error));
    QPdfDocument document;
    document.load(path);
    QTRY_COMPARE_WITH_TIMEOUT(document.status(), QPdfDocument::Status::Ready,
                              10000);
    QVERIFY(document.pageCount() >= 2);
    QVERIFY(!squashed(document.getAllText(0).text()).contains(
        QStringLiteral("Onlylaterheader")));
    QVERIFY2(squashed(document.getAllText(1).text()).contains(
                 QStringLiteral("Onlylaterheader")),
             qPrintable(document.getAllText(1).text()));
}

void TestNewDocument::pageCountFollowsContentChanges()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    NewDocumentDialog dialog;
    QString html;
    for (int index = 0; index < 160; ++index) {
        html += QStringLiteral("Paragraph %1 with enough words to occupy a full "
                               "line in the page layout.<br>")
                    .arg(index);
    }
    dialog.setHtml(html);
    const QString many = directory.filePath(QStringLiteral("many.pdf"));
    QString error;
    QVERIFY2(dialog.exportToPdf(many, &error), qPrintable(error));
    QPdfDocument document;
    document.load(many);
    QTRY_COMPARE_WITH_TIMEOUT(document.status(), QPdfDocument::Status::Ready,
                              10000);
    const int manyPages = document.pageCount();
    QVERIFY(manyPages >= 2);
    dialog.setHtml(QStringLiteral("<p>Short document.</p>"));
    const QString shortPath = directory.filePath(QStringLiteral("short.pdf"));
    QVERIFY2(dialog.exportToPdf(shortPath, &error), qPrintable(error));
    QPdfDocument shortDocument;
    shortDocument.load(shortPath);
    QTRY_COMPARE_WITH_TIMEOUT(shortDocument.status(),
                              QPdfDocument::Status::Ready, 10000);
    QVERIFY(shortDocument.pageCount() < manyPages);
}

void TestNewDocument::flowDraftRoundTrip()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    Database database;
    QString error;
    QVERIFY2(database.open(directory.filePath(QStringLiteral("flow.db")), &error),
             qPrintable(error));
    NewDocumentDialog dialog(nullptr, &database);
    dialog.setHtml(QStringLiteral(
        "<p>Flowing document draft with Romanian ăâîșț text.</p>"));
    auto *header = dialog.findChild<QLineEdit *>(QStringLiteral("HeaderCenter"));
    auto *footer = dialog.findChild<QLineEdit *>(QStringLiteral("FooterCenter"));
    auto *start = dialog.findChild<QSpinBox *>(QStringLiteral("NewDocumentStartPage"));
    QVERIFY(header && footer && start);
    header->setText(QStringLiteral("Draft header"));
    footer->setText(QStringLiteral("{page} of {pages}"));
    start->setValue(7);
    const QString draftPath = directory.filePath(QStringLiteral("flow-draft.json"));
    QVERIFY2(dialog.saveDraftToFile(QStringLiteral("Flow acceptance"), draftPath,
                                    &error),
             qPrintable(error));
    QVERIFY(QFileInfo::exists(draftPath));
    QVERIFY(database.draftForSource(QStringLiteral("flow"), QString()).id > 0);

    NewDocumentDialog restored(nullptr, &database);
    QVERIFY2(restored.loadDraftFromFile(draftPath, &error), qPrintable(error));
    const QString output = directory.filePath(QStringLiteral("flow-draft.pdf"));
    QVERIFY2(restored.exportToPdf(output, &error), qPrintable(error));
    QPdfDocument document;
    document.load(output);
    QTRY_COMPARE_WITH_TIMEOUT(document.status(), QPdfDocument::Status::Ready,
                              10000);
    const QString text = squashed(document.getAllText(0).text());
    QVERIFY(text.contains(QStringLiteral("Flowingdocumentdraft")));
    QVERIFY2(text.contains(QStringLiteral("Draftheader")),
             qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("7of")), qPrintable(text));
    QVERIFY(document.pagePointSize(0).height() > 700);
}

void TestNewDocument::rejectsEmptyDocument()
{
    QTemporaryDir directory;
    NewDocumentDialog dialog;
    QString error;
    QVERIFY(!dialog.exportToPdf(directory.filePath(QStringLiteral("empty.pdf")),
                                &error));
    QVERIFY(!error.isEmpty());
}

QTEST_MAIN(TestNewDocument)

#include "tst_newdocument.moc"
