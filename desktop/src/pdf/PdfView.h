#pragma once

#include <QAbstractScrollArea>
#include <QHash>
#include <QImage>
#include <QList>
#include <QPdfSelection>
#include <QPointF>
#include <QSet>
#include <QTimer>

#include <optional>

#include "pdf/ViewLayout.h"

class QPdfDocument;
class QPdfLinkModel;
class QPdfPageRenderer;
class QPdfSearchModel;

namespace df {

class PdfView : public QAbstractScrollArea
{
    Q_OBJECT

public:
    enum class PageMode {
        SinglePage,
        MultiPage,
    };
    Q_ENUM(PageMode)

    enum class ZoomMode {
        Custom,
        FitWidth,
        FitPage,
    };
    Q_ENUM(ZoomMode)

    explicit PdfView(QWidget *parent = nullptr);
    ~PdfView() override;

    void setDocument(QPdfDocument *document);
    QPdfDocument *document() const { return m_document; }

    void setSearchModel(QPdfSearchModel *model);
    QPdfSearchModel *searchModel() const { return m_searchModel; }

    void setLinkModel(QPdfLinkModel *model) { m_linkModel = model; }

    void setPageMode(PageMode mode);
    PageMode pageMode() const { return m_pageMode; }

    void setZoomMode(ZoomMode mode);
    ZoomMode zoomMode() const { return m_zoomMode; }

    void setZoomFactor(qreal zoom);
    qreal zoomFactor() const { return m_zoom; }

    void zoomIn();
    void zoomOut();
    void rotateView(int degrees);
    int viewRotation() const { return m_viewRotation; }

    int currentPage() const { return m_currentPage; }
    void goToPage(int page);
    void goToLocation(int page, const QPointF &point);

    // Geometry in viewport coordinates for overlay editors and hit testing.
    QRectF pageViewportRect(int page) const;
    QPointF pageToViewport(int page, const QPointF &pagePoint) const;
    QPointF viewportToPage(int page, const QPointF &viewportPoint) const;
    qreal zoomFactorForPage(int page) const;

    bool hasSelection() const;
    QString selectedText() const;
    void copySelection();
    void clearSelection();

    // True once a rendered image for the page is available in the view cache.
    bool hasPageImage(int page) const;
    // The cached rendered image for a page, if available.
    QImage pageImage(int page) const;

    int searchResultCount() const;
    int currentSearchResult() const { return m_searchResultIndex; }
    void resetSearchState();
    void setCurrentSearchResult(int index);
    void nextSearchResult();
    void previousSearchResult();

signals:
    void pageChanged(int page);
    void zoomChanged(qreal zoom);
    void selectionChanged(bool hasSelection);
    void externalLinkActivated(const QUrl &url);
    void internalLinkActivated(int page, const QPointF &location);
    void pageRendered(int page);
    void layoutChanged();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    struct CachedPage
    {
        QImage image;
        qint64 bytes{0};
    };

    void resetForDocument();
    void relayout(bool preservePosition);
    void updateScrollBars();
    void requestVisiblePages();
    QString cacheKey(int page, const QSize &size) const;
    void trimCache();
    int pageAtViewport(const QPointF &position, QPointF *local = nullptr) const;
    QPointF toOrientedPoint(int page, const QPointF &viewLocal) const;
    QPointF toViewPoint(int page, const QPointF &oriented) const;
    QRectF pageRect(int page) const;
    QPointF nearestTextPoint(int page, const QPointF &point) const;
    void setCurrentPageFromScroll();
    void emitSelectionChanged();
    void handleClick(const QPointF &position);
    void drawPage(QPainter &painter, const ViewPageLayout &page,
                  const QRectF &target);
    void scheduleRendererReset();
    void resetRendererNow();
    void navigateToSearchResult(int index);

    QPdfDocument *m_document{nullptr};
    QPdfPageRenderer *m_renderer{nullptr};
    QPdfSearchModel *m_searchModel{nullptr};
    QPdfLinkModel *m_linkModel{nullptr};

    QList<QSizeF> m_pageSizes;
    ViewLayout m_layout;
    PageMode m_pageMode{PageMode::MultiPage};
    ZoomMode m_zoomMode{ZoomMode::FitWidth};
    qreal m_zoom{1.0};
    int m_viewRotation{0};
    int m_currentPage{0};

    QHash<QString, CachedPage> m_cache;
    QList<QString> m_cacheOrder;
    qint64 m_cacheBytes{0};
    QSet<QString> m_pending;
    QHash<quint64, QString> m_requestKeys;
    QTimer m_rendererResetTimer;

    bool m_dragging{false};
    bool m_dragMoved{false};
    QPoint m_pressPosition;
    int m_selectionPage{-1};
    QPointF m_selectionStart;
    std::optional<QPdfSelection> m_selection;

    int m_searchResultIndex{-1};
};

}  // namespace df
