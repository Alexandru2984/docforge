#include "pdf/PdfView.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPdfDocument>
#include <QPdfDocumentRenderOptions>
#include <QPdfLink>
#include <QPdfLinkModel>
#include <QPdfPageRenderer>
#include <QPdfSearchModel>
#include <QScrollBar>
#include <QStyle>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <limits>
#include <QLineF>

#include "app/Theme.h"

namespace df {
namespace {

constexpr int kPageMargin = 16;
constexpr int kPageSpacing = 12;
constexpr qint64 kCacheLimitBytes = 160LL * 1024 * 1024;
constexpr int kCacheLimitPages = 80;
constexpr int kMaxRenderDimension = 4096;
constexpr qint64 kMaxRenderPixels = 16LL * 1024 * 1024;

QPdfDocumentRenderOptions::Rotation renderRotation(int degrees)
{
    switch (degrees % 360) {
    case 90:
        return QPdfDocumentRenderOptions::Rotation::Clockwise90;
    case 180:
        return QPdfDocumentRenderOptions::Rotation::Clockwise180;
    case 270:
        return QPdfDocumentRenderOptions::Rotation::Clockwise270;
    default:
        return QPdfDocumentRenderOptions::Rotation::None;
    }
}

}  // namespace

PdfView::PdfView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    viewport()->setAutoFillBackground(false);

    m_renderer = new QPdfPageRenderer(this);
    m_renderer->setRenderMode(QPdfPageRenderer::RenderMode::MultiThreaded);
    connect(m_renderer, &QPdfPageRenderer::pageRendered, this,
            [this](int page, QSize imageSize, const QImage &image,
                   QPdfDocumentRenderOptions options, quint64 requestId) {
                const QString key = m_requestKeys.take(requestId);
                QString actualKey = key;
                if (actualKey.isEmpty())
                    actualKey = cacheKey(page, imageSize);
                m_pending.remove(actualKey);
                if (image.isNull())
                    return;
                CachedPage entry;
                entry.image = image;
                entry.bytes = qint64(image.width()) * image.height() * 4;
                if (m_cache.contains(actualKey)) {
                    m_cacheBytes -= m_cache.value(actualKey).bytes;
                    m_cacheOrder.removeAll(actualKey);
                }
                m_cache.insert(actualKey, entry);
                m_cacheOrder.append(actualKey);
                m_cacheBytes += entry.bytes;
                trimCache();
                viewport()->update();
                emit pageRendered(page);
            });

    m_rendererResetTimer.setSingleShot(true);
    m_rendererResetTimer.setInterval(120);
    connect(&m_rendererResetTimer, &QTimer::timeout, this,
            &PdfView::resetRendererNow);

    horizontalScrollBar()->setSingleStep(40);
    verticalScrollBar()->setSingleStep(40);
}

PdfView::~PdfView() = default;

void PdfView::setDocument(QPdfDocument *document)
{
    if (m_document == document)
        return;
    m_document = document;
    m_cache.clear();
    m_cacheOrder.clear();
    m_cacheBytes = 0;
    m_pending.clear();
    m_requestKeys.clear();
    m_selection.reset();
    m_selectionPage = -1;
    m_searchResultIndex = -1;
    m_pageSizes.clear();
    m_currentPage = 0;

    if (m_renderer)
        m_renderer->setDocument(document);

    if (m_document && m_document->status() == QPdfDocument::Status::Ready) {
        const int count = m_document->pageCount();
        m_pageSizes.reserve(count);
        for (int page = 0; page < count; ++page) {
            QSizeF size = m_document->pagePointSize(page);
            if (size.width() <= 1 || size.height() <= 1)
                size = QSizeF(595, 842);
            m_pageSizes.append(size);
        }
    }

    m_zoomMode = ZoomMode::FitWidth;
    relayout(false);
    if (!m_pageSizes.isEmpty())
        emit pageChanged(m_currentPage);
    emit zoomChanged(m_zoom);
    emitSelectionChanged();
}

void PdfView::setSearchModel(QPdfSearchModel *model)
{
    m_searchModel = model;
    viewport()->update();
}

void PdfView::setPageMode(PageMode mode)
{
    if (m_pageMode == mode)
        return;
    m_pageMode = mode;
    relayout(true);
}

void PdfView::setZoomMode(ZoomMode mode)
{
    if (!m_document)
        return;
    m_zoomMode = mode;
    relayout(true);
    emit zoomChanged(m_zoom);
}

void PdfView::setZoomFactor(qreal zoom)
{
    if (!m_document)
        return;
    m_zoomMode = ZoomMode::Custom;
    const qreal clamped = std::clamp(zoom, 0.1, 8.0);
    if (qFuzzyCompare(clamped, m_zoom))
        return;
    m_zoom = clamped;
    relayout(true);
    emit zoomChanged(m_zoom);
}

void PdfView::zoomIn()
{
    setZoomFactor(m_zoom * 1.25);
}

void PdfView::zoomOut()
{
    setZoomFactor(m_zoom / 1.25);
}

void PdfView::rotateView(int degrees)
{
    if (!m_document)
        return;
    m_viewRotation = ((m_viewRotation + degrees) % 360 + 360) % 360;
    relayout(true);
}

void PdfView::goToPage(int page)
{
    if (!m_document || m_pageSizes.isEmpty())
        return;
    page = std::clamp(page, 0, int(m_pageSizes.size()) - 1);
    const bool changed = page != m_currentPage;
    m_currentPage = page;
    if (m_pageMode == PageMode::SinglePage) {
        relayout(false);
    } else {
        const QRectF rect = pageRect(page);
        if (rect.isValid()) {
            const int target = qRound(rect.top() - kPageMargin);
            verticalScrollBar()->setValue(
                std::clamp(target, 0, verticalScrollBar()->maximum()));
        }
    }
    if (changed)
        emit pageChanged(page);
}

void PdfView::goToLocation(int page, const QPointF &point)
{
    if (!m_document || m_pageSizes.isEmpty())
        return;
    goToPage(page);
    const QRectF rect = pageRect(page);
    if (!rect.isValid())
        return;
    const QPointF viewPoint = toViewPoint(page, point);
    const qreal targetY = rect.top() + viewPoint.y() - viewport()->height() / 3.0;
    verticalScrollBar()->setValue(
        std::clamp(qRound(targetY), 0, verticalScrollBar()->maximum()));
    const qreal targetX = rect.left() + viewPoint.x() - viewport()->width() / 2.0;
    horizontalScrollBar()->setValue(
        std::clamp(qRound(targetX), 0, horizontalScrollBar()->maximum()));
}

QRectF PdfView::pageViewportRect(int page) const
{
    const QRectF rect = pageRect(page);
    if (!rect.isValid())
        return {};
    return rect.translated(-horizontalScrollBar()->value(),
                           -verticalScrollBar()->value());
}

QPointF PdfView::pageToViewport(int page, const QPointF &pagePoint) const
{
    const QRectF rect = pageRect(page);
    if (!rect.isValid())
        return pagePoint;
    const QPointF local = toViewPoint(page, pagePoint);
    return QPointF(rect.left() + local.x() - horizontalScrollBar()->value(),
                   rect.top() + local.y() - verticalScrollBar()->value());
}

QPointF PdfView::viewportToPage(int page, const QPointF &viewportPoint) const
{
    const QRectF rect = pageRect(page);
    if (!rect.isValid())
        return viewportPoint;
    const QPointF content(viewportPoint.x() + horizontalScrollBar()->value(),
                          viewportPoint.y() + verticalScrollBar()->value());
    return toOrientedPoint(page, content - rect.topLeft());
}

qreal PdfView::zoomFactorForPage(int page) const
{
    if (page < 0 || page >= m_pageSizes.size())
        return m_zoom;
    const QRectF rect = pageRect(page);
    const QSizeF size = m_pageSizes.at(page);
    if (!rect.isValid() || size.width() <= 0)
        return m_zoom;
    return rect.width() / size.width();
}

void PdfView::relayout(bool preservePosition)
{
    const int anchorPage = m_currentPage;
    qreal anchorViewportTop = 0;
    if (preservePosition && !m_layout.pages.isEmpty()) {
        const QRectF oldRect = pageRect(anchorPage);
        if (oldRect.isValid())
            anchorViewportTop = oldRect.top() - verticalScrollBar()->value();
    }
    const qreal previousZoom = m_zoom;
    const int previousRotation = m_viewRotation;

    if (!m_document || m_pageSizes.isEmpty()) {
        m_layout = ViewLayout();
        updateScrollBars();
        viewport()->update();
        return;
    }

    const int reserved = style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 2;
    if (m_zoomMode == ZoomMode::FitWidth) {
        m_zoom = fitWidthZoom(m_pageSizes, m_viewRotation, viewport()->width(),
                              kPageMargin, reserved);
    } else if (m_zoomMode == ZoomMode::FitPage) {
        const int index = std::clamp(m_currentPage, 0, int(m_pageSizes.size()) - 1);
        m_zoom = fitPageZoom(m_pageSizes.at(index), m_viewRotation,
                             viewport()->size(), kPageMargin, reserved);
    }

    ViewLayoutOptions options;
    options.pageSizesPt = m_pageSizes;
    options.zoom = m_zoom;
    options.spacing = kPageSpacing;
    options.margin = kPageMargin;
    options.singlePage = m_pageMode == PageMode::SinglePage;
    options.currentPage = m_currentPage;
    options.viewport = viewport()->size();
    options.viewRotation = m_viewRotation;
    m_layout = computeViewLayout(options);

    updateScrollBars();
    if (preservePosition && !m_layout.pages.isEmpty()) {
        const QRectF newRect = pageRect(anchorPage);
        if (newRect.isValid()) {
            const int target = qRound(newRect.top() - anchorViewportTop);
            verticalScrollBar()->setValue(
                std::clamp(target, 0, verticalScrollBar()->maximum()));
        }
    }
    if (m_zoomMode != ZoomMode::Custom || !qFuzzyCompare(previousZoom, m_zoom) ||
        previousRotation != m_viewRotation)
        scheduleRendererReset();
    requestVisiblePages();
    viewport()->update();
    emit layoutChanged();
}

void PdfView::updateScrollBars()
{
    const int contentWidth = qCeil(m_layout.contentSize.width());
    const int contentHeight = qCeil(m_layout.contentSize.height());
    horizontalScrollBar()->setRange(
        0, std::max(0, contentWidth - viewport()->width()));
    horizontalScrollBar()->setPageStep(viewport()->width());
    verticalScrollBar()->setRange(
        0, std::max(0, contentHeight - viewport()->height()));
    verticalScrollBar()->setPageStep(viewport()->height());
}

QString PdfView::cacheKey(int page, const QSize &size) const
{
    return QStringLiteral("%1:%2:%3x%4")
        .arg(page)
        .arg(m_viewRotation)
        .arg(size.width())
        .arg(size.height());
}

void PdfView::requestVisiblePages()
{
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready ||
        m_layout.pages.isEmpty())
        return;
    const qreal dpr = devicePixelRatioF();
    const QRectF viewportContent(horizontalScrollBar()->value(),
                                 verticalScrollBar()->value(),
                                 viewport()->width(), viewport()->height());
    const QRectF preload = viewportContent.adjusted(0, -viewport()->height(),
                                                    0, viewport()->height());
    for (const ViewPageLayout &page : m_layout.pages) {
        if (!page.rect.intersects(preload))
            continue;
        QSize requested(qCeil(page.rect.width() * dpr),
                        qCeil(page.rect.height() * dpr));
        requested = requested.expandedTo(QSize(32, 32));
        if (requested.width() > kMaxRenderDimension ||
            requested.height() > kMaxRenderDimension) {
            requested.scale(kMaxRenderDimension, kMaxRenderDimension,
                            Qt::KeepAspectRatio);
        }
        const qint64 pixels = qint64(requested.width()) * requested.height();
        if (pixels > kMaxRenderPixels) {
            const qreal factor = std::sqrt(qreal(kMaxRenderPixels) / qreal(pixels));
            requested = QSize(std::max(32, int(requested.width() * factor)),
                              std::max(32, int(requested.height() * factor)));
        }
        const QString key = cacheKey(page.page, requested);
        if (m_cache.contains(key) || m_pending.contains(key))
            continue;
        QPdfDocumentRenderOptions options;
        options.setRotation(renderRotation(m_viewRotation));
        options.setRenderFlags(QPdfDocumentRenderOptions::RenderFlag::Annotations);
        m_pending.insert(key);
        const quint64 requestId = m_renderer->requestPage(page.page, requested, options);
        m_requestKeys.insert(requestId, key);
    }
}

void PdfView::trimCache()
{
    while (!m_cacheOrder.isEmpty() &&
           (m_cacheBytes > kCacheLimitBytes || m_cacheOrder.size() > kCacheLimitPages)) {
        const QString key = m_cacheOrder.takeFirst();
        if (m_cache.contains(key)) {
            m_cacheBytes -= m_cache.value(key).bytes;
            m_cache.remove(key);
        }
    }
}

int PdfView::pageAtViewport(const QPointF &position, QPointF *local) const
{
    if (m_layout.pages.isEmpty())
        return -1;
    const QPointF content = position + QPointF(horizontalScrollBar()->value(),
                                               verticalScrollBar()->value());
    for (const ViewPageLayout &page : m_layout.pages) {
        if (page.rect.contains(content)) {
            if (local)
                *local = content - page.rect.topLeft();
            return page.page;
        }
    }
    return -1;
}

QPointF PdfView::toOrientedPoint(int page, const QPointF &viewLocal) const
{
    if (page < 0 || page >= m_pageSizes.size())
        return viewLocal;
    const QPointF unscaled = viewLocal / m_zoom;
    const QTransform transform =
        viewRotationTransform(m_viewRotation, m_pageSizes.at(page));
    bool invertible = false;
    const QTransform inverse = transform.inverted(&invertible);
    return invertible ? inverse.map(unscaled) : unscaled;
}

QPointF PdfView::toViewPoint(int page, const QPointF &oriented) const
{
    if (page < 0 || page >= m_pageSizes.size())
        return oriented;
    const QTransform transform =
        viewRotationTransform(m_viewRotation, m_pageSizes.at(page));
    return transform.map(oriented) * m_zoom;
}

QRectF PdfView::pageRect(int page) const
{
    for (const ViewPageLayout &layout : m_layout.pages)
        if (layout.page == page)
            return layout.rect;
    return {};
}

QPointF PdfView::nearestTextPoint(int page, const QPointF &point) const
{
    if (!m_document)
        return point;
    const QPdfSelection text = m_document->getAllText(page);
    if (!text.isValid() || text.bounds().isEmpty())
        return point;
    QRectF best;
    qreal bestDistance = std::numeric_limits<qreal>::max();
    for (const QPolygonF &polygon : text.bounds()) {
        const QRectF rect = polygon.boundingRect();
        if (!rect.isValid())
            continue;
        if (rect.adjusted(-1, -1, 1, 1).contains(point))
            return point;
        const QPointF candidate(
            std::clamp(point.x(), rect.left() + 0.5, rect.right() - 0.5),
            point.y() >= rect.top() && point.y() <= rect.bottom()
                ? point.y()
                : rect.center().y());
        const qreal distance = QLineF(point, candidate).length();
        if (distance < bestDistance) {
            bestDistance = distance;
            best = rect;
            if (distance < 1)
                return candidate;
        }
    }
    if (!best.isValid())
        return point;
    return QPointF(std::clamp(point.x(), best.left() + 0.5, best.right() - 0.5),
                   point.y() >= best.top() && point.y() <= best.bottom()
                       ? point.y()
                       : best.center().y());
}

void PdfView::setCurrentPageFromScroll()
{
    if (!m_document || m_layout.pages.isEmpty())
        return;
    if (m_pageMode == PageMode::SinglePage)
        return;
    const QPoint center(viewport()->width() / 2, viewport()->height() / 2);
    const int page = pageAtViewport(center);
    if (page >= 0 && page != m_currentPage) {
        m_currentPage = page;
        emit pageChanged(page);
    }
}

void PdfView::paintEvent(QPaintEvent *event)
{
    QPainter painter(viewport());
    painter.fillRect(event->rect(), viewerBackground());
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    if (m_layout.pages.isEmpty()) {
        painter.setPen(QColor(220, 220, 220));
        painter.drawText(viewport()->rect(), Qt::AlignCenter,
                         tr("Open a PDF document to begin"));
        return;
    }

    const int scrollX = horizontalScrollBar()->value();
    const int scrollY = verticalScrollBar()->value();
    const QRectF visibleViewport(scrollX, scrollY, viewport()->width(),
                                 viewport()->height());

    for (const ViewPageLayout &page : m_layout.pages) {
        if (!page.rect.intersects(visibleViewport))
            continue;
        const QRectF target = page.rect.translated(-scrollX, -scrollY);
        drawPage(painter, page, target);
    }

    // Search highlights are drawn beneath the active text selection.
    if (m_searchModel && m_searchModel->count() > 0) {
        for (const ViewPageLayout &page : m_layout.pages) {
            if (!page.rect.intersects(visibleViewport))
                continue;
            const QRectF target = page.rect.translated(-scrollX, -scrollY);
            const QList<QPdfLink> results = m_searchModel->resultsOnPage(page.page);
            const QTransform transform =
                viewRotationTransform(m_viewRotation, page.sizePt);
            for (const QPdfLink &result : results) {
                for (const QRectF &rectangle : result.rectangles()) {
                    QPolygonF polygon;
                    polygon << rectangle.topLeft() << rectangle.topRight()
                            << rectangle.bottomRight() << rectangle.bottomLeft();
                    QPolygonF mapped = transform.map(polygon);
                    for (QPointF &point : mapped)
                        point = point * m_zoom + target.topLeft();
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(QColor(255, 214, 64, 110));
                    painter.drawPolygon(mapped);
                }
            }
        }
    }

    if (m_selection && m_selection->isValid() && m_selectionPage >= 0) {
        const QRectF rect = pageRect(m_selectionPage);
        if (rect.isValid() && rect.intersects(visibleViewport)) {
            const QRectF target = rect.translated(-scrollX, -scrollY);
            const QTransform transform = viewRotationTransform(
                m_viewRotation, m_pageSizes.at(m_selectionPage));
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(52, 120, 220, 100));
            for (const QPolygonF &polygon : m_selection->bounds()) {
                QPolygonF mapped = transform.map(polygon);
                for (QPointF &point : mapped)
                    point = point * m_zoom + target.topLeft();
                painter.drawPolygon(mapped);
            }
        }
    }

    requestVisiblePages();
}

void PdfView::drawPage(QPainter &painter, const ViewPageLayout &page,
                       const QRectF &target)
{
    painter.fillRect(target.translated(2, 2), QColor(0, 0, 0, 60));
    painter.fillRect(target, Qt::white);
    painter.setPen(pageBorderColor());
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(target.adjusted(-0.5, -0.5, 0.5, 0.5));

    const qreal dpr = devicePixelRatioF();
    QSize requested(qCeil(target.width() * dpr), qCeil(target.height() * dpr));
    const QString key = cacheKey(page.page, requested);
    CachedPage cached;
    if (m_cache.contains(key))
        cached = m_cache.value(key);

    if (!cached.image.isNull()) {
        painter.drawImage(target, cached.image);
        return;
    }

    painter.setPen(QColor(150, 150, 150));
    QFont font = painter.font();
    font.setPointSizeF(std::max(9.0, font.pointSizeF()));
    painter.setFont(font);
    painter.drawText(target, Qt::AlignCenter,
                     tr("Page %1").arg(m_document ? m_document->pageLabel(page.page)
                                                  : QString::number(page.page + 1)));
}

void PdfView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    relayout(true);
}

void PdfView::scrollContentsBy(int dx, int dy)
{
    QAbstractScrollArea::scrollContentsBy(dx, dy);
    emit layoutChanged();
    setCurrentPageFromScroll();
    viewport()->update();
}

void PdfView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_document) {
        QAbstractScrollArea::mousePressEvent(event);
        return;
    }
    QPointF local;
    const int page = pageAtViewport(event->position(), &local);
    if (page < 0) {
        clearSelection();
        return;
    }
    setFocus(Qt::MouseFocusReason);
    const QPointF oriented = toOrientedPoint(page, local);
    m_dragging = true;
    m_dragMoved = false;
    m_pressPosition = event->position().toPoint();
    m_selectionPage = page;
    m_selectionStart = nearestTextPoint(page, oriented);
    m_selection.reset();
    emitSelectionChanged();
    viewport()->update();
}

void PdfView::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragging || m_selectionPage < 0 || !m_document) {
        QAbstractScrollArea::mouseMoveEvent(event);
        return;
    }
    if ((event->position().toPoint() - m_pressPosition).manhattanLength() > 3 &&
        !m_dragMoved) {
        m_dragMoved = true;
    }
    if (!m_dragMoved)
        return;

    // Edge autoscroll keeps selection usable beyond the visible area.
    if (event->position().y() < 24)
        verticalScrollBar()->setValue(verticalScrollBar()->value() - 24);
    else if (event->position().y() > viewport()->height() - 24)
        verticalScrollBar()->setValue(verticalScrollBar()->value() + 24);

    const QRectF rect = pageRect(m_selectionPage);
    if (!rect.isValid())
        return;
    QPointF content = event->position() + QPointF(horizontalScrollBar()->value(),
                                                  verticalScrollBar()->value());
    QPointF local(std::clamp(content.x() - rect.left(), 0.0, rect.width()),
                  std::clamp(content.y() - rect.top(), 0.0, rect.height()));
    const QPointF oriented = toOrientedPoint(m_selectionPage, local);
    const QPointF end = nearestTextPoint(m_selectionPage, oriented);
    QPdfSelection selection =
        m_document->getSelection(m_selectionPage, m_selectionStart, end);
    if (!selection.isValid() || selection.text().trimmed().isEmpty()) {
        selection = m_document->getSelection(m_selectionPage, end, m_selectionStart);
    }
    if (selection.isValid() && !selection.text().trimmed().isEmpty()) {
        m_selection = selection;
        emitSelectionChanged();
    }
    viewport()->update();
}

void PdfView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_dragging) {
        QAbstractScrollArea::mouseReleaseEvent(event);
        return;
    }
    m_dragging = false;
    if (!m_dragMoved) {
        handleClick(event->position());
        clearSelection();
    }
    viewport()->update();
}

void PdfView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_document) {
        QAbstractScrollArea::mouseDoubleClickEvent(event);
        return;
    }
    QPointF local;
    const int page = pageAtViewport(event->position(), &local);
    if (page < 0)
        return;
    const QPointF oriented = toOrientedPoint(page, local);
    const QPdfSelection text = m_document->getAllText(page);
    QRectF best;
    qreal bestDistance = std::numeric_limits<qreal>::max();
    for (const QPolygonF &polygon : text.bounds()) {
        const QRectF rect = polygon.boundingRect();
        if (!rect.isValid())
            continue;
        const qreal distance = QLineF(oriented, rect.center()).length();
        if (rect.adjusted(-1, -1, 1, 1).contains(oriented) || distance < bestDistance) {
            best = rect;
            bestDistance = distance;
        }
    }
    if (best.isValid()) {
        QPdfSelection selection = m_document->getSelection(
            page, QPointF(best.left() + 0.5, best.center().y()),
            QPointF(best.right() - 0.5, best.center().y()));
        if (selection.isValid() && !selection.text().trimmed().isEmpty()) {
            m_selection = selection;
            m_selectionPage = page;
            emitSelectionChanged();
            viewport()->update();
        }
    }
}

void PdfView::handleClick(const QPointF &position)
{
    if (!m_linkModel)
        return;
    QPointF local;
    const int page = pageAtViewport(position, &local);
    if (page < 0)
        return;
    m_linkModel->setPage(page);
    const QPointF oriented = toOrientedPoint(page, local);
    const QPdfLink link = m_linkModel->linkAt(oriented);
    if (!link.isValid())
        return;
    if (link.url().isValid())
        emit externalLinkActivated(link.url());
    else if (link.page() >= 0)
        emit internalLinkActivated(link.page(), link.location());
}

void PdfView::keyPressEvent(QKeyEvent *event)
{
    if (event->matches(QKeySequence::Copy)) {
        copySelection();
        return;
    }
    if (event->key() == Qt::Key_Escape) {
        clearSelection();
        return;
    }
    if (event->key() == Qt::Key_Space || event->key() == Qt::Key_PageDown) {
        verticalScrollBar()->setValue(verticalScrollBar()->value() +
                                      int(viewport()->height() * 0.9));
        return;
    }
    if (event->key() == Qt::Key_PageUp) {
        verticalScrollBar()->setValue(verticalScrollBar()->value() -
                                      int(viewport()->height() * 0.9));
        return;
    }
    if (event->key() == Qt::Key_Home && event->modifiers() & Qt::ControlModifier) {
        goToPage(0);
        return;
    }
    if (event->key() == Qt::Key_End && event->modifiers() & Qt::ControlModifier) {
        goToPage(int(m_pageSizes.size()) - 1);
        return;
    }
    if (event->key() == Qt::Key_Plus || event->key() == Qt::Key_Equal) {
        zoomIn();
        return;
    }
    if (event->key() == Qt::Key_Minus) {
        zoomOut();
        return;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

void PdfView::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() & Qt::ControlModifier) {
        if (event->angleDelta().y() > 0)
            zoomIn();
        else if (event->angleDelta().y() < 0)
            zoomOut();
        event->accept();
        return;
    }
    QAbstractScrollArea::wheelEvent(event);
}

bool PdfView::hasPageImage(int page) const
{
    return !pageImage(page).isNull();
}

QImage PdfView::pageImage(int page) const
{
    const QString prefix = QStringLiteral("%1:").arg(page);
    for (auto it = m_cache.constBegin(); it != m_cache.constEnd(); ++it) {
        if (it.key().startsWith(prefix) && !it.value().image.isNull())
            return it.value().image;
    }
    return {};
}

bool PdfView::hasSelection() const
{
    return m_selection && m_selection->isValid() && !m_selection->text().isEmpty();
}

QString PdfView::selectedText() const
{
    return hasSelection() ? m_selection->text() : QString();
}

void PdfView::copySelection()
{
    if (hasSelection())
        QGuiApplication::clipboard()->setText(m_selection->text());
}

void PdfView::clearSelection()
{
    const bool changed = hasSelection();
    m_selection.reset();
    m_selectionPage = -1;
    if (changed)
        emitSelectionChanged();
    viewport()->update();
}

void PdfView::emitSelectionChanged()
{
    emit selectionChanged(hasSelection());
}

int PdfView::searchResultCount() const
{
    return m_searchModel ? m_searchModel->count() : 0;
}

void PdfView::setCurrentSearchResult(int index)
{
    navigateToSearchResult(index);
}

void PdfView::resetSearchState()
{
    m_searchResultIndex = -1;
    viewport()->update();
}

void PdfView::nextSearchResult()
{
    if (!m_searchModel || m_searchModel->count() == 0)
        return;
    const int next = m_searchResultIndex < 0
                         ? 0
                         : (m_searchResultIndex + 1) % m_searchModel->count();
    navigateToSearchResult(next);
}

void PdfView::previousSearchResult()
{
    if (!m_searchModel || m_searchModel->count() == 0)
        return;
    const int previous = m_searchResultIndex <= 0
                             ? m_searchModel->count() - 1
                             : m_searchResultIndex - 1;
    navigateToSearchResult(previous);
}

void PdfView::navigateToSearchResult(int index)
{
    if (!m_searchModel || m_searchModel->count() == 0)
        return;
    index = ((index % m_searchModel->count()) + m_searchModel->count()) %
            m_searchModel->count();
    const QPdfLink result = m_searchModel->resultAtIndex(index);
    if (!result.isValid())
        return;
    m_searchResultIndex = index;
    goToLocation(result.page(), result.location());
    viewport()->update();
}

void PdfView::scheduleRendererReset()
{
    m_rendererResetTimer.start();
}

void PdfView::resetRendererNow()
{
    if (!m_renderer)
        return;
    m_renderer->setDocument(nullptr);
    m_pending.clear();
    m_requestKeys.clear();
    if (m_document)
        m_renderer->setDocument(m_document);
    requestVisiblePages();
    viewport()->update();
}

}  // namespace df
