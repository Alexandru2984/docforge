#pragma once

#include <QDialog>

class QLabel;
class QPushButton;
class QTableWidget;

namespace df {

class Database;
class DocumentLifecycle;

class TrashDialog : public QDialog
{
    Q_OBJECT

public:
    TrashDialog(Database *database, DocumentLifecycle *lifecycle,
                QWidget *parent = nullptr);

    int itemCount() const;
    bool restoreSelected(QString *error = nullptr);
    bool deleteSelectedPermanently(QString *error = nullptr);
    bool emptyTrash(QString *error = nullptr);
    void refresh();

private:
    struct Entry
    {
        QString kind;
        qint64 id{0};
        QString title;
        QString path;
        qint64 size{0};
    };

    void buildUi();
    void updateButtons();
    int selectedRow() const;
    Entry selectedEntry() const;

    Database *m_database{nullptr};
    DocumentLifecycle *m_lifecycle{nullptr};
    QTableWidget *m_table{nullptr};
    QLabel *m_summary{nullptr};
    QLabel *m_status{nullptr};
    QPushButton *m_restoreButton{nullptr};
    QPushButton *m_deleteButton{nullptr};
};

}  // namespace df
