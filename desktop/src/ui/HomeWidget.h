#pragma once

#include <QWidget>

class QLabel;
class QPushButton;
class QTableView;
class QToolButton;

namespace df {

class Database;
class RecentFilesModel;

class HomeWidget : public QWidget
{
    Q_OBJECT

public:
    explicit HomeWidget(QWidget *parent = nullptr);

    void setDatabase(Database *database);
    void refresh();
    void retranslate();

signals:
    void commandRequested(const QString &command);
    void openPathRequested(const QString &path);

private:
    void updateEmptyState();
    void showContextMenu(const QPoint &position);

    Database *m_database{nullptr};
    RecentFilesModel *m_model{nullptr};
    QTableView *m_recentView{nullptr};
    QLabel *m_recentEmpty{nullptr};
    QLabel *m_title{nullptr};
    QLabel *m_subtitle{nullptr};
    QLabel *m_recentLabel{nullptr};
    QPushButton *m_newButton{nullptr};
    QPushButton *m_openButton{nullptr};
    QPushButton *m_mergeButton{nullptr};
    QPushButton *m_splitButton{nullptr};
    QPushButton *m_compressButton{nullptr};
    QPushButton *m_jobsButton{nullptr};
    QPushButton *m_organizerButton{nullptr};
    QPushButton *m_libraryButton{nullptr};
    QPushButton *m_draftsButton{nullptr};
    QPushButton *m_clearButton{nullptr};
};

}  // namespace df
