#pragma once

#include <QAbstractListModel>
#include <QCache>
#include <QListView>
#include <QPixmap>

class QPdfDocument;
class QPdfPageRenderer;
class QTimer;

namespace df {

class ThumbnailModel : public QAbstractListModel
{
    Q_OBJECT

public:
    explicit ThumbnailModel(QObject *parent = nullptr);
    ~ThumbnailModel() override;

    void setDocument(QPdfDocument *document);
    QPdfDocument *document() const { return m_document; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    void ensureRendered(int first, int last);

signals:
    void renderFinished();

private:
    QPdfDocument *m_document{nullptr};
    QPdfPageRenderer *m_renderer{nullptr};
    QCache<int, QPixmap> m_cache{240};
    quint64 m_pending{0};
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

protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void scheduleVisible();

    ThumbnailModel *m_model{nullptr};
    QTimer *m_loadTimer{nullptr};
};

}  // namespace df
