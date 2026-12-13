#pragma once

#include <QDialog>

#include <atomic>
#include <memory>

#include "core/BackupService.h"

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTabWidget;

namespace df {

class Database;

class BackupDialog : public QDialog
{
    Q_OBJECT

public:
    explicit BackupDialog(Database *database = nullptr,
                          QWidget *parent = nullptr);
    ~BackupDialog() override;

private:
    void buildUi();
    void run(std::function<BackupResult(const CancelCheck &)> operation,
             const QString &path, const QString &description);
    void showResult(const BackupResult &result);

    Database *m_database{nullptr};
    QTabWidget *m_tabs{nullptr};
    QLineEdit *m_backupPath{nullptr};
    QLineEdit *m_notes{nullptr};
    QLineEdit *m_verifyPath{nullptr};
    QLineEdit *m_restorePath{nullptr};
    QLineEdit *m_restoreDestination{nullptr};
    QLabel *m_status{nullptr};
    QPlainTextEdit *m_details{nullptr};
    QPushButton *m_createButton{nullptr};
    QPushButton *m_verifyButton{nullptr};
    QPushButton *m_restoreButton{nullptr};
    std::shared_ptr<std::atomic_bool> m_cancel;
};

}  // namespace df
