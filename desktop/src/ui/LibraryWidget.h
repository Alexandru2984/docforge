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

signals:
    void openPathRequested(const QString &path);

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
