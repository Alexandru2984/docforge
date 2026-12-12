#pragma once

#include <QDialog>

class QTableWidget;

namespace df {

class Database;

class DraftsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit DraftsDialog(Database *database, QWidget *parent = nullptr);

signals:
    void openDraftRequested(qint64 id);

private:
    void reload();
    void openSelected();
    void renameSelected();
    void duplicateSelected();
    void deleteSelected();
    int selectedRow() const;
    qint64 selectedId() const;

    Database *m_database{nullptr};
    QTableWidget *m_table{nullptr};
};

}  // namespace df
