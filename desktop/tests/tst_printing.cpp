#include <QtTest>

#include <QComboBox>
#include <QFile>
#include <QLineEdit>
#include <QFileInfo>
#include <QImage>
#include <QPdfDocument>
#include <QPrinter>
#include <QTemporaryDir>

#include "processing/PrintService.h"
#include "ui/PrintDialog.h"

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
    return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}

int darkPixels(const QImage &image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor pixel = image.pixelColor(x, y);
            const int grayOverPaper = qGray(pixel.rgb()) * pixel.alpha() +
                                      255 * (255 - pixel.alpha());
            if (grayOverPaper < 200 * 255)
                ++count;
        }
    }
    return count;
}

}  // namespace

class TestPrinting : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanupTestCase();
    void printsPageRangeToPdf();
    void printsLandscapeAndCopies();
    void keepsAsymmetricMarginsAcrossPaints();
    void reportsInvalidRange();
    void dialogExposesOptions();

private:
    std::unique_ptr<QTemporaryDir> m_output;
};

void TestPrinting::initTestCase()
{
    m_output = std::make_unique<QTemporaryDir>();
    QVERIFY(m_output->isValid());
}

void TestPrinting::cleanupTestCase()
{
    m_output.reset();
}

void TestPrinting::printsPageRangeToPdf()
{
    const QString source = fixturePath(QStringLiteral("simple.pdf"));
    const QByteArray hash = hashFile(source);
    QPdfDocument document;
    document.load(source);
    QTRY_COMPARE(document.status(), QPdfDocument::Status::Ready);
    PrintOptions options;
    options.pages = QStringLiteral("2-3");
    options.paperSize = QPageSize::A4;
    options.orientation = QPageLayout::Portrait;
    options.scale = PrintOptions::Scale::Fit;
    options.marginsMm = QMarginsF(10, 10, 10, 10);
    const QString output = m_output->filePath(QStringLiteral("print-range.pdf"));
    QString error;
    QVERIFY2(PrintService::printToPdf(&document, options, output, &error),
             qPrintable(error));
    QVERIFY(QFileInfo::exists(output));
    QPdfDocument printed;
    printed.load(output);
    QTRY_COMPARE(printed.status(), QPdfDocument::Status::Ready);
    QCOMPARE(printed.pageCount(), 2);
    QVERIFY(qAbs(printed.pagePointSize(0).width() - 595.28) < 1.5);
    QVERIFY(qAbs(printed.pagePointSize(0).height() - 841.89) < 1.5);
    const QImage first = printed.render(0, QSize(400, 566));
    const QImage second = printed.render(1, QSize(400, 566));
    QVERIFY(darkPixels(first) > 50);
    QVERIFY(darkPixels(second) > 50);
    QVERIFY(first != second);
    QCOMPARE(hashFile(source), hash);
}

void TestPrinting::printsLandscapeAndCopies()
{
    QPdfDocument document;
    document.load(fixturePath(QStringLiteral("simple.pdf")));
    QTRY_COMPARE(document.status(), QPdfDocument::Status::Ready);
    PrintOptions options;
    options.pages = QStringLiteral("1");
    options.paperSize = QPageSize::A4;
    options.orientation = QPageLayout::Landscape;
    options.scale = PrintOptions::Scale::Custom;
    options.scalePercent = 80;
    options.copies = 2;
    const QString output = m_output->filePath(QStringLiteral("print-landscape.pdf"));
    QString error;
    QVERIFY2(PrintService::printToPdf(&document, options, output, &error),
             qPrintable(error));
    QPdfDocument printed;
    printed.load(output);
    QTRY_COMPARE(printed.status(), QPdfDocument::Status::Ready);
    QCOMPARE(printed.pageCount(), 2);
    QVERIFY(printed.pagePointSize(0).width() >
            printed.pagePointSize(0).height());
}

void TestPrinting::keepsAsymmetricMarginsAcrossPaints()
{
    QPdfDocument document;
    QCOMPARE(document.load(fixturePath(QStringLiteral("simple.pdf"))), QPdfDocument::Error::None);
    PrintOptions options;
    options.pages = QStringLiteral("1");
    options.paperSize = QPageSize::A4;
    options.marginsMm = QMarginsF(30, 35, 0, 0);
    options.scale = PrintOptions::Scale::Fit;
    QPrinter printer;
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setResolution(150);
    PrintService::configurePrinter(&printer, options);

    QImage previous;
    for (int pass = 0; pass < 2; ++pass) {
        const QString path = m_output->filePath(QStringLiteral("margins-%1.pdf").arg(pass));
        printer.setOutputFileName(path);
        QString error;
        QVERIFY2(PrintService::paint(&document, &printer, options, &error), qPrintable(error));
        QPdfDocument printed;
        QCOMPARE(printed.load(path), QPdfDocument::Error::None);
        const QImage image = printed.render(0, QSize(595, 842));
        QVERIFY(!image.isNull());
        int left = image.width();
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < left; ++x)
                if (qAlpha(image.pixel(x, y)) > 200 && qGray(image.pixel(x, y)) < 100)
                    left = x;
        QVERIFY2(left >= 125 && left <= 150, qPrintable(QString::number(left)));
        if (pass > 0)
            QCOMPARE(image, previous);
        previous = image;
    }
}

void TestPrinting::reportsInvalidRange()
{
    QPdfDocument document;
    document.load(fixturePath(QStringLiteral("simple.pdf")));
    QTRY_COMPARE(document.status(), QPdfDocument::Status::Ready);
    PrintOptions options;
    options.pages = QStringLiteral("99");
    QString error;
    QVERIFY(!PrintService::printToPdf(
        &document, options, m_output->filePath(QStringLiteral("bad.pdf")), &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!QFileInfo::exists(m_output->filePath(QStringLiteral("bad.pdf"))));
}

void TestPrinting::dialogExposesOptions()
{
    QPdfDocument document;
    document.load(fixturePath(QStringLiteral("simple.pdf")));
    QTRY_COMPARE(document.status(), QPdfDocument::Status::Ready);
    PrintDialog dialog(&document, fixturePath(QStringLiteral("simple.pdf")), 1);
    auto *pages = dialog.findChild<QLineEdit *>(QStringLiteral("PrintPages"));
    auto *scale = dialog.findChild<QComboBox *>(QStringLiteral("PrintScale"));
    QVERIFY(pages && scale);
    pages->setText(QStringLiteral("1-2"));
    QCOMPARE(dialog.options().pages, QStringLiteral("1-2"));
    const QString output = m_output->filePath(QStringLiteral("dialog-print.pdf"));
    QString error;
    QVERIFY2(dialog.saveToPdf(output, &error), qPrintable(error));
    QPdfDocument printed;
    printed.load(output);
    QTRY_COMPARE(printed.status(), QPdfDocument::Status::Ready);
    QCOMPARE(printed.pageCount(), 2);
}

QTEST_MAIN(TestPrinting)

#include "tst_printing.moc"
