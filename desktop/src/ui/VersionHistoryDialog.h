#pragma once

#include <QDialog>

class QLabel;
class QPushButton;
class QTableWidget;

namespace df {

class Database;
class DocumentLifecycle;
class JobManager;

class VersionHistoryDialog : public QDialog
{
    Q_OBJECT

public:
    VersionHistoryDialog(Database *database, DocumentLifecycle *lifecycle,
                         JobManager *jobs, qint64 documentId,
                         QWidget *parent = nullptr);

    int versionCount() const;
    bool addVersion(const QString &name, const QString &notes,
                    QString *error = nullptr);
    bool restoreSelected(QString *error = nullptr);
    bool duplicateSelected(QString *error = nullptr);
    bool trashSelected(QString *error = nullptr);
    void refresh();

signals:
    void openPathRequested(const QString &path);
    void libraryChanged();

private:
    void buildUi();
    void updateButtons();
    qint64 selectedVersionId() const;
    QString currentManagedPath() const;
    void compareSelected();

    Database *m_database{nullptr};
    DocumentLifecycle *m_lifecycle{nullptr};
    JobManager *m_jobs{nullptr};
    qint64 m_documentId{0};
    QTableWidget *m_table{nullptr};
    QLabel *m_summary{nullptr};
    QLabel *m_status{nullptr};
    QPushButton *m_openButton{nullptr};
    QPushButton *m_compareButton{nullptr};
    QPushButton *m_restoreButton{nullptr};
    QPushButton *m_duplicateButton{nullptr};
    QPushButton *m_trashButton{nullptr};
    quint64 m_compareJob{0};
};

}  // namespace df
