#include "pdf/ThumbnailList.h"

#include <QPdfDocument>
#include <QPdfDocumentRenderOptions>
#include <QPdfPageRenderer>
#include <QResizeEvent>
#include <QShowEvent>
#include <QScrollBar>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace df {

ThumbnailModel::ThumbnailModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

ThumbnailModel::~ThumbnailModel()
{
    if (m_renderer)
        m_renderer->setRenderMode(QPdfPageRenderer::RenderMode::SingleThreaded);
}

void ThumbnailModel::setDocument(QPdfDocument *document)
{
    beginResetModel();
    if (m_renderer) {
        m_renderer->setRenderMode(QPdfPageRenderer::RenderMode::SingleThreaded);
        delete m_renderer;
    }
    m_renderer = nullptr;
    m_pending = 0;
    m_document = document;
    m_cache.clear();
    m_pageCount = 0;
    if (m_document && m_document->status() == QPdfDocument::Status::Ready) {
        m_pageCount = m_document->pageCount();
        m_renderer = new QPdfPageRenderer(this);
        m_renderer->setRenderMode(QPdfPageRenderer::RenderMode::MultiThreaded);
        m_renderer->setDocument(document);
        connect(m_renderer, &QPdfPageRenderer::pageRendered, this,
                [this](int page, QSize, const QImage &image, QPdfDocumentRenderOptions,
                       quint64 request) {
                    if (request != m_pending)
                        return;
                    m_pending = 0;
                    m_cache.insert(page, new QPixmap(QPixmap::fromImage(image)));
                    const QModelIndex row = index(page);
                    emit dataChanged(row, row, {Qt::DecorationRole});
                    emit renderFinished();
                });
    }
    endResetModel();
}

int ThumbnailModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_pageCount;
}

QVariant ThumbnailModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_pageCount)
        return {};
    switch (role) {
    case Qt::DisplayRole:
        return m_document ? m_document->pageLabel(index.row())
                          : QString::number(index.row() + 1);
    case Qt::DecorationRole: {
        if (const auto *pixmap = m_cache.object(index.row()))
            return *pixmap;
        return QPixmap();
    }
    case Qt::SizeHintRole:
        return QSize(150, 186);
    case Qt::TextAlignmentRole:
        return int(Qt::AlignHCenter | Qt::AlignBottom);
    case Qt::UserRole:
        return index.row();
    default:
        return {};
    }
}

void ThumbnailModel::ensureRendered(int first, int last)
{
    if (!m_renderer || m_pending != 0)
        return;
    first = std::max(0, first);
    last = std::min(m_pageCount - 1, last);
    for (int page = first; page <= last; ++page) {
        if (m_cache.object(page))
            continue;

        QSizeF size = m_document->pagePointSize(page);
        if (!size.isValid() || size.isEmpty() ||
            !std::isfinite(size.width()) || !std::isfinite(size.height()))
            continue;
        size.scale(QSizeF(118, 168), Qt::KeepAspectRatio);
        QPdfDocumentRenderOptions options;
        options.setRenderFlags(QPdfDocumentRenderOptions::RenderFlag::Annotations);
        m_pending = m_renderer->requestPage(
            page, size.toSize().expandedTo(QSize(1, 1)), options);
        return;
    }
}

ThumbnailList::ThumbnailList(QWidget *parent)
    : QListView(parent)
{
    setModel(m_model = new ThumbnailModel(this));
    setViewMode(QListView::ListMode);
    setFlow(QListView::TopToBottom);
    setMovement(QListView::Static);
    setResizeMode(QListView::Adjust);
    setUniformItemSizes(true);
    setIconSize(QSize(118, 168));
    setSpacing(2);
    setWordWrap(true);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setMinimumWidth(160);

    m_loadTimer = new QTimer(this);
    m_loadTimer->setSingleShot(true);
    m_loadTimer->setInterval(0);
    connect(m_loadTimer, &QTimer::timeout, this, [this] {
        if (!isVisible())
            return;
        const int center = viewport()->rect().center().x();
        const QModelIndex top = indexAt(QPoint(center, 0));
        const int first = top.isValid() ? top.row() : 0;
        const int rowHeight = std::max(1, sizeHintForRow(first));
        const int last = first + std::min(80, viewport()->height() / rowHeight + 3);
        m_model->ensureRendered(first - 2, last);
    });
    connect(m_model, &ThumbnailModel::renderFinished, this, &ThumbnailList::scheduleVisible);

    connect(this, &QListView::clicked, this, [this](const QModelIndex &index) {
        if (index.isValid())
            emit pageActivated(index.row());
    });
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this] { scheduleVisible(); });
}

void ThumbnailList::setDocument(QPdfDocument *document)
{
    m_model->setDocument(document);
    scheduleVisible();
}

QPdfDocument *ThumbnailList::document() const
{
    return m_model->document();
}

void ThumbnailList::setCurrentPage(int page)
{
    if (!m_model || page < 0 || page >= m_model->rowCount())
        return;
    const QModelIndex target = m_model->index(page);
    setCurrentIndex(target);
    scrollTo(target, QAbstractItemView::EnsureVisible);
    scheduleVisible();
}

void ThumbnailList::refreshVisible()
{
    scheduleVisible();
}

void ThumbnailList::resizeEvent(QResizeEvent *event)
{
    QListView::resizeEvent(event);
    scheduleVisible();
}

void ThumbnailList::showEvent(QShowEvent *event)
{
    QListView::showEvent(event);
    scheduleVisible();
}

void ThumbnailList::scheduleVisible()
{
    if (!m_loadTimer->isActive())
        m_loadTimer->start();
}

}  // namespace df
