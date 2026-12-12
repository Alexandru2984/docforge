#include <QtTest>

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QPdfDocument>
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
