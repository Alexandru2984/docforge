#include "pdf/ThumbnailList.h"

#include <QPdfDocument>
#include <QPdfDocumentRenderOptions>
#include <QScrollBar>
#include <QTimer>

#include <algorithm>

namespace df {

ThumbnailModel::ThumbnailModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

void ThumbnailModel::setDocument(QPdfDocument *document)
{
    beginResetModel();
    m_document = document;
    m_cache.clear();
    m_pageCount = 0;
    if (m_document && m_document->status() == QPdfDocument::Status::Ready)
        m_pageCount = m_document->pageCount();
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
        const auto it = m_cache.constFind(index.row());
        if (it != m_cache.constEnd())
            return it.value();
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

bool ThumbnailModel::ensureRendered(int first, int last)
{
    if (!m_document || m_document->status() != QPdfDocument::Status::Ready)
        return false;
    first = std::max(0, first);
    last = std::min(m_pageCount - 1, last);
    for (int page = first; page <= last; ++page) {
        if (!m_cache.contains(page)) {
            renderPage(page);
            return true;
        }
    }
    return false;
}

void ThumbnailModel::renderPage(int page)
{
    if (!m_document || page < 0 || page >= m_pageCount)
        return;
    QSizeF size = m_document->pagePointSize(page);
    if (size.width() <= 1 || size.height() <= 1)
        return;
    const int width = 118;
    int height = int(std::lround(width * size.height() / size.width()));
    height = std::clamp(height, 40, 168);
    QPdfDocumentRenderOptions options;
    options.setRenderFlags(QPdfDocumentRenderOptions::RenderFlag::Annotations);
    QImage image = m_document->render(page, QSize(width, height), options);
    if (image.isNull())
        return;
    const QPixmap pixmap =
        QPixmap::fromImage(image.scaled(width, height, Qt::KeepAspectRatio,
                                        Qt::SmoothTransformation));
    m_cache.insert(page, pixmap);
    // Bound the thumbnail cache; visible rows are rendered again on demand.
    if (m_cache.size() > 240) {
        QList<int> keys = m_cache.keys();
        std::sort(keys.begin(), keys.end());
        for (int index = 0; index < keys.size() - 200; ++index) {
            if (!m_cache.contains(keys.at(index)))
                continue;
            m_cache.remove(keys.at(index));
        }
    }
    const QModelIndex modelIndex = index(page);
    emit dataChanged(modelIndex, modelIndex, {Qt::DecorationRole});
}

void ThumbnailModel::invalidate()
{
    m_cache.clear();
    if (m_pageCount > 0)
        emit dataChanged(index(0), index(m_pageCount - 1), {Qt::DecorationRole});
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
        if (!m_model || !model())
            return;
        int first = 0;
        int last = m_model->rowCount() - 1;
        const QModelIndex top = indexAt(viewport()->rect().topLeft());
        const QModelIndex bottom = indexAt(viewport()->rect().bottomLeft());
        if (top.isValid())
            first = std::max(0, top.row() - 2);
        if (bottom.isValid())
            last = std::min(m_model->rowCount() - 1, bottom.row() + 2);
        if (m_model->ensureRendered(first, last))
            scheduleVisible();
    });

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

void ThumbnailList::scheduleVisible()
{
    if (!m_loadTimer->isActive())
        m_loadTimer->start();
}

}  // namespace df
