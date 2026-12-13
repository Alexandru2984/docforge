#pragma once

#include <QWidget>

class QComboBox;
class QLineEdit;
class QTableWidget;
class QLabel;

namespace df {

class Database;

class LibraryWidget : public QWidget
{
    Q_OBJECT

public:
    explicit LibraryWidget(QWidget *parent = nullptr);

    void setDatabase(Database *database);
    void refresh();
    void retranslate();

    bool addReferenceFile(const QString &path, QString *error = nullptr);
    bool importCopyFile(const QString &path, QString *error = nullptr);
    bool removeItem(qint64 id, bool deleteManagedCopy,
                    QString *error = nullptr);
    bool setItemTags(qint64 id, const QStringList &tags);
    bool setItemCollection(qint64 id, const QString &collection);
    bool setItemFavorite(qint64 id, bool favorite);
    void setSearchText(const QString &text);
    void setFilterMode(const QString &mode);
    int visibleRowCount() const;
    qint64 idAtRow(int row) const;
    QString pathAtRow(int row) const;
    bool isRowMissing(int row) const;
    bool openItemAt(int row);

signals:
    void openPathRequested(const QString &path);
    void versionHistoryRequested(qint64 id);
    void trashRequested(qint64 id);

private:
    void buildUi();
    void reload();
    void updateEmptyState();
    void addReference();
    void importCopy();
    void openSelected();
    void openFolderSelected();
    void removeSelected();
    void editTags();
    void setCollection();
    void toggleFavorite();
    void showContextMenu(const QPoint &position);
    qint64 selectedId() const;
    QString selectedEffectivePath() const;
    int pageCountFor(const QString &path) const;
    QString uniqueLibraryPath(const QString &fileName) const;

    Database *m_database{nullptr};
    QLineEdit *m_search{nullptr};
    QComboBox *m_filter{nullptr};
    QComboBox *m_collection{nullptr};
    QComboBox *m_sort{nullptr};
    QTableWidget *m_table{nullptr};
    QLabel *m_title{nullptr};
    QLabel *m_subtitle{nullptr};
    QLabel *m_empty{nullptr};
};

}  // namespace df
