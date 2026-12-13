#pragma once

#include <QDialog>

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

private:
    void buildUi();
    void run(BackupResult (*operation)(const QString &, const QString &),
             const QString &first, const QString &second,
             const QString &description);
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
    bool m_busy{false};
};

}  // namespace df
