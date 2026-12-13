#include "editor/EditorOverlay.h"

#include <QApplication>
#include <QEvent>
#include <QFontMetricsF>
#include <QEventLoop>
#include <QImage>
#include <QKeyEvent>
#include <QLineF>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTransform>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include "app/Theme.h"
#include "editor/EditorText.h"
#include "pdf/PdfView.h"

namespace df {
namespace {

constexpr qreal kHandleSize = 7.0;
constexpr qreal kRotateOffset = 26.0;
constexpr qreal kRulerSize = 22.0;

qreal unitFactor(EditorOverlay::Unit unit)
{
    switch (unit) {
    case EditorOverlay::Unit::Millimeters:
        return 72.0 / 25.4;
    case EditorOverlay::Unit::Centimeters:
        return 72.0 / 2.54;
    case EditorOverlay::Unit::Inches:
        return 72.0;
    case EditorOverlay::Unit::Points:
    default:
        return 1.0;
    }
}

qreal niceUnitStep(EditorOverlay::Unit unit)
{
    switch (unit) {
    case EditorOverlay::Unit::Millimeters:
        return 10.0;
    case EditorOverlay::Unit::Centimeters:
        return 1.0;
    case EditorOverlay::Unit::Inches:
        return 0.5;
    case EditorOverlay::Unit::Points:
    default:
        return 50.0;
    }
}

QPointF rotatePoint(const QPointF &point, const QPointF &center, qreal degrees)
{
    if (qFuzzyIsNull(degrees))
        return point;
    const qreal radians = degrees * M_PI / 180.0;
    const qreal cosine = std::cos(radians);
    const qreal sine = std::sin(radians);
    const qreal dx = point.x() - center.x();
    const qreal dy = point.y() - center.y();
    return QPointF(center.x() + dx * cosine - dy * sine,
                   center.y() + dx * sine + dy * cosine);
}

QColor withOpacity(QColor color, qreal opacity)
{
    color.setAlphaF(std::clamp(color.alphaF() * opacity, 0.0, 1.0));
    return color;
}

}  // namespace

EditorOverlay::EditorOverlay(PdfView *viewer, QWidget *parent)
    : QWidget(parent), m_viewer(viewer)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_TranslucentBackground);
    if (m_viewer) {
        m_viewer->viewport()->installEventFilter(this);
        connect(m_viewer, &PdfView::layoutChanged, this,
                &EditorOverlay::refreshGeometry);
        connect(m_viewer->horizontalScrollBar(), &QScrollBar::valueChanged, this,
                [this] { refresh(); });
        connect(m_viewer->verticalScrollBar(), &QScrollBar::valueChanged, this,
                [this] { refresh(); });
        refreshGeometry();
    }
    hide();
}

void EditorOverlay::setShowRulers(bool show)
{
    m_showRulers = show;
    update();
}

void EditorOverlay::setShowGrid(bool show)
{
    m_showGrid = show;
    update();
}

void EditorOverlay::setGridSize(qreal points)
{
    m_gridSize = std::clamp(points, 2.0, 200.0);
    update();
}

void EditorOverlay::setSnapToGrid(bool snap)
{
    m_snapGrid = snap;
    update();
}

void EditorOverlay::setSnapToObjects(bool snap)
{
    m_snapObjects = snap;
    update();
}

void EditorOverlay::setUnit(Unit unit)
{
    m_unit = unit;
    update();
}

void EditorOverlay::addGuide(const QLineF &guide)
{
    if (qFuzzyCompare(guide.x1(), guide.x2()))
        m_guides.append(QLineF(guide.x1(), 0, guide.x1(), 1));
    else
        m_guides.append(QLineF(0, guide.y1(), 1, guide.y1()));
    update();
}

void EditorOverlay::clearGuides()
{
    m_guides.clear();
    update();
}

QString EditorOverlay::unitLabel(Unit unit)
{
    switch (unit) {
    case Unit::Millimeters:
        return QStringLiteral("mm");
    case Unit::Centimeters:
        return QStringLiteral("cm");
    case Unit::Inches:
        return QStringLiteral("in");
    case Unit::Points:
    default:
        return QStringLiteral("pt");
    }
}

qreal EditorOverlay::pointsForUnit(qreal value, Unit unit)
{
    return value * unitFactor(unit);
}

QPointF EditorOverlay::snapCandidates(QPointF point, qreal thresholdX,
                                      qreal thresholdY) const
{
    m_activeSnapLines.clear();
    if (!m_viewer || !m_document)
        return point;
    const int page = activePage();
    const QRectF pageRect = m_viewer->pageViewportRect(page);
    if (!pageRect.isValid())
        return point;
    const QPointF bottomRight = pagePoint(pageRect.bottomRight());
    const qreal width = bottomRight.x();
    const qreal height = bottomRight.y();
    QList<qreal> xs{0.0, width / 2.0, width};
    QList<qreal> ys{0.0, height / 2.0, height};
    if (m_snapGrid && m_gridSize > 0) {
        xs.append(std::round(point.x() / m_gridSize) * m_gridSize);
        ys.append(std::round(point.y() / m_gridSize) * m_gridSize);
    }
    for (const QLineF &guide : m_guides) {
        if (qFuzzyCompare(guide.x1(), guide.x2()))
            xs.append(guide.x1());
        else
            ys.append(guide.y1());
    }
    if (m_snapObjects) {
        for (const EditorObject &object : m_document->objects()) {
            if (object.page != page || !object.visible ||
                m_document->selection().contains(object.id))
                continue;
            const QRectF rect = object.bounds();
            xs.append(rect.left());
            xs.append(rect.center().x());
            xs.append(rect.right());
            ys.append(rect.top());
            ys.append(rect.center().y());
            ys.append(rect.bottom());
        }
    }
    qreal bestX = point.x();
    qreal bestDistX = thresholdX;
    for (qreal x : xs) {
        const qreal distance = std::abs(point.x() - x);
        if (distance < bestDistX) {
            bestDistX = distance;
            bestX = x;
        }
    }
    qreal bestY = point.y();
    qreal bestDistY = thresholdY;
    for (qreal y : ys) {
        const qreal distance = std::abs(point.y() - y);
        if (distance < bestDistY) {
            bestDistY = distance;
            bestY = y;
        }
    }
    if (bestX != point.x())
        m_activeSnapLines.append(QLineF(bestX, 0, bestX, 1));
    if (bestY != point.y())
        m_activeSnapLines.append(QLineF(0, bestY, 1, bestY));
    return QPointF(bestX, bestY);
}

QPointF EditorOverlay::snapPagePoint(const QPointF &point) const
{
    if (!m_viewer || !m_document ||
        (QApplication::keyboardModifiers() & Qt::ControlModifier))
        return point;
    const QRectF pageRect = m_viewer->pageViewportRect(activePage());
    if (!pageRect.isValid())
        return point;
    const QPointF bottomRight = pagePoint(pageRect.bottomRight());
    const qreal thresholdX = 6.0 * std::max(0.1, bottomRight.x()) /
                             std::max(1.0, pageRect.width());
    const qreal thresholdY = 6.0 * std::max(0.1, bottomRight.y()) /
                             std::max(1.0, pageRect.height());
    return snapCandidates(point, thresholdX, thresholdY);
}

void EditorOverlay::setDocument(EditorDocument *document)
{
    if (m_document)
        disconnect(m_document, nullptr, this, nullptr);
    m_document = document;
    if (m_document) {
        connect(m_document, &EditorDocument::changed, this,
                [this] { refresh(); });
        connect(m_document, &EditorDocument::selectionChanged, this,
                [this] { update(); emit selectionChanged(); });
    }
    refresh();
}

void EditorOverlay::setTool(Tool tool)
{
    if (m_tool == tool)
        return;
    m_tool = tool;
    m_drag = DragMode::None;
    finishInlineText(false);
    updateCursor(mapFromGlobal(QCursor::pos()));
    emit toolChanged(tool);
}

void EditorOverlay::setActivePage(int page)
{
    if (!m_document)
        return;
    if (m_document->activePage() != page)
        m_document->setActivePage(page);
    finishInlineText(false);
    update();
}

int EditorOverlay::activePage() const
{
    return m_document ? m_document->activePage() : 0;
}

void EditorOverlay::setNativeTextMode(bool enabled)
{
    if (m_nativeTextMode == enabled)
        return;
    m_nativeTextMode = enabled;
    finishInlineText(false);
    setTool(Tool::Select);
    clearFocus();
    update();
}

void EditorOverlay::setNativeRuns(const QList<NativeTextRun> &runs)
{
    m_nativeRuns = runs;
    update();
}

void EditorOverlay::refreshGeometry()
{
    if (!m_viewer)
        return;
    if (geometry() != m_viewer->viewport()->rect())
        setGeometry(m_viewer->viewport()->rect());
    update();
}

void EditorOverlay::refresh()
{
    refreshGeometry();
}

QPointF EditorOverlay::viewPoint(const QPointF &pagePoint) const
{
    if (!m_viewer || !m_document)
        return pagePoint;
    return m_viewer->pageToViewport(activePage(), pagePoint);
}

QPointF EditorOverlay::pagePoint(const QPointF &viewportPoint) const
{
    if (!m_viewer || !m_document)
        return viewportPoint;
    return m_viewer->viewportToPage(activePage(), viewportPoint);
}

QPolygonF EditorOverlay::objectPolygon(const EditorObject &object) const
{
    QPolygonF polygon(object.rect);
    if (!qFuzzyIsNull(object.rotation))
        polygon = object.rotationTransform().map(polygon);
    return polygon;
}

QPolygonF EditorOverlay::mappedPolygon(int page, const QPolygonF &polygon) const
{
    QPolygonF result;
    if (!m_viewer)
        return polygon;
    for (const QPointF &point : polygon)
        result.append(m_viewer->pageToViewport(page, point));
    return result;
}

QRectF EditorOverlay::objectViewBounds(int page, const EditorObject &object) const
{
    return mappedPolygon(page, objectPolygon(object))
        .boundingRect()
        .adjusted(-1, -1, 1, 1);
}

void EditorOverlay::paintEvent(QPaintEvent *)
{
    if (!m_document || !m_viewer)
        return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const int page = activePage();
    const QRectF pageRect = m_viewer->pageViewportRect(page);
    if (!pageRect.isValid())
        return;

    painter.save();
    painter.setClipRect(pageRect);
    for (const EditorObject &object : m_document->objects()) {
        if (object.page != page || !object.visible)
            continue;
        paintObject(painter, page, object, pageRect);
    }
    painter.restore();

    paintEditorAids(painter, page, pageRect);
    if (m_showRulers)
        paintRulers(painter, page, pageRect);

    if (m_nativeTextMode) {
        paintNativeText(painter, page);
        return;
    }
    paintSelection(painter, page);
    if (m_drag == DragMode::Marquee && m_marquee.isValid()) {
        painter.setPen(QPen(tokens().accent, 1, Qt::DashLine));
        painter.setBrush(withOpacity(tokens().accent, 0.12));
        painter.drawRect(m_marquee);
    }
}

void EditorOverlay::paintEditorAids(QPainter &painter, int page,
                                     const QRectF &pageRect) const
{
    if (!m_viewer)
        return;
    const QPointF pageBottomRight = pagePoint(pageRect.bottomRight());
    painter.save();
    painter.setClipRect(pageRect);
    if (m_showGrid && m_gridSize >= 2.0) {
        painter.setPen(QPen(withOpacity(tokens().border, 0.45), 1));
        for (qreal x = m_gridSize; x < pageBottomRight.x(); x += m_gridSize) {
            const QPointF top = m_viewer->pageToViewport(page, QPointF(x, 0));
            const QPointF bottom = m_viewer->pageToViewport(
                page, QPointF(x, pageBottomRight.y()));
            painter.drawLine(top, bottom);
        }
        for (qreal y = m_gridSize; y < pageBottomRight.y(); y += m_gridSize) {
            const QPointF left = m_viewer->pageToViewport(page, QPointF(0, y));
            const QPointF right = m_viewer->pageToViewport(
                page, QPointF(pageBottomRight.x(), y));
            painter.drawLine(left, right);
        }
    }
    painter.setPen(QPen(tokens().accent, 1, Qt::DashLine));
    for (const QLineF &guide : m_guides) {
        QPointF from;
        QPointF to;
        if (qFuzzyCompare(guide.x1(), guide.x2())) {
            from = m_viewer->pageToViewport(page, QPointF(guide.x1(), 0));
            to = m_viewer->pageToViewport(page,
                                          QPointF(guide.x1(), pageBottomRight.y()));
        } else {
            from = m_viewer->pageToViewport(page, QPointF(0, guide.y1()));
            to = m_viewer->pageToViewport(
                page, QPointF(pageBottomRight.x(), guide.y1()));
        }
        painter.drawLine(from, to);
    }
    painter.setPen(QPen(tokens().accent, 1, Qt::DotLine));
    for (const QLineF &line : m_activeSnapLines) {
        if (qFuzzyCompare(line.x1(), line.x2())) {
            painter.drawLine(
                m_viewer->pageToViewport(page, QPointF(line.x1(), 0)),
                m_viewer->pageToViewport(page,
                                         QPointF(line.x1(), pageBottomRight.y())));
        } else {
            painter.drawLine(
                m_viewer->pageToViewport(page, QPointF(0, line.y1())),
                m_viewer->pageToViewport(
                    page, QPointF(pageBottomRight.x(), line.y1())));
        }
    }
    painter.restore();
}

void EditorOverlay::paintRulers(QPainter &painter, int page,
                                const QRectF &pageRect) const
{
    if (!m_viewer)
        return;
    painter.save();
    painter.fillRect(QRectF(0, 0, width(), kRulerSize), tokens().panel);
    painter.fillRect(QRectF(0, 0, kRulerSize, height()), tokens().panel);
    painter.setPen(QPen(tokens().border, 1));
    painter.drawLine(QPointF(0, kRulerSize), QPointF(width(), kRulerSize));
    painter.drawLine(QPointF(kRulerSize, 0), QPointF(kRulerSize, height()));
    QFont font = painter.font();
    font.setPointSizeF(7.0);
    painter.setFont(font);
    const QPointF bottomRight = pagePoint(pageRect.bottomRight());
    const qreal factor = unitFactor(m_unit);
    const qreal step = niceUnitStep(m_unit) * factor;
    painter.setPen(tokens().textMuted);
    for (qreal x = 0; x <= bottomRight.x() + 0.1; x += step) {
        const qreal viewX = m_viewer->pageToViewport(page, QPointF(x, 0)).x();
        if (viewX < kRulerSize)
            continue;
        painter.drawLine(QPointF(viewX, kRulerSize - 5),
                         QPointF(viewX, kRulerSize));
        painter.drawText(QPointF(viewX + 2, kRulerSize - 7),
                         QString::number(x / factor, 'g', 3));
    }
    for (qreal y = 0; y <= bottomRight.y() + 0.1; y += step) {
        const qreal viewY = m_viewer->pageToViewport(page, QPointF(0, y)).y();
        if (viewY < kRulerSize)
            continue;
        painter.drawLine(QPointF(kRulerSize - 5, viewY),
                         QPointF(kRulerSize, viewY));
        painter.drawText(QPointF(2, viewY - 2),
                         QString::number(y / factor, 'g', 3));
    }
    painter.restore();
}

void EditorOverlay::paintObject(QPainter &painter, int page,
                                const EditorObject &object,
                                const QRectF &) const
{
    painter.save();
    painter.setOpacity(std::clamp(object.opacity, 0.0, 1.0));
    const QPainter::RenderHints hints = painter.renderHints();

    switch (object.type) {
    case EditorObjectType::Text:
    case EditorObjectType::Stamp:
        paintObjectText(painter, page, object);
        break;
    case EditorObjectType::Image: {
        QPixmap pixmap = m_imageCache.value(object.imagePath);
        if (pixmap.isNull() && !object.imagePath.isEmpty()) {
            pixmap = QPixmap(object.imagePath);
            if (!pixmap.isNull())
                m_imageCache.insert(object.imagePath, pixmap);
        }
        if (!pixmap.isNull()) {
            const QPolygonF quad = mappedPolygon(page, objectPolygon(object));
            if (quad.size() == 4) {
                QTransform transform;
                QTransform::quadToQuad(
                    QPolygonF(QRectF(0, 0, pixmap.width(), pixmap.height())), quad,
                    transform);
                painter.save();
                painter.setTransform(transform, true);
                painter.drawPixmap(0, 0, pixmap);
                painter.restore();
            }
        } else {
            const QPolygonF quad = mappedPolygon(page, objectPolygon(object));
            painter.setPen(QPen(tokens().textMuted, 1, Qt::DashLine));
            painter.setBrush(tokens().surfaceRaised);
            painter.drawPolygon(quad);
            painter.drawText(quad.boundingRect(), Qt::AlignCenter,
                             tr("Missing image"));
        }
        break;
    }
    case EditorObjectType::Rectangle:
    case EditorObjectType::Highlight: {
        QPolygonF polygon = objectPolygon(object);
        if (qFuzzyIsNull(object.rotation))
            polygon = QPolygonF(object.rect);
        painter.setBrush(withOpacity(object.fill, 1.0));
        painter.setPen(object.borderWidth > 0
                           ? QPen(withOpacity(object.border, 1.0),
                                  object.borderWidth * m_viewer->zoomFactorForPage(page))
                           : QPen(Qt::NoPen));
        painter.drawPolygon(mappedPolygon(page, polygon));
        break;
    }
    case EditorObjectType::Ellipse: {
        QPolygonF polygon;
        const QPointF center = object.rect.center();
        for (int index = 0; index < 64; ++index) {
            const qreal angle = 2.0 * M_PI * index / 64.0;
            QPointF point(object.rect.center().x() +
                              object.rect.width() / 2.0 * std::cos(angle),
                          object.rect.center().y() +
                              object.rect.height() / 2.0 * std::sin(angle));
            point = rotatePoint(point, center, object.rotation);
            polygon.append(point);
        }
        painter.setBrush(withOpacity(object.fill, 1.0));
        painter.setPen(object.borderWidth > 0
                           ? QPen(withOpacity(object.border, 1.0),
                                  object.borderWidth * m_viewer->zoomFactorForPage(page))
                           : QPen(Qt::NoPen));
        painter.drawPolygon(mappedPolygon(page, polygon));
        break;
    }
    case EditorObjectType::Line:
    case EditorObjectType::Ink:
    case EditorObjectType::Signature: {
        QPolygonF polygon;
        const QPointF center = object.rect.center();
        for (QPointF point : object.points)
            polygon.append(rotatePoint(point, center, object.rotation));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(withOpacity(object.border.isValid() ? object.border
                                                               : object.color,
                                       1.0),
                            std::max(1.0, object.borderWidth *
                                              m_viewer->zoomFactorForPage(page)),
                            Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(mappedPolygon(page, polygon));
        break;
    }
    }
    painter.setRenderHints(hints);
    painter.restore();
}

void EditorOverlay::paintObjectText(QPainter &painter, int page,
                                    const EditorObject &object) const
{
    if (object.fill.alpha() > 0 || (object.border.alpha() > 0 && object.borderWidth > 0)) {
        const QPolygonF polygon = mappedPolygon(page, objectPolygon(object));
        if (object.fill.alpha() > 0) {
            painter.setBrush(withOpacity(object.fill, 1.0));
            painter.setPen(Qt::NoPen);
            painter.drawPolygon(polygon);
        }
        if (object.border.alpha() > 0 && object.borderWidth > 0) {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(withOpacity(object.border, 1.0),
                                object.borderWidth * m_viewer->zoomFactorForPage(page)));
            painter.drawPolygon(polygon);
        }
    }
    const qreal zoom = m_viewer->zoomFactorForPage(page);
    QFont font = editorFont(object);
    font.setPointSizeF(std::max(1.0, object.pointSize * zoom * 0.75));
    painter.setFont(font);
    const QPointF center = object.rect.center();
    const QList<EditorTextLine> lines = layoutEditorText(object);
    for (const EditorTextLine &line : lines) {
        for (const EditorTextWord &word : line.words) {
            QPointF start = object.rect.topLeft() +
                            QPointF(line.x + word.x, line.baseline);
            start = rotatePoint(start, center, object.rotation);
            QPointF direction = object.rect.topLeft() +
                                QPointF(line.x + word.x + 1.0, line.baseline);
            direction = rotatePoint(direction, center, object.rotation);
            const QPointF viewStart = m_viewer->pageToViewport(page, start);
            const QPointF viewDirection = m_viewer->pageToViewport(page, direction);
            const qreal angle = std::atan2(viewDirection.y() - viewStart.y(),
                                           viewDirection.x() - viewStart.x()) *
                                180.0 / M_PI;
            painter.save();
            painter.translate(viewStart);
            painter.rotate(angle);
            painter.setPen(object.color);
            painter.drawText(QPointF(0, 0), word.text);
            if (object.underline || object.strikeout) {
                const qreal width =
                    QFontMetricsF(painter.font()).horizontalAdvance(word.text);
                if (object.underline)
                    painter.drawLine(QPointF(0, object.pointSize * zoom * 0.1),
                                     QPointF(width, object.pointSize * zoom * 0.1));
                if (object.strikeout)
                    painter.drawLine(
                        QPointF(0, -object.pointSize * zoom * 0.3),
                        QPointF(width, -object.pointSize * zoom * 0.3));
            }
            painter.restore();
        }
    }
}

QList<QPointF> EditorOverlay::handlePoints(const EditorObject &object) const
{
    const QPolygonF polygon =
        mappedPolygon(activePage(), objectPolygon(object));
    const QRectF bounds = polygon.boundingRect();
    QList<QPointF> points;
    points << polygon.at(0) << polygon.at(1) << polygon.at(2) << polygon.at(3);
    points << QPointF(bounds.center().x(), bounds.top())
           << QPointF(bounds.right(), bounds.center().y())
           << QPointF(bounds.center().x(), bounds.bottom())
           << QPointF(bounds.left(), bounds.center().y());
    points << QPointF(bounds.center().x(), bounds.top() - kRotateOffset);
    return points;
}

int EditorOverlay::handleAt(const QPointF &position,
                            const EditorObject &object) const
{
    const QList<QPointF> points = handlePoints(object);
    for (int index = 0; index < points.size(); ++index) {
        if (QLineF(position, points.at(index)).length() <= kHandleSize + 2)
            return index;
    }
    return -1;
}

void EditorOverlay::paintSelection(QPainter &painter, int page) const
{
    if (!m_document)
        return;
    const QColor accent = tokens().accent;
    if (m_document->selection().size() > 1) {
        QPolygonF unionPolygon;
        for (const EditorObject &object : m_document->objects()) {
            if (object.page != page || !m_document->selection().contains(object.id))
                continue;
            unionPolygon.append(mappedPolygon(page, objectPolygon(object)));
        }
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(accent, 1, Qt::DashLine));
        painter.drawPolygon(unionPolygon.boundingRect().adjusted(-3, -3, 3, 3));
    }

    const EditorObject *single = nullptr;
    if (m_document->selection().size() == 1) {
        const QString id = *m_document->selection().constBegin();
        single = m_document->object(id);
        if (single && single->page != page)
            single = nullptr;
    }

    for (const EditorObject &object : m_document->objects()) {
        if (object.page != page || !m_document->selection().contains(object.id))
            continue;
        const QPolygonF polygon = mappedPolygon(page, objectPolygon(object));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(accent, 1.2, Qt::DashLine));
        painter.drawPolygon(polygon);
        if (single && single->id == object.id) {
            const QList<QPointF> points = handlePoints(object);
            painter.setPen(QPen(accent, 1));
            painter.setBrush(tokens().surface);
            for (int index = 0; index < points.size(); ++index) {
                if (index == 8) {
                    painter.drawEllipse(points.at(index), 4, 4);
                    painter.drawLine(
                        QPointF(points.at(4).x(), points.at(4).y()),
                        points.at(index));
                } else {
                    painter.drawRect(QRectF(points.at(index).x() - 3,
                                            points.at(index).y() - 3, 6, 6));
                }
            }
        }
    }
}

void EditorOverlay::paintNativeText(QPainter &painter, int page) const
{
    const QColor accent = tokens().accent;
    for (const NativeTextRun &run : m_nativeRuns) {
        if (run.page != page)
            continue;
        const QPointF topLeft = m_viewer->pageToViewport(page, run.rect.topLeft());
        const QPointF bottomRight =
            m_viewer->pageToViewport(page, run.rect.bottomRight());
        const QRectF box(topLeft, bottomRight);
        const TextReplacement *replacement = nullptr;
        if (m_document) {
            for (const TextReplacement &candidate : m_document->replacements()) {
                if (candidate.page == page &&
                    candidate.instruction == run.instruction) {
                    replacement = &candidate;
                    break;
                }
            }
        }
        if (replacement) {
            painter.setPen(QPen(accent, 1));
            painter.setBrush(tokens().surface);
            painter.drawRect(box.adjusted(-2, -2, 2, 2));
            QFont font = painter.font();
            font.setPointSizeF(std::max(2.0, run.size * 0.75 *
                                                  m_viewer->zoomFactorForPage(page)));
            painter.setFont(font);
            painter.setPen(tokens().text);
            painter.drawText(box.adjusted(2, 0, -2, 0),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             replacement->newText);
        } else {
            painter.setBrush(run.editable
                                 ? withOpacity(accent, 0.10)
                                 : QColor(120, 120, 120, 24));
            painter.setPen(QPen(run.editable ? accent : QColor(120, 120, 120),
                                1, Qt::DashLine));
            painter.drawRect(box);
        }
    }
}

EditorObject *EditorOverlay::selectedSingle()
{
    if (!m_document || m_document->selection().size() != 1)
        return nullptr;
    return m_document->object(*m_document->selection().constBegin());
}

const NativeTextRun *EditorOverlay::nativeRunAt(
    const QPointF &viewportPoint) const
{
    if (!m_document)
        return nullptr;
    const QPointF point = pagePoint(viewportPoint);
    for (auto it = m_nativeRuns.crbegin(); it != m_nativeRuns.crend(); ++it) {
        if (it->page == activePage() && it->rect.contains(point))
            return &*it;
    }
    return nullptr;
}

void EditorOverlay::mousePressEvent(QMouseEvent *event)
{
    if (!m_document || !m_viewer)
        return;
    setFocus(Qt::MouseFocusReason);
    m_dragStart = pagePoint(event->position());
    m_lastPoint = m_dragStart;
    m_dragMoved = false;
    m_snapshots.clear();
    m_resizeHandle = -1;

    if (m_nativeTextMode) {
        if (event->button() == Qt::LeftButton) {
            const NativeTextRun *run = nativeRunAt(event->position());
            if (run && run->editable && event->type() == QEvent::MouseButtonDblClick)
                beginInlineText(*run);
        }
        return;
    }

    if (event->button() != Qt::LeftButton)
        return;

    if (m_showRulers &&
        (event->position().y() < kRulerSize ||
         event->position().x() < kRulerSize)) {
        m_drag = DragMode::Guide;
        m_dragGuideVertical = event->position().y() < kRulerSize;
        m_dragGuideValue = m_dragGuideVertical ? pagePoint(event->position()).x()
                                               : pagePoint(event->position()).y();
        update();
        return;
    }

    if (m_tool == Tool::Ink) {
        m_drag = DragMode::Ink;
        m_inkPoints = QPolygonF{m_dragStart};
        return;
    }
    if (m_tool != Tool::Select) {
        m_drag = DragMode::Create;
        m_dragStart = snapPagePoint(m_dragStart);
        return;
    }

    EditorObject *single = selectedSingle();
    if (single) {
        const int handle = handleAt(event->position(), *single);
        if (handle == 8) {
            m_drag = DragMode::Rotate;
            m_angleObjectId = single->id;
            m_angleInitial = single->rotation;
            const QPointF center = single->rect.center();
            m_angleStart = std::atan2(m_dragStart.y() - center.y(),
                                      m_dragStart.x() - center.x()) *
                           180.0 / M_PI;
            m_document->beginChange();
            return;
        }
        if (handle >= 0 && handle < 8 &&
            qFuzzyIsNull(single->rotation)) {
            m_drag = DragMode::Resize;
            m_resizeHandle = handle;
            m_snapshots.append(
                {single->id, single->rect, single->points, single->rotation});
            m_document->beginChange();
            return;
        }
    }

    int hitIndex = m_document->hitObject(activePage(), m_dragStart);
    if (hitIndex < 0) {
        m_drag = DragMode::Marquee;
        m_marquee = QRectF();
        m_document->clearSelection();
        emit selectionChanged();
        return;
    }

    const EditorObject &hit = m_document->objects().at(hitIndex);
    const QString hitId = hit.id;
    if ((event->modifiers() & Qt::ShiftModifier) ||
        (event->modifiers() & Qt::ControlModifier)) {
        m_document->select(hitId, true);
    } else if (!m_document->selection().contains(hitId)) {
        if (hit.group > 0)
            m_document->selectGroupOf(hitId);
        else
            m_document->select(hitId);
    }

    m_snapshots.clear();
    for (const EditorObject &object : m_document->objects()) {
        if (m_document->selection().contains(object.id))
            m_snapshots.append(
                {object.id, object.rect, object.points, object.rotation});
    }
    m_drag = DragMode::Move;
    m_document->beginChange();
    emit selectionChanged();
}

void EditorOverlay::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_document)
        return;
    const QPointF page = pagePoint(event->position());
    if (m_drag == DragMode::None) {
        updateCursor(event->position());
        return;
    }
    if (QLineF(event->position(), m_viewer->pageToViewport(activePage(), m_dragStart))
            .length() > 2)
        m_dragMoved = true;

    switch (m_drag) {
    case DragMode::Move:
        applyMove(page - m_lastPoint);
        m_lastPoint = page;
        break;
    case DragMode::Resize:
        applyResize(page, event->modifiers() & Qt::ShiftModifier, false);
        break;
    case DragMode::Rotate:
        applyRotation(page, event->modifiers() & Qt::ShiftModifier);
        break;
    case DragMode::Marquee: {
        const QPointF start = m_viewer->pageToViewport(activePage(), m_dragStart);
        m_marquee = QRectF(start, event->position()).normalized();
        update();
        break;
    }
    case DragMode::Create:
        m_lastPoint = snapPagePoint(page);
        update();
        break;
    case DragMode::Guide:
        m_dragGuideValue = m_dragGuideVertical ? page.x() : page.y();
        update();
        break;
    case DragMode::Ink:
        m_inkPoints.append(page);
        update();
        break;
    case DragMode::None:
        break;
    }
}

void EditorOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_document)
        return;
    const QPointF page = pagePoint(event->position());
    if (m_drag == DragMode::Move || m_drag == DragMode::Resize ||
        m_drag == DragMode::Rotate) {
        m_document->endChange();
        emit selectionChanged();
    } else if (m_drag == DragMode::Create) {
        createObjectAt(m_dragStart, snapPagePoint(page));
    } else if (m_drag == DragMode::Guide) {
        if (m_dragGuideVertical)
            addGuide(QLineF(m_dragGuideValue, 0, m_dragGuideValue, 1));
        else
            addGuide(QLineF(0, m_dragGuideValue, 1, m_dragGuideValue));
    } else if (m_drag == DragMode::Ink) {
        m_inkPoints.append(page);
        if (m_inkPoints.size() >= 2) {
            const QString id = m_document->addInk(activePage(), m_inkPoints);
            emit selectionChanged();
                    if (!id.isEmpty())
                emit objectCreated(id);
        }
        m_inkPoints.clear();
    } else if (m_drag == DragMode::Marquee) {
        const QRectF viewRect = m_marquee.normalized();
        if (viewRect.width() > 3 && viewRect.height() > 3) {
            m_document->clearSelection();
            const QPointF first =
                pagePoint(viewRect.topLeft());
            const QPointF second =
                pagePoint(viewRect.bottomRight());
            const QRectF pageRect(first, second);
            for (const EditorObject &object : m_document->objects()) {
                if (object.page == activePage() && object.visible &&
                    object.bounds().intersects(pageRect))
                    m_document->select(object.id, true);
            }
            emit selectionChanged();
        }
        m_marquee = QRectF();
    }
    m_drag = DragMode::None;
    m_dragMoved = false;
    m_resizeHandle = -1;
    m_snapshots.clear();
    m_activeSnapLines.clear();
    update();
}

void EditorOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (!m_document)
        return;
    if (m_nativeTextMode) {
        const NativeTextRun *run = nativeRunAt(event->position());
        if (run) {
            if (run->editable)
                beginInlineText(*run);
            else
                emit statusMessage(run->reason);
        }
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void EditorOverlay::keyPressEvent(QKeyEvent *event)
{
    if (!m_document) {
        QWidget::keyPressEvent(event);
        return;
    }
    if (m_inlineEditor && m_inlineEditor->hasFocus()) {
        QWidget::keyPressEvent(event);
        return;
    }
    if (event->key() == Qt::Key_Escape) {
        m_document->clearSelection();
        emit selectionChanged();
        update();
        return;
    }
    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
        if (m_document->removeSelected())
            emit selectionChanged();
        return;
    }
    const qreal step = (event->modifiers() & Qt::ShiftModifier) ? 10.0 : 1.0;
    QPointF delta;
    if (event->key() == Qt::Key_Left)
        delta = QPointF(-step, 0);
    else if (event->key() == Qt::Key_Right)
        delta = QPointF(step, 0);
    else if (event->key() == Qt::Key_Up)
        delta = QPointF(0, -step);
    else if (event->key() == Qt::Key_Down)
        delta = QPointF(0, step);
    if (!delta.isNull()) {
        m_document->mutateSelected([delta](EditorObject &object) {
            object.translate(delta);
        });
        update();
        return;
    }
    if (event->matches(QKeySequence::SelectAll)) {
        m_document->selectAllOnPage();
        emit selectionChanged();
        update();
        return;
    }
    if (event->matches(QKeySequence::Copy)) {
        m_document->copySelected();
        return;
    }
    if (event->matches(QKeySequence::Paste)) {
        m_document->paste();
        emit selectionChanged();
        update();
        return;
    }
    if ((event->modifiers() & Qt::ControlModifier) &&
        event->key() == Qt::Key_D) {
        m_document->duplicateSelected();
        emit selectionChanged();
        update();
        return;
    }
    QWidget::keyPressEvent(event);
}

void EditorOverlay::wheelEvent(QWheelEvent *event)
{
    if (m_viewer) {
        QCoreApplication::sendEvent(m_viewer, event);
        if (!event->isAccepted())
            QWidget::wheelEvent(event);
        return;
    }
    QWidget::wheelEvent(event);
}

bool EditorOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (m_viewer && watched == m_viewer->viewport() &&
        (event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
        refreshGeometry();
    }
    if (watched == m_inlineEditor && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape) {
            finishInlineText(false);
            return true;
        }
    }
    if (watched == m_inlineEditor && event->type() == QEvent::FocusOut) {
        finishInlineText(true);
        return false;
    }
    return QWidget::eventFilter(watched, event);
}

void EditorOverlay::applyMove(const QPointF &delta)
{
    if (!m_document || delta.isNull())
        return;
    QPointF adjusted = delta;
    if (!m_snapshots.isEmpty()) {
        QRectF unionRect;
        for (const ObjectSnapshot &snapshot : m_snapshots) {
            const EditorObject *object = m_document->object(snapshot.id);
            if (!object)
                continue;
            const QRectF bounds = object->rotationTransform().mapRect(snapshot.rect);
            unionRect = unionRect.isNull() ? bounds : unionRect.united(bounds);
        }
        if (!unionRect.isNull()) {
            const QRectF proposed = unionRect.translated(delta);
            const QPointF snapped = snapPagePoint(proposed.topLeft());
            adjusted += snapped - proposed.topLeft();
        }
    }
    for (const ObjectSnapshot &snapshot : m_snapshots) {
        EditorObject *object = m_document->object(snapshot.id);
        if (!object || object->locked)
            continue;
        object->rect = snapshot.rect.translated(adjusted);
        object->points = snapshot.points;
        for (QPointF &point : object->points)
            point += adjusted;
    }
    update();
}

void EditorOverlay::applyResize(const QPointF &pagePosition, bool keepAspect,
                                bool fromCenter)
{
    const QPointF snappedPosition = snapPagePoint(pagePosition);
    if (!m_document || m_snapshots.size() != 1 || m_resizeHandle < 0 ||
        m_resizeHandle > 7)
        return;
    EditorObject *object = m_document->object(m_snapshots.first().id);
    if (!object || object->locked)
        return;
    const QRectF original = m_snapshots.first().rect;
    QRectF rect = original;
    qreal left = original.left();
    qreal right = original.right();
    qreal top = original.top();
    qreal bottom = original.bottom();
    const int handle = m_resizeHandle;
    if (handle == 0 || handle == 3 || handle == 7)
        left = snappedPosition.x();
    if (handle == 1 || handle == 2 || handle == 5)
        right = snappedPosition.x();
    if (handle == 0 || handle == 1 || handle == 4)
        top = snappedPosition.y();
    if (handle == 2 || handle == 3 || handle == 6)
        bottom = snappedPosition.y();
    if (left > right)
        std::swap(left, right);
    if (top > bottom)
        std::swap(top, bottom);
    rect = QRectF(QPointF(left, top), QPointF(right, bottom));
    if (fromCenter) {
        rect.moveCenter(original.center());
    }
    if ((object->aspectLocked || keepAspect) && original.width() > 0 &&
        original.height() > 0) {
        const qreal aspect = original.width() / original.height();
        if (rect.width() / std::max(1.0, rect.height()) > aspect)
            rect.setHeight(rect.width() / aspect);
        else
            rect.setWidth(rect.height() * aspect);
        if (handle == 0 || handle == 3)
            rect.moveRight(original.right());
        if (handle == 1 || handle == 2)
            rect.moveLeft(original.left());
        if (handle == 0 || handle == 1)
            rect.moveBottom(original.bottom());
        if (handle == 2 || handle == 3)
            rect.moveTop(original.top());
    }
    if (rect.width() < 4 || rect.height() < 4)
        return;
    object->rect = rect.normalized();
    if (object->isPath() && original.width() > 0 && original.height() > 0) {
        const qreal sx = object->rect.width() / original.width();
        const qreal sy = object->rect.height() / original.height();
        object->points.clear();
        for (const QPointF &point : m_snapshots.first().points) {
            object->points.append(
                QPointF(object->rect.left() +
                            (point.x() - original.left()) * sx,
                        object->rect.top() + (point.y() - original.top()) * sy));
        }
    }
    update();
}

void EditorOverlay::applyRotation(const QPointF &pagePosition, bool snap)
{
    if (!m_document || m_angleObjectId.isEmpty())
        return;
    EditorObject *object = m_document->object(m_angleObjectId);
    if (!object || object->locked)
        return;
    const QPointF center = object->rect.center();
    const qreal angle = std::atan2(pagePosition.y() - center.y(),
                                   pagePosition.x() - center.x()) *
                        180.0 / M_PI;
    qreal rotation = m_angleInitial + angle - m_angleStart;
    if (snap)
        rotation = std::round(rotation / 15.0) * 15.0;
    while (rotation < 0)
        rotation += 360;
    while (rotation >= 360)
        rotation -= 360;
    object->rotation = rotation;
    update();
}

void EditorOverlay::createObjectAt(const QPointF &from, const QPointF &to)
{
    if (!m_document)
        return;
    QRectF rect(from, to);
    rect = rect.normalized();
    if (rect.width() < 4 && rect.height() < 4)
        rect = QRectF(from, QSizeF(160, 60));
    if (m_tool == Tool::Text) {
        if (rect.width() < 80)
            rect.setWidth(200);
        if (rect.height() < 30)
            rect.setHeight(60);
        const QString id = m_document->addText(activePage(), rect);
        if (!id.isEmpty())
            emit objectCreated(id);
    } else if (m_tool == Tool::Rectangle || m_tool == Tool::Ellipse ||
               m_tool == Tool::Line || m_tool == Tool::Highlight ||
               m_tool == Tool::Stamp) {
        EditorObjectType type = EditorObjectType::Rectangle;
        if (m_tool == Tool::Ellipse)
            type = EditorObjectType::Ellipse;
        else if (m_tool == Tool::Line)
            type = EditorObjectType::Line;
        else if (m_tool == Tool::Highlight)
            type = EditorObjectType::Highlight;
        else if (m_tool == Tool::Stamp)
            type = EditorObjectType::Stamp;
        const QString id = m_document->addShape(activePage(), type, rect);
        if (!id.isEmpty())
            emit objectCreated(id);
    }
    setTool(Tool::Select);
    emit selectionChanged();
    update();
}

void EditorOverlay::updateCursor(const QPointF &position)
{
    if (!m_document)
        return;
    if (m_nativeTextMode) {
        const NativeTextRun *run = nativeRunAt(position);
        setCursor(run && run->editable ? Qt::IBeamCursor : Qt::ArrowCursor);
        return;
    }
    if (m_tool != Tool::Select) {
        setCursor(Qt::CrossCursor);
        return;
    }
    EditorObject *single = selectedSingle();
    if (single) {
        const int handle = handleAt(position, *single);
        if (handle == 8) {
            setCursor(Qt::CrossCursor);
            return;
        }
        if (handle >= 0) {
            static const Qt::CursorShape shapes[8] = {
                Qt::SizeFDiagCursor, Qt::SizeBDiagCursor, Qt::SizeFDiagCursor,
                Qt::SizeBDiagCursor, Qt::SizeVerCursor,   Qt::SizeHorCursor,
                Qt::SizeVerCursor,   Qt::SizeHorCursor,
            };
            setCursor(shapes[handle]);
            return;
        }
    }
    const QPointF page = pagePoint(position);
    if (m_document->hitObject(activePage(), page) >= 0)
        setCursor(Qt::SizeAllCursor);
    else
        setCursor(Qt::ArrowCursor);
}

void EditorOverlay::beginInlineText(const NativeTextRun &run)
{
    if (!m_document)
        return;
    finishInlineText(false);
    m_inlineRun = run.instruction;
    const QPointF start = m_viewer->pageToViewport(run.page, run.rect.topLeft());
    const QPointF end = m_viewer->pageToViewport(run.page, run.rect.bottomRight());
    QRectF box = QRectF(start, end).adjusted(-2, -2, 2, 2);
    m_inlineEditor = new QLineEdit(this);
    m_inlineEditor->setObjectName(QStringLiteral("InlineTextEditor"));
    m_inlineEditor->setGeometry(box.toRect());
    QString current = run.text;
    for (const TextReplacement &replacement : m_document->replacements()) {
        if (replacement.page == run.page &&
            replacement.instruction == run.instruction) {
            current = replacement.newText;
            break;
        }
    }
    m_inlineEditor->setText(current);
    m_inlineEditor->selectAll();
    m_inlineEditor->show();
    m_inlineEditor->setFocus(Qt::MouseFocusReason);
    connect(m_inlineEditor, &QLineEdit::returnPressed, this,
            [this] { finishInlineText(true); });
    m_inlineEditor->installEventFilter(this);
    update();
}

void EditorOverlay::finishInlineText(bool commit)
{
    if (!m_inlineEditor)
        return;
    QLineEdit *editor = m_inlineEditor;
    m_inlineEditor = nullptr;
    editor->removeEventFilter(this);
    editor->hide();
    editor->deleteLater();

    if (commit && m_document && m_inlineRun >= 0) {
        const NativeTextRun *run = nullptr;
        for (const NativeTextRun &candidate : m_nativeRuns) {
            if (candidate.page == activePage() &&
                candidate.instruction == m_inlineRun) {
                run = &candidate;
                break;
            }
        }
        if (run) {
            const QString text = editor->text();
            if (text == run->text) {
                m_document->removeTextReplacement(run->page, run->instruction);
            } else {
                TextReplacement replacement;
                replacement.page = run->page;
                replacement.instruction = run->instruction;
                replacement.instructions = run->instructions;
                replacement.oldText = run->text;
                replacement.newText = text;
                replacement.rect = run->rect;
                m_document->setTextReplacement(replacement);
            }
            emit selectionChanged();
        }
    }
    m_inlineRun = -1;
    update();
}

void EditorOverlay::commitDocumentChange()
{
    if (m_document) {
        m_document->endChange();
        emit selectionChanged();
    }
}

}  // namespace df
