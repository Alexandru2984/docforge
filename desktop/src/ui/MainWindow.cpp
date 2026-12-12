#include "ui/MainWindow.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPdfBookmarkModel>
#include <QPdfDocument>
#include <QPdfSearchModel>
#include <QProgressBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>

#include <algorithm>

#include "app/Application.h"
#include "core/Database.h"
#include "core/Settings.h"
#include "pdf/PdfTab.h"
#include "processing/JobManager.h"
#include "ui/DependenciesDialog.h"
#include "ui/DocumentPropertiesDialog.h"
#include "ui/HomeWidget.h"
#include "ui/JobCenterDialog.h"
#include "ui/ToolDialogs.h"

namespace df {
namespace {

bool isPdf(const QString &path)
{
    return QFileInfo(path).suffix().compare(QStringLiteral("pdf"),
                                            Qt::CaseInsensitive) == 0;
}

bool isImage(const QString &path)
{
    static const QStringList suffixes = {
        QStringLiteral("png"),  QStringLiteral("jpg"),  QStringLiteral("jpeg"),
        QStringLiteral("bmp"),  QStringLiteral("tif"),  QStringLiteral("tiff"),
        QStringLiteral("webp"), QStringLiteral("gif"),  QStringLiteral("ppm"),
        QStringLiteral("pgm"),  QStringLiteral("pbm"),  QStringLiteral("pnm"),
    };
    return suffixes.contains(QFileInfo(path).suffix().toLower());
}

QString escaped(const QString &text)
{
    QString value = text;
    value.replace(QLatin1Char('&'), QStringLiteral("&&"));
    return value;
}

}  // namespace

MainWindow::MainWindow(Application &application, QWidget *parent)
    : QMainWindow(parent), m_application(application)
{
    setAcceptDrops(true);
    setMinimumSize(900, 600);
    setWindowIcon(QIcon(QStringLiteral(":/icons/docforge.svg")));

    m_jobs = new JobManager(application.database(), Capabilities::detect(), this);

    createActions();
    createMenus();
    createToolBars();
    createDocks();
    createStatusBar();
    addHomeTab();
    restoreSettings();
    updateAppearanceMenu();

    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);
    m_tabs->tabBar()->setTabButton(0, QTabBar::RightSide, nullptr);
    m_tabs->tabBar()->setTabButton(0, QTabBar::LeftSide, nullptr);

    connect(m_tabs, &QTabWidget::currentChanged, this,
            [this](int) { updateTabState(); });
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);

    connect(m_jobs, &JobManager::jobAdded, this,
            [this](quint64) { updateJobStatus(); });
    connect(m_jobs, &JobManager::jobChanged, this,
            [this](quint64) { updateJobStatus(); });
    connect(m_jobs, &JobManager::jobFinished, this, [this](quint64 id) {
        updateJobStatus();
        const JobInfo info = m_jobs->job(id);
        if (info.state == JobState::Succeeded) {
            statusBar()->showMessage(
                info.outputs.isEmpty()
                    ? tr("Job completed.")
                    : tr("Job completed: %1 file(s) written to %2")
                          .arg(info.outputs.size())
                          .arg(info.outputDir),
                15000);
        } else if (info.state == JobState::Failed) {
            QApplication::alert(this);
            statusBar()->showMessage(
                tr("Job failed: %1").arg(info.message.isEmpty()
                                             ? tr("the operation failed")
                                             : info.message),
                20000);
        } else if (info.state == JobState::Canceled) {
            statusBar()->showMessage(tr("Job canceled."), 8000);
        }
    });

    retranslateUi();
    updateTabState();
}

MainWindow::~MainWindow() = default;

void MainWindow::showWarning(const QString &text)
{
    if (!text.isEmpty())
        statusBar()->showMessage(text, 20000);
}

void MainWindow::createActions()
{
    auto standardIcon = [this](QStyle::StandardPixmap pixmap) {
        return style()->standardIcon(pixmap);
    };

    m_openAction = new QAction(this);
    m_openAction->setShortcut(QKeySequence::Open);
    m_openAction->setIcon(standardIcon(QStyle::SP_DialogOpenButton));
    connect(m_openAction, &QAction::triggered, this, &MainWindow::openFileDialog);

    m_openImagesAction = new QAction(this);
    connect(m_openImagesAction, &QAction::triggered, this,
            [this] { openImagesToPdfDialog(); });

    m_closeTabAction = new QAction(this);
    m_closeTabAction->setShortcut(QKeySequence::Close);
    m_closeTabAction->setIcon(standardIcon(QStyle::SP_DialogCloseButton));
    connect(m_closeTabAction, &QAction::triggered, this, [this] {
        closeTab(m_tabs->currentIndex());
    });

    m_quitAction = new QAction(this);
    m_quitAction->setShortcut(QKeySequence::Quit);
    m_quitAction->setMenuRole(QAction::QuitRole);
    connect(m_quitAction, &QAction::triggered, this, &QWidget::close);

    m_clearRecentAction = new QAction(this);
    connect(m_clearRecentAction, &QAction::triggered, this, [this] {
        if (Database *database = m_application.database()) {
            database->clearRecentFiles(true);
            if (m_home)
                m_home->refresh();
            updateRecentMenu();
        }
    });

    m_copyAction = new QAction(this);
    m_copyAction->setShortcut(QKeySequence::Copy);
    connect(m_copyAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->view()->copySelection();
    });

    m_findAction = new QAction(this);
    m_findAction->setShortcut(QKeySequence::Find);
    connect(m_findAction, &QAction::triggered, this, [this] {
        m_searchEdit->setFocus(Qt::ShortcutFocusReason);
        m_searchEdit->selectAll();
    });

    m_findNextAction = new QAction(this);
    m_findNextAction->setShortcut(QKeySequence::FindNext);
    connect(m_findNextAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->nextSearchResult();
    });

    m_findPreviousAction = new QAction(this);
    m_findPreviousAction->setShortcut(QKeySequence::FindPrevious);
    connect(m_findPreviousAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->previousSearchResult();
    });

    m_zoomInAction = new QAction(this);
    m_zoomInAction->setShortcut(QKeySequence::ZoomIn);
    connect(m_zoomInAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->view()->zoomIn();
    });

    m_zoomOutAction = new QAction(this);
    m_zoomOutAction->setShortcut(QKeySequence::ZoomOut);
    connect(m_zoomOutAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->view()->zoomOut();
    });

    m_fitWidthAction = new QAction(this);
    connect(m_fitWidthAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->view()->setZoomMode(PdfView::ZoomMode::FitWidth);
    });

    m_fitPageAction = new QAction(this);
    connect(m_fitPageAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->view()->setZoomMode(PdfView::ZoomMode::FitPage);
    });

    m_rotateLeftAction = new QAction(this);
    m_rotateLeftAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Left")));
    connect(m_rotateLeftAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->view()->rotateView(-90);
    });

    m_rotateRightAction = new QAction(this);
    m_rotateRightAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Right")));
    connect(m_rotateRightAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->view()->rotateView(90);
    });

    m_singlePageAction = new QAction(this);
    m_singlePageAction->setCheckable(true);
    m_multiPageAction = new QAction(this);
    m_multiPageAction->setCheckable(true);
    auto *pageModeGroup = new QActionGroup(this);
    pageModeGroup->setExclusive(true);
    pageModeGroup->addAction(m_singlePageAction);
    pageModeGroup->addAction(m_multiPageAction);
    m_multiPageAction->setChecked(true);
    connect(pageModeGroup, &QActionGroup::triggered, this, [this](QAction *action) {
        PdfTab *tab = currentTab();
        if (!tab)
            return;
        tab->view()->setPageMode(action == m_singlePageAction
                                     ? PdfView::PageMode::SinglePage
                                     : PdfView::PageMode::MultiPage);
    });

    m_thumbnailsAction = new QAction(this);
    m_thumbnailsAction->setCheckable(true);
    m_thumbnailsAction->setChecked(Settings::showThumbnails());
    connect(m_thumbnailsAction, &QAction::toggled, this, [this](bool checked) {
        Settings::setShowThumbnails(checked);
        if (PdfTab *tab = currentTab())
            tab->setThumbnailsVisible(checked);
    });

    m_outlineAction = new QAction(this);
    m_outlineAction->setCheckable(true);
    m_outlineAction->setChecked(Settings::showOutline());
    connect(m_outlineAction, &QAction::toggled, this, [this](bool checked) {
        Settings::setShowOutline(checked);
        if (m_outlineDock)
            m_outlineDock->setVisible(checked && currentTab() != nullptr);
    });

    m_themeGroup = new QActionGroup(this);
    m_themeGroup->setExclusive(true);
    auto makeThemeAction = [this](ThemeMode mode) {
        auto *action = new QAction(this);
        action->setCheckable(true);
        action->setData(int(mode));
        m_themeGroup->addAction(action);
        return action;
    };
    m_systemThemeAction = makeThemeAction(ThemeMode::System);
    m_lightThemeAction = makeThemeAction(ThemeMode::Light);
    m_darkThemeAction = makeThemeAction(ThemeMode::Dark);
    connect(m_themeGroup, &QActionGroup::triggered, this, [this](QAction *action) {
        m_application.setTheme(ThemeMode(action->data().toInt()));
        updateAppearanceMenu();
        updateTabState();
    });

    m_languageGroup = new QActionGroup(this);
    m_languageGroup->setExclusive(true);
    auto makeLanguageAction = [this](const QString &language) {
        auto *action = new QAction(this);
        action->setCheckable(true);
        action->setData(language);
        m_languageGroup->addAction(action);
        return action;
    };
    m_systemLanguageAction = makeLanguageAction(QStringLiteral("system"));
    m_englishAction = makeLanguageAction(QStringLiteral("en"));
    m_romanianAction = makeLanguageAction(QStringLiteral("ro"));
    connect(m_languageGroup, &QActionGroup::triggered, this,
            [this](QAction *action) {
                m_application.setLanguage(action->data().toString());
                updateAppearanceMenu();
            });

    m_mergeAction = new QAction(this);
    connect(m_mergeAction, &QAction::triggered, this,
            [this] { openMergeDialog(currentInputs()); });
    m_splitAction = new QAction(this);
    connect(m_splitAction, &QAction::triggered, this, &MainWindow::openSplitDialog);
    m_extractAction = new QAction(this);
    connect(m_extractAction, &QAction::triggered, this,
            [this] { openPagesDialog(OperationKind::ExtractPages); });
    m_removeAction = new QAction(this);
    connect(m_removeAction, &QAction::triggered, this,
            [this] { openPagesDialog(OperationKind::RemovePages); });
    m_reorderAction = new QAction(this);
    connect(m_reorderAction, &QAction::triggered, this,
            &MainWindow::openReorderDialog);
    m_rotatePagesAction = new QAction(this);
    connect(m_rotatePagesAction, &QAction::triggered, this,
            &MainWindow::openRotateDialog);
    m_reverseAction = new QAction(this);
    connect(m_reverseAction, &QAction::triggered, this,
            [this] { runSimpleTool(OperationKind::ReversePages); });
    m_oddEvenAction = new QAction(this);
    connect(m_oddEvenAction, &QAction::triggered, this,
            [this] { runSimpleTool(OperationKind::OddEven); });
    m_blankAction = new QAction(this);
    connect(m_blankAction, &QAction::triggered, this, &MainWindow::openBlankDialog);
    m_compressAction = new QAction(this);
    connect(m_compressAction, &QAction::triggered, this,
            &MainWindow::openCompressDialog);
    m_textAction = new QAction(this);
    connect(m_textAction, &QAction::triggered, this,
            [this] { runSimpleTool(OperationKind::PdfToText); });
    m_imagesAction = new QAction(this);
    connect(m_imagesAction, &QAction::triggered, this,
            &MainWindow::openRenderImagesDialog);
    m_imagesToPdfAction = new QAction(this);
    connect(m_imagesToPdfAction, &QAction::triggered, this,
            [this] { openImagesToPdfDialog(); });
    m_metadataAction = new QAction(this);
    connect(m_metadataAction, &QAction::triggered, this,
            &MainWindow::openMetadataDialog);
    m_stripMetadataAction = new QAction(this);
    connect(m_stripMetadataAction, &QAction::triggered, this,
            [this] { runSimpleTool(OperationKind::MetadataStrip); });
    m_repairAction = new QAction(this);
    connect(m_repairAction, &QAction::triggered, this,
            [this] { runSimpleTool(OperationKind::Repair); });
    m_linearizeAction = new QAction(this);
    connect(m_linearizeAction, &QAction::triggered, this,
            [this] { runSimpleTool(OperationKind::Linearize); });
    m_jobsAction = new QAction(this);
    connect(m_jobsAction, &QAction::triggered, this, &MainWindow::showJobCenter);
    m_dependenciesAction = new QAction(this);
    connect(m_dependenciesAction, &QAction::triggered, this,
            &MainWindow::showDependencies);
    m_propertiesAction = new QAction(this);
    connect(m_propertiesAction, &QAction::triggered, this,
            &MainWindow::showProperties);
    m_aboutAction = new QAction(this);
    connect(m_aboutAction, &QAction::triggered, this, &MainWindow::showAbout);
    m_aboutQtAction = new QAction(this);
    connect(m_aboutQtAction, &QAction::triggered, this, [this] {
        QMessageBox::aboutQt(this);
    });

    const QList<QPair<QAction *, const char *>> namedActions = {
        {m_openAction, "OpenAction"},
        {m_closeTabAction, "CloseTabAction"},
        {m_copyAction, "CopyAction"},
        {m_findAction, "FindAction"},
        {m_zoomInAction, "ZoomInAction"},
        {m_zoomOutAction, "ZoomOutAction"},
        {m_fitWidthAction, "FitWidthAction"},
        {m_fitPageAction, "FitPageAction"},
        {m_rotateLeftAction, "RotateLeftAction"},
        {m_rotateRightAction, "RotateRightAction"},
        {m_singlePageAction, "SinglePageAction"},
        {m_multiPageAction, "MultiPageAction"},
        {m_thumbnailsAction, "ThumbnailsAction"},
        {m_outlineAction, "OutlineAction"},
        {m_mergeAction, "MergeAction"},
        {m_splitAction, "SplitAction"},
        {m_compressAction, "CompressAction"},
        {m_jobsAction, "JobsAction"},
        {m_propertiesAction, "PropertiesAction"},
    };
    for (const auto &[action, name] : namedActions)
        action->setObjectName(QString::fromLatin1(name));
}

void MainWindow::createMenus()
{
    m_fileMenu = menuBar()->addMenu(QString());
    m_fileMenu->addAction(m_openAction);
    m_fileMenu->addAction(m_openImagesAction);
    m_recentMenu = m_fileMenu->addMenu(QString());
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_propertiesAction);
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_closeTabAction);
    m_fileMenu->addAction(m_quitAction);
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::updateRecentMenu);

    m_editMenu = menuBar()->addMenu(QString());
    m_editMenu->addAction(m_copyAction);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_findAction);
    m_editMenu->addAction(m_findNextAction);
    m_editMenu->addAction(m_findPreviousAction);

    m_viewMenu = menuBar()->addMenu(QString());
    m_viewMenu->addAction(m_zoomInAction);
    m_viewMenu->addAction(m_zoomOutAction);
    m_viewMenu->addAction(m_fitWidthAction);
    m_viewMenu->addAction(m_fitPageAction);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_rotateLeftAction);
    m_viewMenu->addAction(m_rotateRightAction);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_singlePageAction);
    m_viewMenu->addAction(m_multiPageAction);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_thumbnailsAction);
    m_viewMenu->addAction(m_outlineAction);
    m_viewMenu->addSeparator();
    m_themeMenu = m_viewMenu->addMenu(QString());
    m_themeMenu->addAction(m_systemThemeAction);
    m_themeMenu->addAction(m_lightThemeAction);
    m_themeMenu->addAction(m_darkThemeAction);
    m_languageMenu = m_viewMenu->addMenu(QString());
    m_languageMenu->addAction(m_systemLanguageAction);
    m_languageMenu->addAction(m_englishAction);
    m_languageMenu->addAction(m_romanianAction);

    m_toolsMenu = menuBar()->addMenu(QString());
    m_toolsMenu->addAction(m_mergeAction);
    m_toolsMenu->addAction(m_splitAction);
    m_toolsMenu->addAction(m_extractAction);
    m_toolsMenu->addAction(m_removeAction);
    m_toolsMenu->addAction(m_reorderAction);
    m_toolsMenu->addAction(m_rotatePagesAction);
    m_toolsMenu->addAction(m_reverseAction);
    m_toolsMenu->addAction(m_oddEvenAction);
    m_toolsMenu->addAction(m_blankAction);
    m_toolsMenu->addAction(m_compressAction);
    m_toolsMenu->addSeparator();
    m_toolsMenu->addAction(m_textAction);
    m_toolsMenu->addAction(m_imagesAction);
    m_toolsMenu->addAction(m_imagesToPdfAction);
    m_toolsMenu->addSeparator();
    m_toolsMenu->addAction(m_metadataAction);
    m_toolsMenu->addAction(m_stripMetadataAction);
    m_toolsMenu->addSeparator();
    m_toolsMenu->addAction(m_repairAction);
    m_toolsMenu->addAction(m_linearizeAction);
    m_toolsMenu->addSeparator();
    m_toolsMenu->addAction(m_jobsAction);
    m_toolsMenu->addAction(m_dependenciesAction);

    m_helpMenu = menuBar()->addMenu(QString());
    m_helpMenu->addAction(m_aboutAction);
    m_helpMenu->addAction(m_aboutQtAction);
}

void MainWindow::createToolBars()
{
    m_searchTimer = new QTimer(this);
    m_searchTimer->setSingleShot(true);
    m_searchTimer->setInterval(250);

    m_mainToolBar = addToolBar(QString());
    m_mainToolBar->setObjectName(QStringLiteral("MainToolBar"));
    m_mainToolBar->setMovable(false);
    m_mainToolBar->setIconSize(QSize(20, 20));
    m_mainToolBar->addAction(m_openAction);
    m_mainToolBar->addSeparator();

    auto *previousPage = new QToolButton(m_mainToolBar);
    previousPage->setText(QStringLiteral("◀"));
    previousPage->setAutoRaise(true);
    previousPage->setToolTip(tr("Previous page"));
    connect(previousPage, &QToolButton::clicked, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->view()->goToPage(tab->view()->currentPage() - 1);
    });
    m_mainToolBar->addWidget(previousPage);

    m_pageSpin = new QSpinBox(m_mainToolBar);
    m_pageSpin->setObjectName(QStringLiteral("PageSpin"));
    m_pageSpin->setRange(1, 1);
    m_pageSpin->setAlignment(Qt::AlignRight);
    m_pageSpin->setFixedWidth(70);
    m_pageSpin->setToolTip(tr("Go to page"));
    connect(m_pageSpin, &QSpinBox::valueChanged, this, [this](int value) {
        if (PdfTab *tab = currentTab())
            tab->view()->goToPage(value - 1);
    });
    m_mainToolBar->addWidget(m_pageSpin);

    m_pageTotal = new QLabel(m_mainToolBar);
    m_pageTotal->setMinimumWidth(70);
    m_mainToolBar->addWidget(m_pageTotal);

    auto *nextPage = new QToolButton(m_mainToolBar);
    nextPage->setText(QStringLiteral("▶"));
    nextPage->setAutoRaise(true);
    nextPage->setToolTip(tr("Next page"));
    connect(nextPage, &QToolButton::clicked, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->view()->goToPage(tab->view()->currentPage() + 1);
    });
    m_mainToolBar->addWidget(nextPage);
    m_mainToolBar->addSeparator();

    m_zoomCombo = new QComboBox(m_mainToolBar);
    m_zoomCombo->setObjectName(QStringLiteral("ZoomCombo"));
    m_zoomCombo->setEditable(true);
    m_zoomCombo->setInsertPolicy(QComboBox::NoInsert);
    m_zoomCombo->setMinimumWidth(120);
    m_zoomCombo->addItem(QString(), -1);
    m_zoomCombo->addItem(QString(), -2);
    for (int percent : {50, 75, 100, 125, 150, 200, 300, 400})
        m_zoomCombo->addItem(QStringLiteral("%1%").arg(percent), percent);
    connect(m_zoomCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        if (!m_zoomCombo || m_zoomCombo->currentIndex() < 0)
            return;
        PdfTab *tab = currentTab();
        if (!tab)
            return;
        const int data = m_zoomCombo->currentData().toInt();
        if (data == -1)
            tab->view()->setZoomMode(PdfView::ZoomMode::FitWidth);
        else if (data == -2)
            tab->view()->setZoomMode(PdfView::ZoomMode::FitPage);
        else if (data > 0)
            tab->view()->setZoomFactor(data / 100.0);
    });
    connect(m_zoomCombo->lineEdit(), &QLineEdit::editingFinished, this, [this] {
        PdfTab *tab = currentTab();
        if (!tab)
            return;
        QString text = m_zoomCombo->currentText().trimmed().toLower();
        text.remove(QLatin1Char('%'));
        if (m_zoomCombo->currentText().contains(QStringLiteral("fit"),
                                                Qt::CaseInsensitive)) {
            if (text.contains(QStringLiteral("page")))
                tab->view()->setZoomMode(PdfView::ZoomMode::FitPage);
            else
                tab->view()->setZoomMode(PdfView::ZoomMode::FitWidth);
            return;
        }
        bool ok = false;
        const double percent = text.toDouble(&ok);
        if (ok)
            tab->view()->setZoomFactor(std::clamp(percent, 10.0, 800.0) / 100.0);
        else
            updateZoomUi();
    });
    m_mainToolBar->addWidget(m_zoomCombo);
    m_mainToolBar->addSeparator();

    m_searchEdit = new QLineEdit(m_mainToolBar);
    m_searchEdit->setObjectName(QStringLiteral("SearchEdit"));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setMaximumWidth(260);
    m_searchEdit->setMinimumWidth(160);
    m_mainToolBar->addWidget(m_searchEdit);
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this] {
        m_searchTimer->start();
    });
    connect(m_searchEdit, &QLineEdit::returnPressed, this, [this] {
        m_searchTimer->stop();
        if (PdfTab *tab = currentTab()) {
            tab->search(m_searchEdit->text());
            tab->nextSearchResult();
        }
    });
    m_searchEdit->installEventFilter(this);

    m_searchPrevious = new QToolButton(m_mainToolBar);
    m_searchPrevious->setText(QStringLiteral("‹"));
    m_searchPrevious->setAutoRaise(true);
    connect(m_searchPrevious, &QToolButton::clicked, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->previousSearchResult();
    });
    m_mainToolBar->addWidget(m_searchPrevious);

    m_searchNext = new QToolButton(m_mainToolBar);
    m_searchNext->setText(QStringLiteral("›"));
    m_searchNext->setAutoRaise(true);
    connect(m_searchNext, &QToolButton::clicked, this, [this] {
        if (PdfTab *tab = currentTab())
            tab->nextSearchResult();
    });
    m_mainToolBar->addWidget(m_searchNext);

    m_searchCount = new QLabel(m_mainToolBar);
    m_searchCount->setObjectName(QStringLiteral("SearchCount"));
    m_searchCount->setMinimumWidth(100);
    m_mainToolBar->addWidget(m_searchCount);

    connect(m_searchTimer, &QTimer::timeout, this, [this] {
        if (PdfTab *tab = currentTab()) {
            const QString text = m_searchEdit->text();
            if (text.trimmed().isEmpty())
                m_searchCount->clear();
            else
                m_searchCount->setText(tr("Searching…"));
            tab->search(text);
        }
    });
}

void MainWindow::createDocks()
{
    m_outlineDock = new QDockWidget(this);
    m_outlineDock->setObjectName(QStringLiteral("OutlineDock"));
    m_outlineDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_outlineView = new QTreeView(m_outlineDock);
    m_outlineView->setHeaderHidden(true);
    m_outlineView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_outlineView->setUniformRowHeights(true);
    m_outlineDock->setWidget(m_outlineView);
    addDockWidget(Qt::LeftDockWidgetArea, m_outlineDock);
    connect(m_outlineView, &QTreeView::clicked, this, [this](const QModelIndex &index) {
        PdfTab *tab = currentTab();
        if (!tab || !index.isValid())
            return;
        const int page =
            index.data(int(QPdfBookmarkModel::Role::Page)).toInt();
        const QPointF location =
            index.data(int(QPdfBookmarkModel::Role::Location)).toPointF();
        if (page >= 0)
            tab->view()->goToLocation(page, location);
    });
    m_outlineDock->setVisible(Settings::showOutline());
}

void MainWindow::createStatusBar()
{
    m_statusPage = new QLabel(this);
    m_statusZoom = new QLabel(this);
    m_jobProgress = new QProgressBar(this);
    m_jobProgress->setRange(0, 100);
    m_jobProgress->setValue(0);
    m_jobProgress->setFixedWidth(180);
    m_jobProgress->setTextVisible(true);
    m_jobProgress->hide();
    statusBar()->addPermanentWidget(m_statusPage);
    statusBar()->addPermanentWidget(m_statusZoom);
    statusBar()->addPermanentWidget(m_jobProgress);
}

void MainWindow::addHomeTab()
{
    m_home = new HomeWidget(this);
    m_home->setDatabase(m_application.database());
    connect(m_home, &HomeWidget::openPathRequested, this,
            [this](const QString &path) { openPaths({path}); });
    connect(m_home, &HomeWidget::commandRequested, this,
            [this](const QString &command) {
                if (command == QLatin1String("open"))
                    openFileDialog();
                else if (command == QLatin1String("merge"))
                    openMergeDialog(currentInputs());
                else if (command == QLatin1String("split"))
                    openSplitDialog();
                else if (command == QLatin1String("compress"))
                    openCompressDialog();
                else if (command == QLatin1String("jobs"))
                    showJobCenter();
            });
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("MainTabs"));
    m_tabs->addTab(m_home, tr("Home"));
    setCentralWidget(m_tabs);
}

PdfTab *MainWindow::currentTab() const
{
    return qobject_cast<PdfTab *>(m_tabs ? m_tabs->currentWidget() : nullptr);
}

void MainWindow::openPaths(const QStringList &paths)
{
    QStringList pdfs;
    QStringList images;
    QStringList unsupported;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (!info.isFile())
            continue;
        if (isPdf(path))
            pdfs.append(info.absoluteFilePath());
        else if (isImage(path))
            images.append(info.absoluteFilePath());
        else
            unsupported.append(path);
    }
    for (const QString &path : pdfs)
        openPdf(path);
    if (!images.isEmpty())
        openImagesToPdfDialog(images);
    if (!unsupported.isEmpty()) {
        QMessageBox::warning(
            this, tr("Unsupported files"),
            tr("These files cannot be opened:\n%1\n\nOpen PDF documents or images.")
                .arg(unsupported.join(QLatin1Char('\n'))));
    }
}

PdfTab *MainWindow::openPdf(const QString &path)
{
    const QString absolute = QFileInfo(path).absoluteFilePath();
    for (int index = 0; index < m_tabs->count(); ++index) {
        auto *existing = qobject_cast<PdfTab *>(m_tabs->widget(index));
        if (existing && existing->filePath() == absolute) {
            m_tabs->setCurrentIndex(index);
            return existing;
        }
    }

    auto *tab = new PdfTab(this);
    QString error;
    if (!tab->openFile(absolute, &error, this)) {
        delete tab;
        QMessageBox::warning(
            this, tr("Cannot open document"),
            tr("%1\n\n%2").arg(QFileInfo(absolute).fileName(), error));
        return nullptr;
    }

    connect(tab, &PdfTab::titleChanged, this, [this, tab] {
        const int index = m_tabs->indexOf(tab);
        if (index >= 0)
            m_tabs->setTabText(index, tab->displayName());
        if (currentTab() == tab)
            setWindowTitle(tr("%1 — DocForge Desktop").arg(tab->displayName()));
    });
    connect(tab, &PdfTab::pageChanged, this, [this, tab](int page) {
        if (currentTab() != tab)
            return;
        if (m_pageSpin) {
            const QSignalBlocker blocker(m_pageSpin);
            m_pageSpin->setValue(page + 1);
        }
        if (m_statusPage) {
            m_statusPage->setText(tr("Page %1 of %2")
                                      .arg(page + 1)
                                      .arg(tab->pageCount()));
        }
    });
    connect(tab, &PdfTab::zoomChanged, this, [this, tab](qreal) {
        if (currentTab() == tab)
            updateZoomUi();
    });
    connect(tab, &PdfTab::selectionChanged, this, [this, tab](bool hasSelection) {
        if (currentTab() == tab)
            m_copyAction->setEnabled(hasSelection);
    });
    connect(tab, &PdfTab::searchCountChanged, this, [this, tab](int count) {
        if (currentTab() != tab)
            return;
        if (m_searchEdit->text().trimmed().isEmpty()) {
            m_searchCount->clear();
        } else if (count == 0) {
            m_searchCount->setText(tr("No matches"));
        } else {
            const int index = tab->view()->currentSearchResult();
            m_searchCount->setText(
                index >= 0 ? tr("%1 of %2").arg(index + 1).arg(count)
                           : tr("%1 matches").arg(count));
        }
    });
    connect(tab, &PdfTab::searchIndexChanged, this,
            [this, tab](int index, int count) {
                if (currentTab() != tab || count <= 0 || index < 0)
                    return;
                m_searchCount->setText(tr("%1 of %2").arg(index + 1).arg(count));
            });
    connect(tab, &PdfTab::externalLinkActivated, this, [this](const QUrl &url) {
        const QString scheme = url.scheme().toLower();
        if (scheme == QLatin1String("http") || scheme == QLatin1String("https") ||
            scheme == QLatin1String("mailto")) {
            QDesktopServices::openUrl(url);
        } else {
            statusBar()->showMessage(
                tr("Blocked external link: %1").arg(url.toString()), 8000);
        }
    });
    connect(tab, &PdfTab::internalLinkActivated, this,
            [this, tab](int page, const QPointF &location) {
                tab->view()->goToLocation(page, location);
            });

    const int index = m_tabs->addTab(tab, tab->displayName());
    m_tabs->setCurrentIndex(index);
    tab->setThumbnailsVisible(Settings::showThumbnails());

    if (Database *database = m_application.database())
        database->addRecentFile(tab->filePath(), tab->pageCount());
    if (m_home)
        m_home->refresh();
    updateRecentMenu();
    updateTabState();
    return tab;
}

void MainWindow::closeTab(int index)
{
    if (!m_tabs || index <= 0)
        return;
    QWidget *widget = m_tabs->widget(index);
    m_tabs->removeTab(index);
    if (widget)
        widget->deleteLater();
    if (m_tabs->currentIndex() == 0)
        setWindowTitle(tr("DocForge Desktop"));
    updateTabState();
}

void MainWindow::updateTabState()
{
    PdfTab *tab = currentTab();
    const bool hasDocument = tab && tab->hasDocument();

    const QList<QAction *> documentActions = {
        m_splitAction,     m_extractAction,   m_removeAction,
        m_reorderAction,   m_rotatePagesAction, m_reverseAction,
        m_oddEvenAction,   m_blankAction,     m_compressAction,
        m_textAction,      m_imagesAction,    m_metadataAction,
        m_stripMetadataAction, m_repairAction, m_linearizeAction,
        m_propertiesAction, m_singlePageAction, m_multiPageAction,
        m_zoomInAction,    m_zoomOutAction,   m_fitWidthAction,
        m_fitPageAction,   m_rotateLeftAction, m_rotateRightAction,
        m_findAction,      m_findNextAction,  m_findPreviousAction,
    };
    for (QAction *action : documentActions)
        action->setEnabled(hasDocument);

    m_copyAction->setEnabled(hasDocument && tab->view()->hasSelection());
    m_closeTabAction->setEnabled(tab != nullptr);
    if (m_searchEdit)
        m_searchEdit->setEnabled(hasDocument);
    if (m_pageSpin) {
        m_pageSpin->setEnabled(hasDocument);
        m_zoomCombo->setEnabled(hasDocument);
        m_searchPrevious->setEnabled(hasDocument);
        m_searchNext->setEnabled(hasDocument);
    }

    if (!hasDocument) {
        if (m_pageSpin) {
            const QSignalBlocker blocker(m_pageSpin);
            m_pageSpin->setRange(1, 1);
            m_pageSpin->setValue(1);
        }
        if (m_pageTotal)
            m_pageTotal->clear();
        if (m_statusPage)
            m_statusPage->clear();
        if (m_statusZoom)
            m_statusZoom->clear();
        if (m_searchCount)
            m_searchCount->clear();
        setWindowTitle(tr("DocForge Desktop"));
    } else {
        if (m_pageSpin) {
            const QSignalBlocker blocker(m_pageSpin);
            m_pageSpin->setRange(1, tab->pageCount());
            m_pageSpin->setValue(tab->view()->currentPage() + 1);
        }
        if (m_pageTotal)
            m_pageTotal->setText(tr("of %1").arg(tab->pageCount()));
        if (m_statusPage) {
            m_statusPage->setText(
                tr("Page %1 of %2")
                    .arg(tab->view()->currentPage() + 1)
                    .arg(tab->pageCount()));
        }
        setWindowTitle(tr("%1 — DocForge Desktop").arg(tab->displayName()));
        updateZoomUi();
        updateSearchUi();
        const bool single = tab->view()->pageMode() == PdfView::PageMode::SinglePage;
        m_singlePageAction->setChecked(single);
        m_multiPageAction->setChecked(!single);
        {
            const QSignalBlocker blocker(m_thumbnailsAction);
            m_thumbnailsAction->setChecked(tab->thumbnailsVisible());
        }
    }

    updateOutlineForTab();
}

void MainWindow::updateOutlineForTab()
{
    if (!m_outlineDock || !m_outlineView)
        return;
    PdfTab *tab = currentTab();
    if (!tab || !tab->bookmarkModel()) {
        m_outlineView->setModel(nullptr);
        m_outlineView->setEnabled(false);
        m_outlineDock->setVisible(false);
        return;
    }
    m_outlineView->setModel(tab->bookmarkModel());
    m_outlineView->setEnabled(true);
    m_outlineView->expandAll();
    m_outlineDock->setVisible(m_outlineAction->isChecked());
}

void MainWindow::updateSearchUi()
{
    PdfTab *tab = currentTab();
    if (!m_searchEdit)
        return;
    const QSignalBlocker blocker(m_searchEdit);
    if (!tab) {
        m_searchEdit->clear();
        m_searchCount->clear();
        return;
    }
    const QString text = tab->searchModel() ? tab->searchModel()->searchString()
                                            : QString();
    m_searchEdit->setText(text);
    if (text.trimmed().isEmpty()) {
        m_searchCount->clear();
    } else {
        const int count = tab->searchCount();
        m_searchCount->setText(count > 0 ? tr("%1 matches").arg(count)
                                         : tr("No matches"));
    }
}

void MainWindow::updateZoomUi()
{
    if (!m_zoomCombo)
        return;
    PdfTab *tab = currentTab();
    if (!tab) {
        if (m_statusZoom)
            m_statusZoom->clear();
        return;
    }
    const qreal zoom = tab->view()->zoomFactor();
    const QSignalBlocker blocker(m_zoomCombo);
    const auto mode = tab->view()->zoomMode();
    if (mode == PdfView::ZoomMode::FitWidth) {
        const int index = m_zoomCombo->findData(-1);
        if (index >= 0)
            m_zoomCombo->setCurrentIndex(index);
    } else if (mode == PdfView::ZoomMode::FitPage) {
        const int index = m_zoomCombo->findData(-2);
        if (index >= 0)
            m_zoomCombo->setCurrentIndex(index);
    } else {
        m_zoomCombo->setCurrentIndex(-1);
        m_zoomCombo->setEditText(QStringLiteral("%1%").arg(qRound(zoom * 100)));
    }
    if (m_statusZoom)
        m_statusZoom->setText(QStringLiteral("%1%").arg(qRound(zoom * 100)));
}

void MainWindow::updateRecentMenu()
{
    if (!m_recentMenu)
        return;
    m_recentMenu->clear();
    Database *database = m_application.database();
    if (!database) {
        QAction *unavailable = m_recentMenu->addAction(tr("History is unavailable"));
        unavailable->setEnabled(false);
        return;
    }
    const QList<RecentFile> recent = database->recentFiles(12);
    if (recent.isEmpty()) {
        QAction *empty = m_recentMenu->addAction(tr("No recent documents"));
        empty->setEnabled(false);
        return;
    }
    for (const RecentFile &file : recent) {
        QString text = escaped(file.displayName);
        if (file.favorite)
            text += QStringLiteral("  ★");
        if (file.missing)
            text += tr(" (missing)");
        QAction *action = m_recentMenu->addAction(text);
        action->setToolTip(file.path);
        action->setEnabled(!file.missing);
        const QString path = file.path;
        connect(action, &QAction::triggered, this,
                [this, path] { openPaths({path}); });
    }
    m_recentMenu->addSeparator();
    m_recentMenu->addAction(m_clearRecentAction);
}

void MainWindow::openFileDialog()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Open PDF documents"), Settings::lastDirectory(),
        tr("PDF documents (*.pdf);;All files (*)"));
    if (files.isEmpty())
        return;
    Settings::setLastDirectory(QFileInfo(files.front()).absolutePath());
    openPaths(files);
}

QStringList MainWindow::currentInputs() const
{
    PdfTab *tab = currentTab();
    return tab ? QStringList{tab->filePath()} : QStringList();
}

PdfTab *MainWindow::requirePdfTab()
{
    PdfTab *tab = currentTab();
    if (!tab || !tab->hasDocument()) {
        QMessageBox::information(this, tr("No document"),
                                 tr("Open a PDF document first."));
        return nullptr;
    }
    return tab;
}

void MainWindow::runSimpleTool(OperationKind kind)
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    SimpleOperationDialog dialog(kind, tab->filePath(), this);
    if (dialog.exec() == QDialog::Accepted)
        submitRequest(dialog.request());
}

void MainWindow::openMergeDialog(const QStringList &inputs)
{
    MergeDialog dialog(inputs, this);
    if (dialog.exec() == QDialog::Accepted)
        submitRequest(dialog.request());
}

void MainWindow::openSplitDialog()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    SplitDialog dialog(tab->filePath(), tab->pageCount(), this);
    if (dialog.exec() == QDialog::Accepted)
        submitRequest(dialog.request());
}

void MainWindow::openPagesDialog(OperationKind kind)
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    PagesDialog dialog(kind, tab->filePath(), tab->pageCount(), this);
    if (dialog.exec() == QDialog::Accepted)
        submitRequest(dialog.request());
}

void MainWindow::openReorderDialog()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    ReorderDialog dialog(tab->filePath(), tab->pageCount(), this);
    if (dialog.exec() == QDialog::Accepted)
        submitRequest(dialog.request());
}

void MainWindow::openRotateDialog()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    RotateDialog dialog(tab->filePath(), tab->pageCount(), this);
    if (dialog.exec() == QDialog::Accepted)
        submitRequest(dialog.request());
}

void MainWindow::openBlankDialog()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    BlankDialog dialog(tab->filePath(), tab->pageCount(), this);
    if (dialog.exec() == QDialog::Accepted)
        submitRequest(dialog.request());
}

void MainWindow::openCompressDialog()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    CompressDialog dialog(tab->filePath(), this);
    if (dialog.exec() == QDialog::Accepted)
        submitRequest(dialog.request());
}

void MainWindow::openRenderImagesDialog()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    RenderImagesDialog dialog(tab->filePath(), tab->pageCount(), this);
    if (dialog.exec() == QDialog::Accepted)
        submitRequest(dialog.request());
}

void MainWindow::openImagesToPdfDialog(const QStringList &inputs)
{
    ImagesToPdfDialog dialog(inputs, this);
    if (dialog.exec() == QDialog::Accepted)
        submitRequest(dialog.request());
}

void MainWindow::openMetadataDialog()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    QVariantMap values;
    values.insert(QStringLiteral("title"),
                  tab->metaData(QPdfDocument::MetaDataField::Title));
    values.insert(QStringLiteral("author"),
                  tab->metaData(QPdfDocument::MetaDataField::Author));
    values.insert(QStringLiteral("subject"),
                  tab->metaData(QPdfDocument::MetaDataField::Subject));
    values.insert(QStringLiteral("keywords"),
                  tab->metaData(QPdfDocument::MetaDataField::Keywords));
    values.insert(QStringLiteral("creator"),
                  tab->metaData(QPdfDocument::MetaDataField::Creator));
    values.insert(QStringLiteral("producer"),
                  tab->metaData(QPdfDocument::MetaDataField::Producer));
    MetadataDialog dialog(tab->filePath(), values, this);
    if (dialog.exec() == QDialog::Accepted)
        submitRequest(dialog.request());
}

void MainWindow::submitRequest(const ToolRequest &request)
{
    if (!m_jobs || request.inputs.isEmpty())
        return;
    const quint64 id = m_jobs->submit(request.operation, request.inputs,
                                      request.outputDir, request.baseName);
    if (id == 0) {
        QMessageBox::warning(
            this, tr("Job queue is full"),
            tr("Wait for the current jobs to finish before starting another one."));
        return;
    }
    statusBar()->showMessage(
        tr("Queued %1. Processing runs locally in the background.")
            .arg(operationTitle(request.operation.kind)),
        10000);
    updateJobStatus();
}

void MainWindow::showJobCenter()
{
    auto *dialog = new JobCenterDialog(m_jobs, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &JobCenterDialog::openOutputRequested, this,
            [this](const QString &path) { openPaths({path}); });
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void MainWindow::showDependencies()
{
    Capabilities capabilities = Capabilities::detect();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    capabilities.probeVersions(1200);
    QApplication::restoreOverrideCursor();
    DependenciesDialog dialog(std::move(capabilities), this);
    dialog.exec();
}

void MainWindow::showProperties()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    DocumentPropertiesDialog dialog(tab, this);
    dialog.exec();
}

void MainWindow::showAbout()
{
    QMessageBox::about(
        this, tr("About DocForge Desktop"),
        tr("<h3>DocForge Desktop %1</h3>"
           "<p>A native, local-first PDF workspace for Linux, Windows and macOS.</p>"
           "<p>Documents are processed on this computer. There are no accounts, "
           "no telemetry and no automatic uploads.</p>"
           "<p>Built with Qt %2 and qpdf.</p>")
            .arg(m_application.version(), QString::fromLatin1(qVersion())));
}

void MainWindow::updateJobStatus()
{
    if (!m_jobs || !m_jobProgress)
        return;
    int active = 0;
    bool hasRunning = false;
    int runningProgress = -1;
    for (const JobInfo &info : m_jobs->jobs()) {
        if (info.state == JobState::Queued || info.state == JobState::Running)
            ++active;
        if (info.state == JobState::Running) {
            hasRunning = true;
            runningProgress = info.progress;
        }
    }
    if (active == 0) {
        m_jobProgress->hide();
        return;
    }
    m_jobProgress->show();
    if (hasRunning && runningProgress >= 0) {
        m_jobProgress->setRange(0, 100);
        m_jobProgress->setValue(runningProgress);
    } else {
        m_jobProgress->setRange(0, 0);
    }
}

void MainWindow::updateAppearanceMenu()
{
    const ThemeMode theme = m_application.theme();
    m_systemThemeAction->setChecked(theme == ThemeMode::System);
    m_lightThemeAction->setChecked(theme == ThemeMode::Light);
    m_darkThemeAction->setChecked(theme == ThemeMode::Dark);
    const QString language = m_application.language();
    m_systemLanguageAction->setChecked(language == QLatin1String("system"));
    m_englishAction->setChecked(language == QLatin1String("en"));
    m_romanianAction->setChecked(language == QLatin1String("ro"));
}

void MainWindow::restoreSettings()
{
    const QByteArray geometry = Settings::windowGeometry();
    if (!geometry.isEmpty())
        restoreGeometry(geometry);
    const QByteArray state = Settings::windowState();
    if (!state.isEmpty())
        restoreState(state, 1);
}

void MainWindow::retranslateUi()
{
    m_fileMenu->setTitle(tr("&File"));
    m_editMenu->setTitle(tr("&Edit"));
    m_viewMenu->setTitle(tr("&View"));
    m_toolsMenu->setTitle(tr("&Tools"));
    m_helpMenu->setTitle(tr("&Help"));
    m_recentMenu->setTitle(tr("Open &recent"));

    m_openAction->setText(tr("&Open PDF…"));
    m_openImagesAction->setText(tr("Create PDF from &images…"));
    m_closeTabAction->setText(tr("&Close tab"));
    m_quitAction->setText(tr("&Quit"));
    m_clearRecentAction->setText(tr("Clear recent list"));
    m_copyAction->setText(tr("&Copy selection"));
    m_findAction->setText(tr("&Find…"));
    m_findNextAction->setText(tr("Find &next"));
    m_findPreviousAction->setText(tr("Find &previous"));

    m_zoomInAction->setText(tr("Zoom &in"));
    m_zoomOutAction->setText(tr("Zoom &out"));
    m_fitWidthAction->setText(tr("Fit &width"));
    m_fitPageAction->setText(tr("Fit &page"));
    m_rotateLeftAction->setText(tr("Rotate view left"));
    m_rotateRightAction->setText(tr("Rotate view right"));
    m_singlePageAction->setText(tr("Single page"));
    m_multiPageAction->setText(tr("Continuous pages"));
    m_thumbnailsAction->setText(tr("Show &thumbnails"));
    m_outlineAction->setText(tr("Show document &outline"));
    m_themeMenu->setTitle(tr("&Theme"));
    m_systemThemeAction->setText(tr("Use system theme"));
    m_lightThemeAction->setText(tr("Light"));
    m_darkThemeAction->setText(tr("Dark"));
    m_languageMenu->setTitle(tr("&Language"));
    m_systemLanguageAction->setText(tr("Use system language"));
    m_englishAction->setText(tr("English"));
    m_romanianAction->setText(tr("Romanian"));

    m_mergeAction->setText(tr("&Merge PDFs…"));
    m_splitAction->setText(tr("S&plit…"));
    m_extractAction->setText(tr("&Extract pages…"));
    m_removeAction->setText(tr("&Remove pages…"));
    m_reorderAction->setText(tr("Re&order pages…"));
    m_rotatePagesAction->setText(tr("&Rotate pages…"));
    m_reverseAction->setText(tr("Reverse page order…"));
    m_oddEvenAction->setText(tr("Separate odd and even pages…"));
    m_blankAction->setText(tr("Insert &blank pages…"));
    m_compressAction->setText(tr("&Compress…"));
    m_textAction->setText(tr("Extract &text…"));
    m_imagesAction->setText(tr("Pages to &images…"));
    m_imagesToPdfAction->setText(tr("&Images to PDF…"));
    m_metadataAction->setText(tr("Edit &metadata…"));
    m_stripMetadataAction->setText(tr("Remove metadata…"));
    m_repairAction->setText(tr("&Repair PDF…"));
    m_linearizeAction->setText(tr("&Linearize PDF…"));
    m_jobsAction->setText(tr("&Job center"));
    m_dependenciesAction->setText(tr("Local &tools…"));
    m_propertiesAction->setText(tr("Document &properties…"));
    m_aboutAction->setText(tr("&About DocForge Desktop"));
    m_aboutQtAction->setText(tr("About &Qt"));

    m_mainToolBar->setWindowTitle(tr("Main"));
    m_outlineDock->setWindowTitle(tr("Outline"));
    m_searchEdit->setPlaceholderText(tr("Search document"));
    m_searchPrevious->setToolTip(tr("Previous match"));
    m_searchNext->setToolTip(tr("Next match"));
    if (m_zoomCombo->count() >= 2) {
        m_zoomCombo->setItemText(0, tr("Fit width"));
        m_zoomCombo->setItemText(1, tr("Fit page"));
    }
    if (m_tabs && m_tabs->count() > 0)
        m_tabs->setTabText(0, tr("Home"));
    if (m_home)
        m_home->retranslate();
    updateAppearanceMenu();
    updateTabState();
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_searchEdit && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape) {
            if (!m_searchEdit->text().isEmpty()) {
                m_searchEdit->clear();
                if (PdfTab *tab = currentTab())
                    tab->search(QString());
            } else if (PdfTab *tab = currentTab()) {
                tab->view()->setFocus(Qt::ShortcutFocusReason);
            }
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslateUi();
    QMainWindow::changeEvent(event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    QStringList paths;
    for (const QUrl &url : event->mimeData()->urls()) {
        if (url.isLocalFile())
            paths.append(url.toLocalFile());
    }
    if (!paths.isEmpty()) {
        event->acceptProposedAction();
        openPaths(paths);
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_jobs && m_jobs->hasActiveJobs()) {
        const auto answer = QMessageBox::question(
            this, tr("Jobs are running"),
            tr("Background jobs are still running. Quit and cancel them?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
        m_jobs->cancelAll();
    }
    Settings::setWindowGeometry(saveGeometry());
    Settings::setWindowState(saveState());
    Settings::sync();
    QMainWindow::closeEvent(event);
}

}  // namespace df
