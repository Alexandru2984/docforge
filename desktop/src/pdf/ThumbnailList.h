#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QListView>
#include <QPixmap>

class QPdfDocument;
class QTimer;

namespace df {

class ThumbnailModel : public QAbstractListModel
{
    Q_OBJECT

public:
    explicit ThumbnailModel(QObject *parent = nullptr);

    void setDocument(QPdfDocument *document);
    QPdfDocument *document() const { return m_document; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    bool ensureRendered(int first, int last);
    void invalidate();

private:
    void renderPage(int page);

    QPdfDocument *m_document{nullptr};
    QHash<int, QPixmap> m_cache;
    int m_pageCount{0};
};

class ThumbnailList : public QListView
{
    Q_OBJECT

public:
    explicit ThumbnailList(QWidget *parent = nullptr);

    void setDocument(QPdfDocument *document);
    QPdfDocument *document() const;
    void setCurrentPage(int page);
    void refreshVisible();

signals:
    void pageActivated(int page);

private:
    void scheduleVisible();

    ThumbnailModel *m_model{nullptr};
    QTimer *m_loadTimer{nullptr};
};

}  // namespace df
