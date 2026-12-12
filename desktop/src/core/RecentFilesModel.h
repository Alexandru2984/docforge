#pragma once

#include <QAbstractTableModel>
#include <QList>

#include "core/Database.h"

namespace df {

class RecentFilesModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        NameColumn,
        FolderColumn,
        PagesColumn,
        SizeColumn,
        OpenedColumn,
        ColumnCount,
    };

    explicit RecentFilesModel(QObject *parent = nullptr);

    void setDatabase(Database *database);
    void reload();

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

    QString pathAt(int row) const;
    bool isMissing(int row) const;
    bool isFavorite(int row) const;

    void removeAt(int row);
    void toggleFavorite(int row);

signals:
    void filesChanged();

private:
    Database *m_database{nullptr};
    QList<RecentFile> m_files;
};

}  // namespace df
