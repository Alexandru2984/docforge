#include "processing/PrintService.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QPageLayout>
#include <QPainter>
#include <QPdfDocument>
#include <QTemporaryDir>

#include <algorithm>
#include <cmath>
#include <QPrinter>

#include "core/PageSelection.h"
#include "processing/Processor.h"

namespace df {
namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("df::PrintService", text);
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
    QPageLayout layout = printer->pageLayout();
    layout.setMode(QPageLayout::StandardMode);
    const QRectF paintRect = layout.paintRectPixels(resolution);
    printer->setFullPage(true);
    printer->setCopyCount(1);
    QPainter painter;
    if (!painter.begin(printer))
        return setError(error, tr("The printer could not be initialized."));
    painter.setClipRect(paintRect);
    bool first = true;
    for (int copy = 0; copy < copies; ++copy) {
        for (int page : pages) {
            if (!first && !printer->newPage()) {
                painter.end();
                return setError(error, tr("The printer rejected a new page."));
            }
            first = false;
            const QSizeF sourcePoints = document->pagePointSize(page - 1);
            if (sourcePoints.isEmpty())
                return setError(error, tr("The page could not be rendered for printing."));
            const QSizeF sourcePixels = sourcePoints * (resolution / 72.0);
            double scale = 1.0;
            if (options.scale == PrintOptions::Scale::Fit) {
                scale = std::min(paintRect.width() / sourcePixels.width(),
                                 paintRect.height() / sourcePixels.height());
            } else if (options.scale == PrintOptions::Scale::Custom) {
                scale = std::max(1.0, options.scalePercent) / 100.0;
            }
            const QSizeF targetSize = sourcePixels * scale;
            if (!std::isfinite(targetSize.width()) || !std::isfinite(targetSize.height()) ||
                targetSize.isEmpty())
                return setError(error, tr("The page could not be rendered for printing."));
            QSizeF rasterSize = targetSize;
            if (rasterSize.width() > 4096 || rasterSize.height() > 4096)
                rasterSize.scale(QSizeF(4096, 4096), Qt::KeepAspectRatio);
            const QImage image = document->render(
                page - 1, rasterSize.toSize().expandedTo(QSize(1, 1)));
            if (image.isNull())
                return setError(error, tr("The page could not be rendered for printing."));
            const QRectF target(paintRect.center().x() - targetSize.width() / 2.0,
                                paintRect.center().y() - targetSize.height() / 2.0,
                                targetSize.width(), targetSize.height());
            painter.drawImage(target, image);
        }
    }
    return painter.end() ||
           setError(error, tr("The printer could not finish the document."));
}

bool PrintService::printToPdf(QPdfDocument *document, const PrintOptions &options,
                              const QString &output, QString *error)
{
    if (!document || document->status() != QPdfDocument::Status::Ready)
        return setError(error, tr("The PDF document is not ready."));
    if (output.trimmed().isEmpty())
        return setError(error, tr("Choose a print-ready PDF destination."));
    const QFileInfo target(output);
    if (target.exists() || target.isSymLink())
        return setError(error, tr("DocForge does not overwrite an existing file."));
    QTemporaryDir stage(QDir(target.absolutePath()).filePath(QStringLiteral(".docforge-print-XXXXXX")));
    if (!stage.isValid())
        return setError(error, tr("The print-ready PDF was not created."));
    const QString staged = stage.filePath(QStringLiteral("print.pdf"));
    {
        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(staged);
        printer.setResolution(150);
        configurePrinter(&printer, options);
        if (!paint(document, &printer, options, error))
            return false;
    }
    QPdfDocument validation;
    if (validation.load(staged) != QPdfDocument::Error::None ||
        validation.status() != QPdfDocument::Status::Ready || validation.pageCount() == 0)
        return setError(error, tr("The print-ready PDF was not created."));
    validation.close();
    if (Processor::publishStagedOutput(staged, target.absolutePath(), target.fileName(), {}, false).isEmpty())
        return setError(error, tr("The print-ready PDF was not created."));
    return true;
}

}  // namespace df
