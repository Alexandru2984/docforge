#pragma once

#include <QHash>
#include <QList>
#include <QPointF>
#include <QLineF>
#include <QPolygonF>
#include <QWidget>

#include "editor/EditorDocument.h"
#include "editor/NativeText.h"

class QLineEdit;
class QPainter;

namespace df {

class PdfView;

class EditorOverlay : public QWidget
{
    Q_OBJECT

public:
    enum class Tool {
        Select,
        Text,
        Rectangle,
        Ellipse,
        Line,
        Ink,
        Highlight,
        Stamp,
    };
    Q_ENUM(Tool)

    enum class Unit {
        Points,
        Millimeters,
        Centimeters,
        Inches,
    };
    Q_ENUM(Unit)

    explicit EditorOverlay(PdfView *viewer, QWidget *parent = nullptr);

    void setShowRulers(bool show);
    bool showRulers() const { return m_showRulers; }
    void setShowGrid(bool show);
    bool showGrid() const { return m_showGrid; }
    void setGridSize(qreal points);
    qreal gridSize() const { return m_gridSize; }
    void setSnapToGrid(bool snap);
    bool snapToGrid() const { return m_snapGrid; }
    void setSnapToObjects(bool snap);
    bool snapToObjects() const { return m_snapObjects; }
    void setUnit(Unit unit);
    Unit unit() const { return m_unit; }
    void addGuide(const QLineF &guide);
    void clearGuides();
    QList<QLineF> guides() const { return m_guides; }
    QPointF snapPagePoint(const QPointF &point) const;
    static QString unitLabel(Unit unit);
    static qreal pointsForUnit(qreal value, Unit unit);

    void setDocument(EditorDocument *document);
    EditorDocument *document() const { return m_document; }
    void setTool(Tool tool);
    Tool tool() const { return m_tool; }
    void setActivePage(int page);
    int activePage() const;

    void setNativeTextMode(bool enabled);
    bool nativeTextMode() const { return m_nativeTextMode; }
    void setNativeRuns(const QList<NativeTextRun> &runs);
    const QList<NativeTextRun> &nativeRuns() const { return m_nativeRuns; }

    void refreshGeometry();
    void refresh();

signals:
    void selectionChanged();
    void toolChanged(df::EditorOverlay::Tool tool);
    void statusMessage(const QString &message);
    void objectCreated(const QString &id);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class DragMode {
        None,
        Move,
        Resize,
        Rotate,
        Marquee,
        Create,
        Ink,
        Guide,
    };

    struct ObjectSnapshot
    {
        QString id;
        QRectF rect;
        QPolygonF points;
        qreal rotation{0};
    };

    void paintObject(QPainter &painter, int page, const EditorObject &object,
                     const QRectF &pageRect) const;
    void paintSelection(QPainter &painter, int page) const;
    void paintNativeText(QPainter &painter, int page) const;
    void paintEditorAids(QPainter &painter, int page, const QRectF &pageRect) const;
    void paintRulers(QPainter &painter, int page, const QRectF &pageRect) const;
    QPointF snapCandidates(QPointF point, qreal thresholdX, qreal thresholdY) const;
    void paintObjectText(QPainter &painter, int page, const EditorObject &object) const;
    QPolygonF objectPolygon(const EditorObject &object) const;
    QPolygonF mappedPolygon(int page, const QPolygonF &polygon) const;
    QRectF objectViewBounds(int page, const EditorObject &object) const;
    QList<QPointF> handlePoints(const EditorObject &object) const;
    int handleAt(const QPointF &position, const EditorObject &object) const;
    QPointF pagePoint(const QPointF &viewportPoint) const;
    QPointF viewPoint(const QPointF &pagePoint) const;
    EditorObject *selectedSingle();
    const NativeTextRun *nativeRunAt(const QPointF &viewportPoint) const;
    void beginInlineText(const NativeTextRun &run);
    void finishInlineText(bool commit);
    void updateCursor(const QPointF &position);
    void applyMove(const QPointF &delta);
    void applyResize(const QPointF &pagePosition, bool keepAspect, bool fromCenter);
    void applyRotation(const QPointF &pagePosition, bool snap);
    void createObjectAt(const QPointF &from, const QPointF &to);
    void commitDocumentChange();

    PdfView *m_viewer{nullptr};
    EditorDocument *m_document{nullptr};
    Tool m_tool{Tool::Select};
    DragMode m_drag{DragMode::None};
    QPointF m_dragStart;
    QPointF m_lastPoint;
    bool m_dragMoved{false};
    int m_resizeHandle{-1};
    QPolygonF m_inkPoints;
    QRectF m_marquee;
    QList<ObjectSnapshot> m_snapshots;
    QString m_angleObjectId;
    qreal m_angleStart{0};
    qreal m_angleInitial{0};
    bool m_nativeTextMode{false};
    bool m_showRulers{false};
    bool m_showGrid{false};
    bool m_snapGrid{false};
    bool m_snapObjects{true};
    qreal m_gridSize{18.0};
    Unit m_unit{Unit::Points};
    QList<QLineF> m_guides;
    mutable QList<QLineF> m_activeSnapLines;
    bool m_dragGuideVertical{true};
    qreal m_dragGuideValue{0};
    int m_dragGuideIndex{-1};
    QList<NativeTextRun> m_nativeRuns;
    QLineEdit *m_inlineEditor{nullptr};
    int m_inlineRun{-1};
    mutable QHash<QString, QPixmap> m_imageCache;
};

}  // namespace df
