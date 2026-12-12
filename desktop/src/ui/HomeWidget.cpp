#include "ui/HomeWidget.h"

#include <QApplication>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QStyle>
#include <QTableView>
#include <QUrl>
#include <QVBoxLayout>

#include "core/Database.h"
#include "core/RecentFilesModel.h"
#include "core/Settings.h"

namespace df {

HomeWidget::HomeWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(28, 24, 28, 20);
    layout->setSpacing(12);

    auto *titleRow = new QHBoxLayout;
    auto *icon = new QLabel(this);
    icon->setPixmap(QIcon(QStringLiteral(":/icons/docforge.svg")).pixmap(42, 42));
    icon->setFixedSize(48, 48);
    titleRow->addWidget(icon);

    auto *titleColumn = new QVBoxLayout;
    titleColumn->setSpacing(0);
    m_title = new QLabel(this);
    QFont titleFont = m_title->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() + 8);
    titleFont.setBold(true);
    m_title->setFont(titleFont);
    m_subtitle = new QLabel(this);
    m_subtitle->setForegroundRole(QPalette::PlaceholderText);
    titleColumn->addWidget(m_title);
    titleColumn->addWidget(m_subtitle);
    titleRow->addLayout(titleColumn);
    titleRow->addStretch();
    layout->addLayout(titleRow);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(8);
    auto makeButton = [this, actions](QStyle::StandardPixmap icon,
                                      QPushButton **target) {
        auto *button = new QPushButton(this);
        button->setIcon(style()->standardIcon(icon));
        button->setMinimumHeight(32);
        *target = button;
        actions->addWidget(button);
    };
    m_newButton = new QPushButton(this);
    m_newButton->setMinimumHeight(32);
    actions->addWidget(m_newButton);
    makeButton(QStyle::SP_DialogOpenButton, &m_openButton);
    makeButton(QStyle::SP_FileDialogDetailedView, &m_mergeButton);
    makeButton(QStyle::SP_FileDialogContentsView, &m_splitButton);
    makeButton(QStyle::SP_DriveHDIcon, &m_compressButton);
    makeButton(QStyle::SP_FileDialogListView, &m_jobsButton);
    m_organizerButton = new QPushButton(this);
    m_organizerButton->setMinimumHeight(32);
    m_libraryButton = new QPushButton(this);
    m_libraryButton->setMinimumHeight(32);
    m_draftsButton = new QPushButton(this);
    m_draftsButton->setMinimumHeight(32);
    actions->addWidget(m_organizerButton);
    actions->addWidget(m_libraryButton);
    actions->addWidget(m_draftsButton);
    actions->addStretch();
    layout->addLayout(actions);

    auto *recentHeader = new QHBoxLayout;
    m_recentLabel = new QLabel(this);
    QFont sectionFont = m_recentLabel->font();
    sectionFont.setBold(true);
    m_recentLabel->setFont(sectionFont);
    recentHeader->addWidget(m_recentLabel);
    recentHeader->addStretch();
    m_clearButton = new QPushButton(this);
    m_clearButton->setFlat(true);
    recentHeader->addWidget(m_clearButton);
    layout->addLayout(recentHeader);

    m_recentView = new QTableView(this);
    m_model = new RecentFilesModel(this);
    m_recentView->setModel(m_model);
    m_recentView->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_recentView->setSelectionMode(QAbstractItemView::SingleSelection);
    m_recentView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_recentView->setAlternatingRowColors(true);
    m_recentView->verticalHeader()->hide();
    m_recentView->horizontalHeader()->setStretchLastSection(false);
    m_recentView->horizontalHeader()->setSectionResizeMode(
        RecentFilesModel::NameColumn, QHeaderView::ResizeToContents);
    m_recentView->horizontalHeader()->setSectionResizeMode(
        RecentFilesModel::FolderColumn, QHeaderView::Stretch);
    m_recentView->horizontalHeader()->setSectionResizeMode(
        RecentFilesModel::PagesColumn, QHeaderView::ResizeToContents);
    m_recentView->horizontalHeader()->setSectionResizeMode(
        RecentFilesModel::SizeColumn, QHeaderView::ResizeToContents);
    m_recentView->horizontalHeader()->setSectionResizeMode(
        RecentFilesModel::OpenedColumn, QHeaderView::ResizeToContents);
    m_recentView->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(m_recentView, 1);

    m_recentEmpty = new QLabel(this);
    m_recentEmpty->setAlignment(Qt::AlignCenter);
    m_recentEmpty->setForegroundRole(QPalette::PlaceholderText);
    m_recentEmpty->setWordWrap(true);
    layout->addWidget(m_recentEmpty, 1);

    connect(m_newButton, &QPushButton::clicked, this,
            [this] { emit commandRequested(QStringLiteral("new")); });
    connect(m_openButton, &QPushButton::clicked, this,
            [this] { emit commandRequested(QStringLiteral("open")); });
    connect(m_mergeButton, &QPushButton::clicked, this,
            [this] { emit commandRequested(QStringLiteral("merge")); });
    connect(m_splitButton, &QPushButton::clicked, this,
            [this] { emit commandRequested(QStringLiteral("split")); });
    connect(m_compressButton, &QPushButton::clicked, this,
            [this] { emit commandRequested(QStringLiteral("compress")); });
    connect(m_jobsButton, &QPushButton::clicked, this,
            [this] { emit commandRequested(QStringLiteral("jobs")); });
    connect(m_organizerButton, &QPushButton::clicked, this,
            [this] { emit commandRequested(QStringLiteral("organizer")); });
    connect(m_libraryButton, &QPushButton::clicked, this,
            [this] { emit commandRequested(QStringLiteral("library")); });
    connect(m_draftsButton, &QPushButton::clicked, this,
            [this] { emit commandRequested(QStringLiteral("drafts")); });
    connect(m_clearButton, &QPushButton::clicked, this, [this] {
        const auto answer = QMessageBox::question(
            this, tr("Clear recent files"),
            tr("Remove non-favorite items from the recent list? The original files are not affected."));
        if (answer == QMessageBox::Yes && m_database) {
            m_database->clearRecentFiles(true);
            refresh();
        }
    });
    connect(m_recentView, &QTableView::doubleClicked, this,
            [this](const QModelIndex &index) {
                const QString path = m_model->pathAt(index.row());
                if (!path.isEmpty())
                    emit openPathRequested(path);
            });
    connect(m_recentView, &QTableView::customContextMenuRequested, this,
            &HomeWidget::showContextMenu);
    connect(m_model, &RecentFilesModel::filesChanged, this,
            &HomeWidget::updateEmptyState);

    retranslate();
    updateEmptyState();
}

void HomeWidget::setDatabase(Database *database)
{
    m_database = database;
    m_model->setDatabase(database);
    updateEmptyState();
}

void HomeWidget::refresh()
{
    m_model->reload();
    updateEmptyState();
}

void HomeWidget::retranslate()
{
    m_title->setText(tr("DocForge Desktop"));
    m_subtitle->setText(tr("Native, local-first PDF workspace"));
    m_newButton->setText(tr("New document…"));
    m_openButton->setText(tr("Open PDF…"));
    m_mergeButton->setText(tr("Merge"));
    m_splitButton->setText(tr("Split"));
    m_compressButton->setText(tr("Compress"));
    m_jobsButton->setText(tr("Job center"));
    m_organizerButton->setText(tr("Organizer"));
    m_libraryButton->setText(tr("Library"));
    m_draftsButton->setText(tr("Drafts"));
    m_recentLabel->setText(tr("Recent documents"));
    m_clearButton->setText(tr("Clear recent"));
    m_recentEmpty->setText(
        tr("No recent documents yet.\nOpen a PDF or drop it onto the window to begin."));
    if (m_model->rowCount() > 0)
        m_model->reload();
}

void HomeWidget::updateEmptyState()
{
    const bool empty = !m_model || m_model->rowCount() == 0;
    m_recentView->setVisible(!empty);
    m_recentEmpty->setVisible(empty);
}

void HomeWidget::showContextMenu(const QPoint &position)
{
    const QModelIndex index = m_recentView->indexAt(position);
    if (!index.isValid())
        return;
    const int row = index.row();
    const QString path = m_model->pathAt(row);
    QMenu menu(this);
    QAction *open = menu.addAction(tr("Open"));
    QAction *folder = menu.addAction(tr("Open containing folder"));
    QAction *favorite =
        menu.addAction(m_model->isFavorite(row) ? tr("Remove from favorites")
                                                : tr("Add to favorites"));
    menu.addSeparator();
    QAction *remove = menu.addAction(tr("Remove from list"));
    QAction *chosen = menu.exec(m_recentView->viewport()->mapToGlobal(position));
    if (chosen == open) {
        emit openPathRequested(path);
    } else if (chosen == folder) {
        const QString directory = QFileInfo(path).absolutePath();
        QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
    } else if (chosen == favorite) {
        m_model->toggleFavorite(row);
    } else if (chosen == remove) {
        m_model->removeAt(row);
    }
}

}  // namespace df
