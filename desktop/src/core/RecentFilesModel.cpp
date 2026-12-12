#include "core/RecentFilesModel.h"

#include <QApplication>
#include <QFileInfo>
#include <QLocale>
#include <QStyle>

namespace df {

RecentFilesModel::RecentFilesModel(QObject *parent)
    : QAbstractTableModel(parent)
{
}

void RecentFilesModel::setDatabase(Database *database)
{
    m_database = database;
    reload();
}

void RecentFilesModel::reload()
{
    beginResetModel();
    m_files = m_database ? m_database->recentFiles() : QList<RecentFile>();
    endResetModel();
    emit headerDataChanged(Qt::Horizontal, 0, ColumnCount - 1);
    emit filesChanged();
}

int RecentFilesModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_files.size());
}

int RecentFilesModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant RecentFilesModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_files.size())
        return {};
    const RecentFile &file = m_files.at(index.row());

    switch (role) {
    case Qt::DisplayRole:
        switch (index.column()) {
        case NameColumn:
            return file.displayName;
        case FolderColumn:
            return QFileInfo(file.path).absolutePath();
        case PagesColumn:
            return file.pageCount > 0 ? QString::number(file.pageCount) : QString();
        case SizeColumn:
            return file.sizeBytes > 0
                       ? QLocale().formattedDataSize(file.sizeBytes, 1,
                                                     QLocale::DataSizeTraditionalFormat)
                       : QString();
        case OpenedColumn:
            return QLocale().toString(file.openedAt, QLocale::ShortFormat);
        default:
            break;
        }
        return {};
    case Qt::DecorationRole:
        if (index.column() == NameColumn && file.favorite)
            return qApp->style()->standardIcon(QStyle::SP_DialogApplyButton);
        return {};
    case Qt::ToolTipRole:
        return file.missing
                   ? tr("%1\n\nThis file is no longer available.").arg(file.path)
                   : file.path;
    case Qt::ForegroundRole:
        if (file.missing)
            return QBrush(QColor(160, 70, 70));
        return {};
    case Qt::TextAlignmentRole:
        if (index.column() == PagesColumn)
            return int(Qt::AlignRight | Qt::AlignVCenter);
        if (index.column() == SizeColumn)
            return int(Qt::AlignRight | Qt::AlignVCenter);
        return {};
    case Qt::UserRole:
        return file.path;
    default:
        return {};
    }
}

QVariant RecentFilesModel::headerData(int section, Qt::Orientation orientation,
                                      int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QAbstractTableModel::headerData(section, orientation, role);
    switch (section) {
    case NameColumn:
        return tr("Name");
    case FolderColumn:
        return tr("Folder");
    case PagesColumn:
        return tr("Pages");
    case SizeColumn:
        return tr("Size");
    case OpenedColumn:
        return tr("Last opened");
    default:
        return {};
    }
}

QString RecentFilesModel::pathAt(int row) const
{
    return row >= 0 && row < m_files.size() ? m_files.at(row).path : QString();
}

bool RecentFilesModel::isMissing(int row) const
{
    return row >= 0 && row < m_files.size() && m_files.at(row).missing;
}

bool RecentFilesModel::isFavorite(int row) const
{
    return row >= 0 && row < m_files.size() && m_files.at(row).favorite;
}

void RecentFilesModel::removeAt(int row)
{
    if (!m_database || row < 0 || row >= m_files.size())
        return;
    m_database->removeRecentFile(m_files.at(row).path);
    reload();
}

void RecentFilesModel::toggleFavorite(int row)
{
    if (!m_database || row < 0 || row >= m_files.size())
        return;
    m_database->setFavorite(m_files.at(row).path, !m_files.at(row).favorite);
    reload();
}

}  // namespace df
