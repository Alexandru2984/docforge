#include "processing/PrintService.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPageLayout>
#include <QPainter>
#include <QPdfDocument>

#include <algorithm>
#include <QPrinter>

#include "core/PageSelection.h"

namespace df {
namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("PrintService", text);
}

bool setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

}  // namespace

void PrintService::configurePrinter(QPrinter *printer, const PrintOptions &options)
{
    if (!printer)
        return;
    printer->setPageSize(QPageSize(options.paperSize));
    printer->setPageOrientation(options.orientation);
    printer->setPageMargins(options.marginsMm, QPageLayout::Millimeter);
    printer->setCopyCount(std::max(1, options.copies));
    printer->setDocName(QCoreApplication::applicationName());
}

bool PrintService::paint(QPdfDocument *document, QPrinter *printer,
                         const PrintOptions &options, QString *error)
{
    if (!document || document->status() != QPdfDocument::Status::Ready)
        return setError(error, tr("The PDF document is not ready."));
    if (!printer)
        return setError(error, tr("The printer is unavailable."));
    QList<int> pages;
    try {
        pages = parsePageSelection(options.pages, document->pageCount());
    } catch (const PageSelectionError &selectionError) {
        return setError(error, selectionError.message());
    }
    if (pages.isEmpty())
        return setError(error, tr("Select at least one page."));
    const int resolution = std::max(72, printer->resolution());
    const int copies = std::max(1, options.copies);
    printer->setCopyCount(1);
    QPainter painter;
    if (!painter.begin(printer))
        return setError(error, tr("The printer could not be initialized."));
    bool first = true;
    for (int copy = 0; copy < copies; ++copy) {
        for (int page : pages) {
            if (!first && !printer->newPage()) {
                painter.end();
                return setError(error, tr("The printer rejected a new page."));
            }
            first = false;
            const QRectF paintRect =
                printer->pageLayout().paintRectPixels(resolution);
            const QSizeF sourcePoints = document->pagePointSize(page - 1);
            if (sourcePoints.width() <= 0 || sourcePoints.height() <= 0)
                continue;
            double scale = 1.0;
            if (options.scale == PrintOptions::Scale::Fit) {
                scale = std::min(paintRect.width() / sourcePoints.width(),
                                 paintRect.height() / sourcePoints.height());
            } else if (options.scale == PrintOptions::Scale::Custom) {
                scale = std::max(1.0, options.scalePercent) / 100.0;
            }
            const double dpiScale = resolution / 72.0;
            const QSize targetSize(
                std::max(1, qRound(sourcePoints.width() * scale * dpiScale)),
                std::max(1, qRound(sourcePoints.height() * scale * dpiScale)));
            QImage image = document->render(page - 1, targetSize);
            if (image.isNull())
                continue;
            const QRectF target(paintRect.center().x() - targetSize.width() / 2.0,
                                paintRect.center().y() - targetSize.height() / 2.0,
                                targetSize.width(), targetSize.height());
            painter.drawImage(target, image);
        }
    }
    painter.end();
    return true;
}

bool PrintService::printToPdf(QPdfDocument *document, const PrintOptions &options,
                              const QString &output, QString *error)
{
    if (!document || document->status() != QPdfDocument::Status::Ready)
        return setError(error, tr("The PDF document is not ready."));
    if (output.trimmed().isEmpty())
        return setError(error, tr("Choose a print-ready PDF destination."));
    if (QFileInfo::exists(output))
        return setError(error, tr("DocForge does not overwrite an existing file."));
    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(output);
    printer.setResolution(150);
    configurePrinter(&printer, options);
    if (!paint(document, &printer, options, error)) {
        QFile::remove(output);
        return false;
    }
    if (!QFileInfo::exists(output) || QFileInfo(output).size() == 0)
        return setError(error, tr("The print-ready PDF was not created."));
    return true;
}

}  // namespace df
