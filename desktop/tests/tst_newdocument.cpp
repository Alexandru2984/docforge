#include <QtTest>

#include <QFileInfo>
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
