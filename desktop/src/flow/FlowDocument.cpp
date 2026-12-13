#include "flow/FlowDocument.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QAbstractTextDocumentLayout>
#include <QTextDocument>

#include <algorithm>
#include <cmath>

namespace df {
namespace {

QString nonEmpty(const QString &value)
{
    return value.trimmed();
}

bool hasHeader(const FlowSettings &settings)
{
    return !nonEmpty(settings.headerLeft).isEmpty() ||
           !nonEmpty(settings.headerCenter).isEmpty() ||
           !nonEmpty(settings.headerRight).isEmpty();
}

bool hasFooter(const FlowSettings &settings)
{
    return !nonEmpty(settings.footerLeft).isEmpty() ||
           !nonEmpty(settings.footerCenter).isEmpty() ||
           !nonEmpty(settings.footerRight).isEmpty();
}

void drawBand(QPainter &painter, const FlowSettings &settings,
              const QRectF &rect, const QString &left, const QString &center,
              const QString &right, int pageNumber, int totalPages,
              bool header)
{
    QFont font(QStringLiteral("DejaVu Sans"));
    font.setPointSizeF(std::max(5.0, header ? settings.headerFontSizePt
                                            : settings.footerFontSizePt));
    painter.save();
    painter.setFont(font);
    const QString l = FlowDocument::expandPlaceholders(left, pageNumber, totalPages);
    const QString c = FlowDocument::expandPlaceholders(center, pageNumber, totalPages);
    const QString r = FlowDocument::expandPlaceholders(right, pageNumber, totalPages);
    const QFontMetricsF metrics(font);
    if (!l.isEmpty())
        painter.drawText(QRectF(rect.left(), rect.top(), rect.width() / 3.0,
                                rect.height()),
                         Qt::AlignLeft | (header ? Qt::AlignTop : Qt::AlignBottom),
                         l);
    if (!c.isEmpty())
        painter.drawText(QRectF(rect.left() + rect.width() / 3.0, rect.top(),
                                rect.width() / 3.0, rect.height()),
                         Qt::AlignHCenter | (header ? Qt::AlignTop : Qt::AlignBottom),
                         c);
    if (!r.isEmpty())
        painter.drawText(QRectF(rect.left() + rect.width() * 2.0 / 3.0, rect.top(),
                                rect.width() / 3.0, rect.height()),
                         Qt::AlignRight | (header ? Qt::AlignTop : Qt::AlignBottom),
                         r);
    painter.restore();
}

}  // namespace

qreal FlowDocument::headerBand(const FlowSettings &settings)
{
    if (!hasHeader(settings))
        return 0.0;
    return std::max(12.0, settings.headerFontSizePt * 1.5) +
           std::max(0.0, settings.headerSpacingPt);
}

qreal FlowDocument::footerBand(const FlowSettings &settings)
{
    if (!hasFooter(settings))
        return 0.0;
    return std::max(12.0, settings.footerFontSizePt * 1.5) +
           std::max(0.0, settings.footerSpacingPt);
}

QRectF FlowDocument::contentRect(const FlowSettings &settings)
{
    const qreal left = settings.marginsPt.left();
    const qreal top = settings.marginsPt.top() + headerBand(settings);
    const qreal right = settings.pageSizePt.width() - settings.marginsPt.right();
    const qreal bottom = settings.pageSizePt.height() - settings.marginsPt.bottom() -
                         footerBand(settings);
    return QRectF(QPointF(left, top), QPointF(right, bottom));
}

void FlowDocument::applyPageSize(QTextDocument &document,
                                 const FlowSettings &settings)
{
    const QRectF content = contentRect(settings);
    document.setPageSize(QSizeF(std::max(20.0, content.width()),
                                std::max(20.0, content.height())));
    document.setDocumentMargin(0);
}

int FlowDocument::pageCount(QTextDocument &document,
                            const FlowSettings &settings)
{
    applyPageSize(document, settings);
    document.documentLayout()->documentSize();
    return std::max(1, document.pageCount());
}

bool FlowDocument::exportPdf(QTextDocument &document,
                             const FlowSettings &settings, const QString &path,
                             QString *error)
{
    if (!settings.pageSizePt.isValid() || settings.pageSizePt.isEmpty()) {
        if (error)
            *error = QObject::tr("Invalid page size.");
        return false;
    }
    applyPageSize(document, settings);
    const int pages = pageCount(document, settings);
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(settings.pageSizePt, QPageSize::Point));
    writer.setPageMargins(QMarginsF(0, 0, 0, 0), QPageLayout::Point);
    writer.setResolution(72);
    writer.setTitle(QStringLiteral("DocForge document"));
    writer.setCreator(QStringLiteral("DocForge Desktop"));

    QPainter painter(&writer);
    if (!painter.isActive()) {
        if (error)
            *error = QObject::tr("The PDF painter could not be started.");
        return false;
    }
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    const QRectF content = contentRect(settings);
    for (int page = 0; page < pages; ++page) {
        if (page > 0)
            writer.newPage();
        const int displayNumber = settings.startPageNumber + page;
        if (!(settings.skipFirstPageHeaderFooter && page == 0)) {
            drawBand(painter, settings,
                     QRectF(settings.marginsPt.left(), settings.marginsPt.top(),
                            content.width(), headerBand(settings)),
                     settings.headerLeft, settings.headerCenter,
                     settings.headerRight, displayNumber, pages, true);
            drawBand(painter, settings,
                     QRectF(settings.marginsPt.left(),
                            settings.pageSizePt.height() -
                                settings.marginsPt.bottom() - footerBand(settings),
                            content.width(), footerBand(settings)),
                     settings.footerLeft, settings.footerCenter,
                     settings.footerRight, displayNumber, pages, false);
        }
        painter.save();
        painter.setClipRect(content);
        painter.translate(content.left(),
                          content.top() - page * content.height());
        document.drawContents(&painter,
                              QRectF(0, page * content.height(),
                                     content.width(), content.height()));
        painter.restore();
    }
    painter.end();
    return true;
}

QList<QImage> FlowDocument::renderPages(QTextDocument &document,
                                        const FlowSettings &settings,
                                        qreal scale, QString *error)
{
    QList<QImage> images;
    if (scale <= 0)
        scale = 1.0;
    applyPageSize(document, settings);
    const int pages = pageCount(document, settings);
    const QRectF content = contentRect(settings);
    for (int page = 0; page < pages; ++page) {
        QImage image(
            QSize(qCeil(settings.pageSizePt.width() * scale),
                  qCeil(settings.pageSizePt.height() * scale)),
            QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::white);
        QPainter painter(&image);
        painter.scale(scale, scale);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        const int displayNumber = settings.startPageNumber + page;
        if (!(settings.skipFirstPageHeaderFooter && page == 0)) {
            drawBand(painter, settings,
                     QRectF(settings.marginsPt.left(), settings.marginsPt.top(),
                            content.width(), headerBand(settings)),
                     settings.headerLeft, settings.headerCenter,
                     settings.headerRight, displayNumber, pages, true);
            drawBand(painter, settings,
                     QRectF(settings.marginsPt.left(),
                            settings.pageSizePt.height() -
                                settings.marginsPt.bottom() - footerBand(settings),
                            content.width(), footerBand(settings)),
                     settings.footerLeft, settings.footerCenter,
                     settings.footerRight, displayNumber, pages, false);
        }
        painter.save();
        painter.setClipRect(content);
        painter.translate(content.left(),
                          content.top() - page * content.height());
        document.drawContents(&painter,
                              QRectF(0, page * content.height(),
                                     content.width(), content.height()));
        painter.restore();
        images.append(image);
    }
    Q_UNUSED(error);
    return images;
}

QString FlowDocument::expandPlaceholders(const QString &text, int pageNumber,
                                         int totalPages)
{
    QString value = text;
    value.replace(QStringLiteral("{page}"), QString::number(pageNumber));
    value.replace(QStringLiteral("{pages}"), QString::number(totalPages));
    value.replace(QStringLiteral("{total}"), QString::number(totalPages));
    return value;
}

}  // namespace df
