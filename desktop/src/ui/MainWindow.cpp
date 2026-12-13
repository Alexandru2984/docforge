#include "ui/PageOrganizerDialog.h"
#include "ui/MainWindow.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDesktopServices>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QFileInfo>
#include <QHeaderView>
#include <QJsonDocument>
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
#include "app/Icons.h"
#include "core/AppPaths.h"
#include "core/Database.h"
#include "core/DocumentLifecycle.h"
#include "core/Settings.h"
#include "editor/EditorDocument.h"
#include "editor/EditorExport.h"
#include "editor/EditorInspector.h"
#include "editor/EditorLayers.h"
#include "editor/EditorOverlay.h"
#include "pdf/PdfTab.h"
#include "processing/JobManager.h"
#include "processing/ReconstructionService.h"
#include "ui/DependenciesDialog.h"
#include "ui/AnnotationDialog.h"
#include "ui/AnnotationManagerDialog.h"
#include "ui/DocumentPropertiesDialog.h"
#include "ui/BatchDialog.h"
#include "ui/CommandPaletteDialog.h"
#include "ui/AttachmentManagerDialog.h"
#include "ui/ImageEditDialog.h"
#include "ui/BackupDialog.h"
#include "ui/PdfaValidationDialog.h"
#include "ui/PrintDialog.h"
#include "ui/DocumentToolsDialog.h"
#include "ui/FormDialog.h"
#include "ui/TechnicalInspectorDialog.h"
#include "ui/WorkflowStudioDialog.h"
#include "ui/TrashDialog.h"
#include "ui/VersionHistoryDialog.h"
#include "ui/DraftsDialog.h"
#include "ui/HomeWidget.h"
#include "ui/LibraryWidget.h"
#include "ui/NewDocumentDialog.h"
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
    m_lifecycle = std::make_unique<DocumentLifecycle>(application.database());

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
    for (int index = 0; index < m_tabs->count(); ++index) {
        if (!qobject_cast<PdfTab *>(m_tabs->widget(index))) {
            m_tabs->tabBar()->setTabButton(index, QTabBar::RightSide, nullptr);
            m_tabs->tabBar()->setTabButton(index, QTabBar::LeftSide, nullptr);
        }
    }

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

MainWindow::~MainWindow()
{
    disconnect(m_jobs, nullptr, this, nullptr);
    m_jobs->shutdown();
}

void MainWindow::activateEditorForCurrentTab()
{
    if (currentTab() && currentTab()->hasDocument())
        m_editModeAction->setChecked(true);
}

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
        applyIcons();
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

    m_editModeAction = new QAction(this);
    m_editModeAction->setCheckable(true);
    m_editModeAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
    connect(m_editModeAction, &QAction::toggled, this, &MainWindow::toggleEditorMode);

    m_exportEditedAction = new QAction(this);
    m_exportEditedAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")));
    connect(m_exportEditedAction, &QAction::triggered, this,
            &MainWindow::exportEditedPdf);

    m_nativeTextAction = new QAction(this);
    m_nativeTextAction->setCheckable(true);
    connect(m_nativeTextAction, &QAction::toggled, this,
            &MainWindow::toggleNativeText);

    m_undoAction = new QAction(this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    connect(m_undoAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab(); tab && tab->editorActive() &&
                                      tab->editor()->undo()) {
            updateEditorUi();
        }
    });
    m_redoAction = new QAction(this);
    m_redoAction->setShortcut(QKeySequence::Redo);
    connect(m_redoAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab(); tab && tab->editorActive() &&
                                      tab->editor()->redo()) {
            updateEditorUi();
        }
    });

    m_insertImageAction = new QAction(this);
    connect(m_insertImageAction, &QAction::triggered, this,
            &MainWindow::insertImageObject);

    m_organizerAction = new QAction(this);
    connect(m_organizerAction, &QAction::triggered, this,
            &MainWindow::openPageOrganizer);

    m_draftsAction = new QAction(this);
    connect(m_draftsAction, &QAction::triggered, this,
            &MainWindow::openDraftsDialog);

    m_newDocumentAction = new QAction(this);
    connect(m_newDocumentAction, &QAction::triggered, this,
            &MainWindow::openNewDocument);

    m_annotateAction = new QAction(this);
    connect(m_annotateAction, &QAction::triggered, this,
            &MainWindow::openAnnotationDialog);

    m_manageAnnotationsAction = new QAction(this);
    connect(m_manageAnnotationsAction, &QAction::triggered, this,
            &MainWindow::manageAnnotations);

    m_documentToolsAction = new QAction(this);
    connect(m_documentToolsAction, &QAction::triggered, this,
            &MainWindow::openDocumentTools);
    m_workflowAction = new QAction(this);
    connect(m_workflowAction, &QAction::triggered, this,
            &MainWindow::openWorkflowStudio);
    m_batchAction = new QAction(this);
    connect(m_batchAction, &QAction::triggered, this,
            &MainWindow::openBatchDialog);
    m_versionHistoryAction = new QAction(this);
    connect(m_versionHistoryAction, &QAction::triggered, this,
            &MainWindow::openVersionHistory);
    m_trashAction = new QAction(this);
    connect(m_trashAction, &QAction::triggered, this,
            &MainWindow::openTrash);
    m_backupAction = new QAction(this);
    connect(m_backupAction, &QAction::triggered, this,
            &MainWindow::openBackupDialog);
    m_pdfaValidationAction = new QAction(this);
    connect(m_pdfaValidationAction, &QAction::triggered, this,
            &MainWindow::openPdfaValidation);
    m_printAction = new QAction(this);
    m_printAction->setShortcut(QKeySequence::Print);
    connect(m_printAction, &QAction::triggered, this,
            &MainWindow::openPrintDialog);
    m_attachmentsAction = new QAction(this);
    connect(m_attachmentsAction, &QAction::triggered, this,
            &MainWindow::openAttachmentManager);
    m_imageEditAction = new QAction(this);
    connect(m_imageEditAction, &QAction::triggered, this,
            &MainWindow::openImageEditor);
    m_commandPaletteAction = new QAction(this);
    m_commandPaletteAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+K")));
    connect(m_commandPaletteAction, &QAction::triggered, this,
            &MainWindow::openCommandPalette);
    m_rulersAction = new QAction(this);
    m_rulersAction->setCheckable(true);
    m_rulersAction->setChecked(Settings::editorShowRulers());
    connect(m_rulersAction, &QAction::toggled, this,
            [this](bool value) {
                Settings::setEditorShowRulers(value);
                applyEditorAids();
            });
    m_gridAction = new QAction(this);
    m_gridAction->setCheckable(true);
    m_gridAction->setChecked(Settings::editorShowGrid());
    connect(m_gridAction, &QAction::toggled, this, [this](bool value) {
        Settings::setEditorShowGrid(value);
        applyEditorAids();
    });
    m_snapGridAction = new QAction(this);
    m_snapGridAction->setCheckable(true);
    m_snapGridAction->setChecked(Settings::editorSnapGrid());
    connect(m_snapGridAction, &QAction::toggled, this, [this](bool value) {
        Settings::setEditorSnapGrid(value);
        applyEditorAids();
    });
    m_snapObjectsAction = new QAction(this);
    m_snapObjectsAction->setCheckable(true);
    m_snapObjectsAction->setChecked(Settings::editorSnapObjects());
    connect(m_snapObjectsAction, &QAction::toggled, this, [this](bool value) {
        Settings::setEditorSnapObjects(value);
        applyEditorAids();
    });
    m_editorUnitGroup = new QActionGroup(this);
    m_editorUnitGroup->setExclusive(true);
    for (const QString &unit :
         {QStringLiteral("pt"), QStringLiteral("mm"), QStringLiteral("cm"),
          QStringLiteral("in")}) {
        auto *action = new QAction(this);
        action->setCheckable(true);
        action->setData(unit);
        action->setChecked(Settings::editorUnit() == unit);
        m_editorUnitGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, unit] {
            Settings::setEditorUnit(unit);
            applyEditorAids();
        });
    }
    m_formAction = new QAction(this);
    connect(m_formAction, &QAction::triggered, this,
            &MainWindow::openFormDialog);
    m_technicalInspectorAction = new QAction(this);
    connect(m_technicalInspectorAction, &QAction::triggered, this,
            &MainWindow::openTechnicalInspector);

    m_reconstructAction = new QAction(this);
    connect(m_reconstructAction, &QAction::triggered, this,
            &MainWindow::reconstructFlowingDocument);

    m_resetWorkspaceAction = new QAction(this);
    connect(m_resetWorkspaceAction, &QAction::triggered, this,
            &MainWindow::resetWorkspace);

    m_duplicatePageObjectAction = new QAction(this);
    connect(m_duplicatePageObjectAction, &QAction::triggered, this, [this] {
        PdfTab *tab = currentTab();
        if (!tab || !tab->editorActive())
            return;
        EditorDocument *document = tab->editor();
        const int next = document->activePage() + 1;
        if (next < document->pageCount())
            document->duplicateToPage(next);
        else
            document->duplicateSelected();
    });

    m_groupAction = new QAction(this);
    connect(m_groupAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab(); tab && tab->editorActive())
            tab->editor()->groupSelected();
    });
    m_ungroupAction = new QAction(this);
    connect(m_ungroupAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab(); tab && tab->editorActive())
            tab->editor()->ungroupSelected();
    });
    m_lockAction = new QAction(this);
    m_lockAction->setCheckable(true);
    connect(m_lockAction, &QAction::toggled, this, [this](bool locked) {
        if (PdfTab *tab = currentTab(); tab && tab->editorActive())
            tab->editor()->setLocked(locked);
    });
    m_visibleAction = new QAction(this);
    m_visibleAction->setCheckable(true);
    m_visibleAction->setChecked(true);
    connect(m_visibleAction, &QAction::toggled, this, [this](bool visible) {
        if (PdfTab *tab = currentTab(); tab && tab->editorActive())
            tab->editor()->setVisible(visible);
    });
    m_frontAction = new QAction(this);
    connect(m_frontAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab(); tab && tab->editorActive())
            tab->editor()->bringSelectedToFront();
    });
    m_backAction = new QAction(this);
    connect(m_backAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab(); tab && tab->editorActive())
            tab->editor()->sendSelectedToBack();
    });

    const auto makeAlignAction = [this](EditorAlign align) {
        auto *action = new QAction(this);
        connect(action, &QAction::triggered, this, [this, align] {
            if (PdfTab *tab = currentTab(); tab && tab->editorActive())
                tab->editor()->alignSelected(align);
        });
        return action;
    };
    m_alignLeftAction = makeAlignAction(EditorAlign::Left);
    m_alignCenterAction = makeAlignAction(EditorAlign::HorizontalCenter);
    m_alignRightAction = makeAlignAction(EditorAlign::Right);
    m_alignTopAction = makeAlignAction(EditorAlign::Top);
    m_alignMiddleAction = makeAlignAction(EditorAlign::VerticalCenter);
    m_alignBottomAction = makeAlignAction(EditorAlign::Bottom);
    m_distributeHAction = new QAction(this);
    connect(m_distributeHAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab(); tab && tab->editorActive())
            tab->editor()->distributeSelected(true);
    });
    m_distributeVAction = new QAction(this);
    connect(m_distributeVAction, &QAction::triggered, this, [this] {
        if (PdfTab *tab = currentTab(); tab && tab->editorActive())
            tab->editor()->distributeSelected(false);
    });

    m_toolGroup = new QActionGroup(this);
    m_toolGroup->setExclusive(true);
    const auto makeToolAction = [this](EditorOverlay::Tool tool) {
        auto *action = new QAction(this);
        action->setCheckable(true);
        action->setData(int(tool));
        m_toolGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, tool] {
            setEditorTool(tool);
        });
        return action;
    };
    m_selectToolAction = makeToolAction(EditorOverlay::Tool::Select);
    m_textToolAction = makeToolAction(EditorOverlay::Tool::Text);
    m_rectToolAction = makeToolAction(EditorOverlay::Tool::Rectangle);
    m_ellipseToolAction = makeToolAction(EditorOverlay::Tool::Ellipse);
    m_lineToolAction = makeToolAction(EditorOverlay::Tool::Line);
    m_inkToolAction = makeToolAction(EditorOverlay::Tool::Ink);
    m_highlightToolAction = makeToolAction(EditorOverlay::Tool::Highlight);
    m_stampToolAction = makeToolAction(EditorOverlay::Tool::Stamp);
    m_selectToolAction->setChecked(true);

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
        {m_editModeAction, "EditModeAction"},
        {m_exportEditedAction, "ExportEditedAction"},
        {m_nativeTextAction, "NativeTextAction"},
        {m_insertImageAction, "InsertImageAction"},
        {m_organizerAction, "OrganizerAction"},
        {m_documentToolsAction, "DocumentToolsAction"},
        {m_workflowAction, "WorkflowStudioAction"},
        {m_batchAction, "BatchAction"},
        {m_versionHistoryAction, "VersionHistoryAction"},
        {m_trashAction, "TrashAction"},
        {m_backupAction, "BackupAction"},
        {m_pdfaValidationAction, "PdfaValidationAction"},
        {m_printAction, "PrintAction"},
        {m_attachmentsAction, "AttachmentsAction"},
        {m_imageEditAction, "ExistingImagesAction"},
        {m_commandPaletteAction, "CommandPaletteAction"},
        {m_rulersAction, "RulersAction"},
        {m_gridAction, "GridAction"},
        {m_snapGridAction, "SnapGridAction"},
        {m_snapObjectsAction, "SnapObjectsAction"},
        {m_formAction, "FormAction"},
        {m_technicalInspectorAction, "TechnicalInspectorAction"},
        {m_groupAction, "GroupAction"},
        {m_ungroupAction, "UngroupAction"},
        {m_alignLeftAction, "AlignLeftAction"},
        {m_alignCenterAction, "AlignCenterAction"},
        {m_alignRightAction, "AlignRightAction"},
        {m_alignTopAction, "AlignTopAction"},
        {m_alignMiddleAction, "AlignMiddleAction"},
        {m_alignBottomAction, "AlignBottomAction"},
        {m_distributeHAction, "DistributeHAction"},
        {m_distributeVAction, "DistributeVAction"},
        {m_frontAction, "FrontAction"},
        {m_backAction, "BackAction"},
        {m_lockAction, "LockObjectAction"},
        {m_visibleAction, "VisibleObjectAction"},
        {m_undoAction, "UndoAction"},
        {m_redoAction, "RedoAction"},
        {m_exportEditedAction, "ExportEditedAction"},
        {m_newDocumentAction, "NewDocumentAction"},
        {m_annotateAction, "AnnotateAction"},
        {m_manageAnnotationsAction, "ManageAnnotationsAction"},
        {m_reconstructAction, "ReconstructAction"},
        {m_resetWorkspaceAction, "ResetWorkspaceAction"},
        {m_selectToolAction, "SelectToolAction"},
    };
    for (const auto &[action, name] : namedActions)
        action->setObjectName(QString::fromLatin1(name));
}

void MainWindow::createMenus()
{
    m_fileMenu = menuBar()->addMenu(QString());
    m_fileMenu->addAction(m_newDocumentAction);
    m_fileMenu->addAction(m_openAction);
    m_fileMenu->addAction(m_openImagesAction);
    m_fileMenu->addAction(m_draftsAction);
    m_recentMenu = m_fileMenu->addMenu(QString());
    m_fileMenu->addAction(m_printAction);
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_propertiesAction);
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_closeTabAction);
    m_fileMenu->addAction(m_quitAction);
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::updateRecentMenu);

    m_editMenu = menuBar()->addMenu(QString());
    m_editMenu->addAction(m_undoAction);
    m_editMenu->addAction(m_redoAction);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_editModeAction);
    m_editMenu->addAction(m_nativeTextAction);
    m_editMenu->addAction(m_insertImageAction);
    m_editMenu->addAction(m_duplicatePageObjectAction);
    m_editMenu->addAction(m_exportEditedAction);
    m_editMenu->addAction(m_reconstructAction);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_copyAction);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_findAction);
    m_editMenu->addAction(m_findNextAction);
    m_editMenu->addAction(m_findPreviousAction);

    m_objectMenu = m_editMenu->addMenu(QString());
    m_objectMenu->addAction(m_groupAction);
    m_objectMenu->addAction(m_ungroupAction);
    m_objectMenu->addSeparator();
    m_objectMenu->addAction(m_lockAction);
    m_objectMenu->addAction(m_visibleAction);
    m_objectMenu->addSeparator();
    m_objectMenu->addAction(m_frontAction);
    m_objectMenu->addAction(m_backAction);
    m_objectMenu->addSeparator();
    m_objectMenu->addAction(m_alignLeftAction);
    m_objectMenu->addAction(m_alignCenterAction);
    m_objectMenu->addAction(m_alignRightAction);
    m_objectMenu->addAction(m_alignTopAction);
    m_objectMenu->addAction(m_alignMiddleAction);
    m_objectMenu->addAction(m_alignBottomAction);
    m_objectMenu->addSeparator();
    m_objectMenu->addAction(m_distributeHAction);
    m_objectMenu->addAction(m_distributeVAction);

    m_viewMenu = menuBar()->addMenu(QString());
    m_viewMenu->addAction(m_commandPaletteAction);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_zoomInAction);
    m_viewMenu->addAction(m_zoomOutAction);
    m_viewMenu->addAction(m_fitWidthAction);
    m_viewMenu->addAction(m_fitPageAction);
    m_viewMenu->addSeparator();
    auto *aidMenu = m_viewMenu->addMenu(tr("Editor &aids"));
    aidMenu->addAction(m_rulersAction);
    aidMenu->addAction(m_gridAction);
    aidMenu->addAction(m_snapGridAction);
    aidMenu->addAction(m_snapObjectsAction);
    auto *unitMenu = aidMenu->addMenu(tr("&Units"));
    unitMenu->addActions(m_editorUnitGroup->actions());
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
    m_toolsMenu->addAction(m_workflowAction);
    m_toolsMenu->addAction(m_batchAction);
    m_toolsMenu->addAction(m_versionHistoryAction);
    m_toolsMenu->addAction(m_trashAction);
    m_toolsMenu->addAction(m_backupAction);
    m_toolsMenu->addAction(m_pdfaValidationAction);
    m_toolsMenu->addAction(m_attachmentsAction);
    m_toolsMenu->addAction(m_imageEditAction);
    m_toolsMenu->addAction(m_documentToolsAction);
    m_toolsMenu->addAction(m_formAction);
    m_toolsMenu->addAction(m_technicalInspectorAction);
    m_toolsMenu->addAction(m_annotateAction);
    m_toolsMenu->addAction(m_organizerAction);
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

    addToolBarBreak();
    m_commandBar = addToolBar(QString());
    m_commandBar->setObjectName(QStringLiteral("CommandBar"));
    m_commandBar->setMovable(false);
    m_commandBar->setIconSize(QSize(18, 18));
    const auto addCommandMenu = [this](const QString &title) {
        auto *button = new QToolButton(m_commandBar);
        button->setText(title);
        button->setPopupMode(QToolButton::InstantPopup);
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        auto *menu = new QMenu(button);
        button->setMenu(menu);
        m_commandBar->addWidget(button);
        return menu;
    };
    QMenu *homeMenu = addCommandMenu(tr("Home"));
    homeMenu->addAction(m_newDocumentAction);
    homeMenu->addAction(m_openAction);
    homeMenu->addAction(m_insertImageAction);
    homeMenu->addSeparator();
    homeMenu->addAction(m_mergeAction);
    homeMenu->addAction(m_splitAction);
    homeMenu->addAction(m_compressAction);
    homeMenu->addAction(m_jobsAction);
    QMenu *editMenu = addCommandMenu(tr("Edit"));
    editMenu->addAction(m_editModeAction);
    editMenu->addAction(m_nativeTextAction);
    editMenu->addAction(m_undoAction);
    editMenu->addAction(m_redoAction);
    editMenu->addSeparator();
    editMenu->addAction(m_insertImageAction);
    editMenu->addAction(m_exportEditedAction);
    editMenu->addMenu(m_objectMenu);
    QMenu *organizeMenu = addCommandMenu(tr("Organize"));
    organizeMenu->addAction(m_organizerAction);
    organizeMenu->addSeparator();
    organizeMenu->addAction(m_reorderAction);
    organizeMenu->addAction(m_rotatePagesAction);
    organizeMenu->addAction(m_extractAction);
    organizeMenu->addAction(m_removeAction);
    organizeMenu->addAction(m_blankAction);
    organizeMenu->addSeparator();
    organizeMenu->addAction(m_reverseAction);
    organizeMenu->addAction(m_oddEvenAction);
    QMenu *convertMenu = addCommandMenu(tr("Convert"));
    convertMenu->addAction(m_textAction);
    convertMenu->addAction(m_imagesAction);
    convertMenu->addAction(m_imagesToPdfAction);
    QMenu *reviewMenu = addCommandMenu(tr("Review"));
    reviewMenu->addAction(m_annotateAction);
    reviewMenu->addAction(m_manageAnnotationsAction);
    reviewMenu->addAction(m_nativeTextAction);
    reviewMenu->addAction(m_reconstructAction);
    reviewMenu->addAction(m_highlightToolAction);
    reviewMenu->addAction(m_stampToolAction);
    reviewMenu->addAction(m_propertiesAction);
    QMenu *toolsMenu = addCommandMenu(tr("Tools"));
    toolsMenu->addAction(m_workflowAction);
    toolsMenu->addAction(m_batchAction);
    toolsMenu->addAction(m_documentToolsAction);
    toolsMenu->addAction(m_formAction);
    toolsMenu->addAction(m_technicalInspectorAction);
    toolsMenu->addAction(m_organizerAction);
    toolsMenu->addAction(m_draftsAction);
    toolsMenu->addSeparator();
    toolsMenu->addAction(m_jobsAction);
    toolsMenu->addAction(m_dependenciesAction);
    toolsMenu->addSeparator();
    toolsMenu->addAction(m_exportEditedAction);

    addToolBarBreak();
    m_editToolBar = addToolBar(QString());
    m_editToolBar->setObjectName(QStringLiteral("EditToolBar"));
    m_editToolBar->setMovable(false);
    m_editToolBar->setIconSize(QSize(18, 18));
    m_editToolBar->addAction(m_undoAction);
    m_editToolBar->addAction(m_redoAction);
    m_editToolBar->addSeparator();
    for (QAction *action : {m_selectToolAction, m_textToolAction, m_rectToolAction,
                            m_ellipseToolAction, m_lineToolAction, m_inkToolAction,
                            m_highlightToolAction, m_stampToolAction})
        m_editToolBar->addAction(action);
    m_editToolBar->addSeparator();
    m_editToolBar->addAction(m_insertImageAction);
    m_editToolBar->addAction(m_nativeTextAction);
    m_editToolBar->addSeparator();
    m_editToolBar->addAction(m_groupAction);
    m_editToolBar->addAction(m_ungroupAction);
    m_editToolBar->addAction(m_frontAction);
    m_editToolBar->addAction(m_backAction);
    m_editToolBar->addSeparator();
    m_editToolBar->addAction(m_exportEditedAction);
    m_editToolBar->setVisible(false);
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

    m_inspector = new EditorInspector(this);
    m_inspectorDock = new QDockWidget(this);
    m_inspectorDock->setObjectName(QStringLiteral("InspectorDock"));
    m_inspectorDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_inspectorDock->setWidget(m_inspector);
    m_inspectorDock->setMinimumWidth(360);
    addDockWidget(Qt::RightDockWidgetArea, m_inspectorDock);
    m_inspectorDock->hide();

    m_layers = new EditorLayers(this);
    m_layersDock = new QDockWidget(this);
    m_layersDock->setObjectName(QStringLiteral("LayersDock"));
    m_layersDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_layersDock->setWidget(m_layers);
    addDockWidget(Qt::RightDockWidgetArea, m_layersDock);
    m_layersDock->hide();
    tabifyDockWidget(m_inspectorDock, m_layersDock);
    m_inspectorDock->raise();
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
                else if (command == QLatin1String("organizer"))
                    openPageOrganizer();
                else if (command == QLatin1String("library") && m_tabs)
                    m_tabs->setCurrentIndex(1);
                else if (command == QLatin1String("drafts"))
                    openDraftsDialog();
            });
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("MainTabs"));
    m_tabs->addTab(m_home, tr("Home"));
    m_library = new LibraryWidget(this);
    connect(m_library, &LibraryWidget::versionHistoryRequested, this,
            [this](qint64 id) {
                VersionHistoryDialog dialog(m_application.database(),
                                            m_lifecycle.get(), m_jobs, id, this);
                connect(&dialog, &VersionHistoryDialog::openPathRequested, this,
                        [this](const QString &path) { openPaths({path}); });
                connect(&dialog, &VersionHistoryDialog::libraryChanged, this,
                        [this] { m_library->refresh(); });
                dialog.exec();
            });
    connect(m_library, &LibraryWidget::trashRequested, this, [this](qint64 id) {
        QString error;
        if (!m_lifecycle->trashDocument(id, &error)) {
            showWarning(error);
            return;
        }
        m_library->refresh();
        statusBar()->showMessage(tr("Document moved to trash."), 8000);
    });
    m_library->setDatabase(m_application.database());
    connect(m_library, &LibraryWidget::openPathRequested, this,
            [this](const QString &path) { openPaths({path}); });
    m_tabs->addTab(m_library, tr("Library"));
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

PdfTab *MainWindow::openPdf(const QString &path, bool offerDraft)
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

    connect(tab, &PdfTab::editorModifiedChanged, this, [this, tab](bool) {
        updateTabTitle(tab);
        if (currentTab() == tab)
            updateEditorUi();
        scheduleEditorDraft(tab);
    });
    connect(tab, &PdfTab::editorActiveChanged, this, [this, tab](bool) {
        if (currentTab() == tab)
            updateEditorUi();
    });
    connect(tab->editorOverlay(), &EditorOverlay::toolChanged, this,
            [this, tab](EditorOverlay::Tool tool) {
                if (currentTab() != tab)
                    return;
                const QList<QPair<QAction *, EditorOverlay::Tool>> tools = {
                    {m_selectToolAction, EditorOverlay::Tool::Select},
                    {m_textToolAction, EditorOverlay::Tool::Text},
                    {m_rectToolAction, EditorOverlay::Tool::Rectangle},
                    {m_ellipseToolAction, EditorOverlay::Tool::Ellipse},
                    {m_lineToolAction, EditorOverlay::Tool::Line},
                    {m_inkToolAction, EditorOverlay::Tool::Ink},
                    {m_highlightToolAction, EditorOverlay::Tool::Highlight},
                    {m_stampToolAction, EditorOverlay::Tool::Stamp},
                };
                for (const auto &[action, actionTool] : tools) {
                    if (actionTool == tool) {
                        const QSignalBlocker blocker(action);
                        action->setChecked(true);
                    }
                }
            });
    connect(tab->editorOverlay(), &EditorOverlay::selectionChanged, this, [this, tab] {
        if (currentTab() == tab)
            updateEditorUi();
    });

    const int index = m_tabs->addTab(tab, tab->displayName());
    auto *closeButton = new QToolButton(m_tabs);
    closeButton->setObjectName(QStringLiteral("TabCloseButton"));
    closeButton->setAutoRaise(true);
    closeButton->setIcon(themeIcon(QStringLiteral("close")));
    closeButton->setIconSize(QSize(12, 12));
    closeButton->setToolTip(tr("Close tab"));
    connect(closeButton, &QToolButton::clicked, this, [this, tab] {
        const int tabIndex = m_tabs->indexOf(tab);
        if (tabIndex >= 0)
            closeTab(tabIndex);
    });
    m_tabs->tabBar()->setTabButton(index, QTabBar::RightSide, closeButton);
    m_tabs->setCurrentIndex(index);
    tab->setThumbnailsVisible(Settings::showThumbnails());
    updateTabTitle(tab);

    if (Database *database = m_application.database())
        database->addRecentFile(tab->filePath(), tab->pageCount());

    if (offerDraft) {
        Database *database = m_application.database();
        const DraftRecord draft =
            database ? database->draftForSource(QStringLiteral("editor"),
                                                tab->filePath())
                     : DraftRecord();
        if (draft.id > 0 && QFileInfo::exists(draft.draftPath)) {
            QString detail =
                tr("A saved editor draft exists for this document.");
            if (!draftSourceMatches(draft)) {
                detail += tr("\n\nThe source file changed since the draft was "
                             "saved. The recovered draft may not match it.");
            }
            const auto answer = QMessageBox::question(
                this, tr("Recover draft"),
                detail + tr("\n\nRecover the draft now?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (answer == QMessageBox::Yes) {
                QString error;
                if (tab->editor()->loadFromFile(draft.draftPath, &error)) {
                    tab->editor()->setModified(true);
                    tab->editorOverlay()->refresh();
                    tab->setEditorActive(true);
                } else {
                    QMessageBox::warning(this, tr("Cannot recover draft"), error);
                }
            }
        }
    }
    if (m_home)
        m_home->refresh();
    if (m_library)
        m_library->refresh();
    updateRecentMenu();
    updateTabState();
    return tab;
}

void MainWindow::closeTab(int index)
{
    auto *tab = m_tabs && index >= 0 ? qobject_cast<PdfTab *>(m_tabs->widget(index)) : nullptr;
    if (!tab)
        return;
    if (tab->isEditorModified()) {
        const auto answer = QMessageBox::question(
            this, tr("Unsaved changes"),
            tr("This document has editor changes that are not exported.\n"
               "Save a local draft before closing?"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);
        if (answer == QMessageBox::Cancel)
            return;
        if (answer == QMessageBox::Save && !saveEditorDraft(tab))
            return;
    }
    if (auto *timer = m_draftTimers.take(tab))
        timer->stop();
    m_tabs->removeTab(index);
    tab->deleteLater();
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
        m_printAction,     m_textAction,      m_imagesAction,    m_metadataAction,
        m_stripMetadataAction, m_repairAction, m_linearizeAction,
        m_propertiesAction, m_singlePageAction, m_multiPageAction,
        m_documentToolsAction, m_formAction, m_technicalInspectorAction,
        m_pdfaValidationAction, m_attachmentsAction, m_imageEditAction,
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
    updateEditorUi();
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
    auto *dialog = new JobCenterDialog(m_jobs, m_application.database(), this);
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

void MainWindow::toggleEditorMode(bool active)
{
    PdfTab *tab = currentTab();
    if (!tab || !tab->hasDocument()) {
        const QSignalBlocker blocker(m_editModeAction);
        m_editModeAction->setChecked(false);
        return;
    }
    tab->setEditorActive(active);
    if (active) {
        applyEditorAids();
        m_inspector->setDocument(tab->editor());
        m_layers->setDocument(tab->editor());
        statusBar()->showMessage(
            tr("Editor active. Add text, shapes or images, or edit supported "
               "PDF text."),
            10000);
    } else {
        m_nativeTextAction->setChecked(false);
        tab->editorOverlay()->setNativeTextMode(false);
    }
    updateEditorUi();
}

void MainWindow::updateEditorUi()
{
    PdfTab *tab = currentTab();
    const bool hasDocument = tab && tab->hasDocument();
    const bool editing = hasDocument && tab->editorActive();

    {
        const QSignalBlocker blocker(m_editModeAction);
        m_editModeAction->setEnabled(hasDocument);
        m_editModeAction->setChecked(editing);
    }
    m_editToolBar->setVisible(editing);
    for (QAction *action : {m_rulersAction, m_gridAction, m_snapGridAction,
                            m_snapObjectsAction}) {
        if (action)
            action->setEnabled(editing);
    }
    if (m_editorUnitGroup)
        for (QAction *action : m_editorUnitGroup->actions())
            action->setEnabled(editing);
    if (editing && !m_editorUiActive) {
        m_inspectorDock->show();
        m_layersDock->show();
        m_inspectorDock->raise();
    } else if (!editing && m_editorUiActive) {
        m_inspectorDock->hide();
        m_layersDock->hide();
    }
    m_editorUiActive = editing;

    if (editing) {
        if (m_inspector->property("dfDocument").value<void *>() != tab->editor()) {
            m_inspector->setDocument(tab->editor());
            m_layers->setDocument(tab->editor());
            m_inspector->setProperty("dfDocument", QVariant::fromValue<void *>(tab->editor()));
        }
    } else if (m_inspector->property("dfDocument").isValid()) {
        m_inspector->setDocument(nullptr);
        m_layers->setDocument(nullptr);
        m_inspector->setProperty("dfDocument", QVariant());
    }

    const bool nativeMode = editing && tab->editorOverlay()->nativeTextMode();
    m_nativeTextAction->setEnabled(editing);
    {
        const QSignalBlocker blocker(m_nativeTextAction);
        m_nativeTextAction->setChecked(nativeMode);
    }

    const QList<QAction *> tools = {
        m_selectToolAction, m_textToolAction, m_rectToolAction,
        m_ellipseToolAction, m_lineToolAction, m_inkToolAction,
        m_highlightToolAction, m_stampToolAction,
    };
    for (QAction *action : tools)
        action->setEnabled(editing && !nativeMode);
    if (!editing) {
        m_selectToolAction->setEnabled(false);
        m_editToolBar->setVisible(false);
    }

    EditorDocument *document = editing ? tab->editor() : nullptr;
    const bool hasSelection = document && document->hasSelection();
    const int selectionCount = document ? int(document->selection().size()) : 0;
    m_undoAction->setEnabled(editing && document->canUndo());
    m_redoAction->setEnabled(editing && document->canRedo());
    m_exportEditedAction->setEnabled(
        editing && document &&
        (!document->objects().isEmpty() || !document->replacements().isEmpty()));
    m_insertImageAction->setEnabled(editing);
    m_duplicatePageObjectAction->setEnabled(editing && hasSelection);
    m_groupAction->setEnabled(editing && selectionCount >= 2);
    m_ungroupAction->setEnabled(editing && hasSelection);
    m_lockAction->setEnabled(editing && hasSelection);
    m_visibleAction->setEnabled(editing && hasSelection);
    m_frontAction->setEnabled(editing && hasSelection);
    m_backAction->setEnabled(editing && hasSelection);
    for (QAction *action :
         {m_alignLeftAction, m_alignCenterAction, m_alignRightAction,
          m_alignTopAction, m_alignMiddleAction, m_alignBottomAction})
        action->setEnabled(editing && selectionCount >= 2);
    m_distributeHAction->setEnabled(editing && selectionCount >= 3);
    m_distributeVAction->setEnabled(editing && selectionCount >= 3);
    if (document && hasSelection) {
        const EditorObject *object =
            document->object(*document->selection().constBegin());
        if (object) {
            const QSignalBlocker lockBlocker(m_lockAction);
            const QSignalBlocker visibleBlocker(m_visibleAction);
            m_lockAction->setChecked(object->locked);
            m_visibleAction->setChecked(object->visible);
        }
    }
    m_inspector->refresh();
}

void MainWindow::setEditorTool(EditorOverlay::Tool tool)
{
    PdfTab *tab = currentTab();
    if (!tab || !tab->editorActive())
        return;
    if (tab->editorOverlay()->nativeTextMode()) {
        tab->editorOverlay()->setNativeTextMode(false);
        const QSignalBlocker blocker(m_nativeTextAction);
        m_nativeTextAction->setChecked(false);
    }
    tab->editorOverlay()->setTool(tool);
    tab->editorOverlay()->setFocus(Qt::ShortcutFocusReason);
    updateEditorUi();
}

void MainWindow::toggleNativeText(bool active)
{
    PdfTab *tab = currentTab();
    if (!tab || !tab->editorActive()) {
        const QSignalBlocker blocker(m_nativeTextAction);
        m_nativeTextAction->setChecked(false);
        return;
    }
    if (active) {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        QString error;
        const bool ok = tab->loadNativeText(&error);
        QApplication::restoreOverrideCursor();
        if (!ok) {
            const QSignalBlocker blocker(m_nativeTextAction);
            m_nativeTextAction->setChecked(false);
            QMessageBox::warning(this, tr("Text editing is unavailable"), error);
            updateEditorUi();
            return;
        }
        tab->editorOverlay()->setNativeTextMode(true);
        tab->editorOverlay()->setFocus(Qt::ShortcutFocusReason);
        int editable = 0;
        for (const NativeTextRun &run : tab->editorOverlay()->nativeRuns()) {
            if (run.editable)
                ++editable;
        }
        statusBar()->showMessage(
            editable > 0
                ? tr("Click a text block to replace its text. %1 editable runs.")
                      .arg(editable)
                : tr("No editable text runs were found on this page."),
            15000);
    } else {
        tab->editorOverlay()->setNativeTextMode(false);
    }
    updateEditorUi();
}

void MainWindow::insertImageObject()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Insert image"), Settings::lastDirectory(),
        tr("Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp)"));
    if (path.isEmpty())
        return;
    Settings::setLastDirectory(QFileInfo(path).absolutePath());
    QString error;
    if (insertImageObjectFrom(path, &error).isEmpty() && !error.isEmpty())
        QMessageBox::warning(this, tr("Cannot insert image"), error);
}

QString MainWindow::insertImageObjectFrom(const QString &path, QString *error)
{
    PdfTab *tab = currentTab();
    if (!tab || !tab->editorActive()) {
        if (error)
            *error = tr("The editor is not active.");
        return {};
    }
    const QImage image(path);
    if (image.isNull()) {
        if (error)
            *error = tr("The selected image could not be read.");
        return {};
    }
    const QSizeF pageSize = tab->editor()->pageSizes().value(
        tab->editor()->activePage(), QSizeF(595, 842));
    const qreal maxWidth = pageSize.width() * 0.5;
    qreal width = std::min<qreal>(maxWidth, image.width());
    qreal height = width * image.height() / std::max(1, image.width());
    if (height > pageSize.height() * 0.5) {
        height = pageSize.height() * 0.5;
        width = height * image.width() / std::max(1, image.height());
    }
    const QRectF rect((pageSize.width() - width) / 2,
                      (pageSize.height() - height) / 2, width, height);
    const QString id = tab->editor()->addImage(tab->editor()->activePage(), rect,
                                               path);
    tab->editorOverlay()->refresh();
    updateEditorUi();
    return id;
}

void MainWindow::openDraftsDialog()
{
    Database *database = m_application.database();
    if (!database) {
        QMessageBox::information(this, tr("Drafts"),
                                 tr("Local history is unavailable."));
        return;
    }
    DraftsDialog dialog(database, this);
    connect(&dialog, &DraftsDialog::openDraftRequested, this,
            &MainWindow::recoverDraft);
    dialog.exec();
}

void MainWindow::recoverDraft(qint64 id)
{
    Database *database = m_application.database();
    if (!database)
        return;
    const DraftRecord record = database->draftById(id);
    if (record.id == 0)
        return;
    if (record.kind == QLatin1String("flow")) {
        NewDocumentDialog dialog(this, database);
        QString error;
        if (!dialog.loadDraftFromFile(record.draftPath, &error)) {
            QMessageBox::warning(this, tr("Cannot recover draft"), error);
            return;
        }
        connect(&dialog, &NewDocumentDialog::documentExported, this,
                [this](const QString &path) { openPaths({path}); });
        dialog.exec();
        return;
    }
    if (record.kind == QLatin1String("organizer")) {
        auto *dialog = new PageOrganizerDialog(
            m_jobs, database, {}, Settings::lastDirectory(), this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(dialog, &PageOrganizerDialog::openOutputRequested, this,
                [this](const QString &path) { openPaths({path}); });
        QString error;
        if (!dialog->loadPlanFile(record.draftPath, &error)) {
            QMessageBox::warning(this, tr("Cannot recover draft"), error);
            dialog->deleteLater();
            return;
        }
        dialog->show();
        dialog->raise();
        return;
    }
    if (record.sourcePath.isEmpty() || !QFileInfo::exists(record.sourcePath)) {
        QMessageBox::warning(
            this, tr("Source is missing"),
            tr("The source document for this draft is not available. The draft "
               "was kept and can be reopened after restoring the source."));
        return;
    }
    PdfTab *tab = openPdf(record.sourcePath, false);
    if (!tab)
        return;
    QString error;
    if (!tab->editor()->loadFromFile(record.draftPath, &error)) {
        QMessageBox::warning(this, tr("Cannot recover draft"), error);
        return;
    }
    tab->editor()->setModified(true);
    tab->editorOverlay()->refresh();
    m_tabs->setCurrentWidget(tab);
    tab->setEditorActive(true);
    updateTabTitle(tab);
    updateEditorUi();
    statusBar()->showMessage(tr("Draft recovered: %1").arg(record.name), 12000);
}

void MainWindow::scheduleEditorDraft(PdfTab *tab)
{
    if (!tab || !m_application.database())
        return;
    QTimer *timer = m_draftTimers.value(tab);
    if (!timer) {
        timer = new QTimer(tab);
        timer->setSingleShot(true);
        timer->setInterval(1200);
        connect(timer, &QTimer::timeout, this, [this, tab] {
            saveEditorDraft(tab);
        });
        m_draftTimers.insert(tab, timer);
    }
    timer->start();
}

bool MainWindow::saveEditorDraft(PdfTab *tab)
{
    if (!tab || !tab->hasDocument())
        return false;
    Database *database = m_application.database();
    if (!database)
        return false;
    EditorDocument *editor = tab->editor();
    if (!editor)
        return false;
    const QString directory = AppPaths::draftsDir();
    if (!QDir().mkpath(directory)) {
        statusBar()->showMessage(tr("The drafts folder is unavailable."), 15000);
        return false;
    }
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(tab->filePath().toUtf8(),
                                 QCryptographicHash::Sha1)
            .toHex()
            .left(24));
    const QString path =
        QDir(directory).filePath(QStringLiteral("editor-%1.json").arg(hash));
    QString error;
    if (!editor->saveToFile(path, &error)) {
        statusBar()->showMessage(tr("Cannot save draft: %1").arg(error), 15000);
        return false;
    }
    const QFileInfo source(tab->filePath());
    if (database->saveDraft(QStringLiteral("editor"), tab->filePath(),
                            tab->displayName(), path,
                            source.lastModified().toMSecsSinceEpoch(), source.size()) <= 0) {
        statusBar()->showMessage(tr("Cannot save draft: %1").arg(database->lastError()), 15000);
        return false;
    }
    statusBar()->showMessage(tr("Draft saved locally."), 4000);
    return true;
}

void MainWindow::reconstructFlowingDocument()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    const auto answer = QMessageBox::warning(
        this, tr("Reconstruct as flowing document"),
        tr("This extracts the visible text and creates an editable flowing "
           "document. Original fonts, columns, images and exact layout are not "
           "preserved. The source PDF is not modified.\n\nContinue?"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
        return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QString source = tab->filePath();
    auto *watcher = new QFutureWatcher<ReconstructionResult>(this);
    connect(watcher, &QFutureWatcher<ReconstructionResult>::finished, this,
            [this, watcher] {
                const ReconstructionResult result = watcher->result();
                watcher->deleteLater();
                QApplication::restoreOverrideCursor();
                if (!result.ok) {
                    QMessageBox::warning(this, tr("Reconstruction failed"),
                                         result.error);
                    return;
                }
                statusBar()->showMessage(
                    tr("Approximate reconstruction: %1 page(s), %2 heading(s), "
                       "%3 paragraph(s).")
                        .arg(result.pages)
                        .arg(result.headings)
                        .arg(result.paragraphs),
                    12000);
                NewDocumentDialog dialog(this, m_application.database());
                dialog.setHtml(result.html);
                connect(&dialog, &NewDocumentDialog::documentExported, this,
                        [this](const QString &path) { openPaths({path}); });
                dialog.exec();
            });
    watcher->setFuture(ReconstructionService::reconstructAsync(source));
}

void MainWindow::resetWorkspace()
{
    Settings::resetWorkspace();
    Settings::setShowThumbnails(true);
    Settings::setShowOutline(false);
    m_outlineDock->hide();
    m_inspectorDock->hide();
    m_layersDock->hide();
    {
        const QSignalBlocker blocker(m_thumbnailsAction);
        m_thumbnailsAction->setChecked(true);
    }
    {
        const QSignalBlocker blocker(m_outlineAction);
        m_outlineAction->setChecked(false);
    }
    if (PdfTab *tab = currentTab())
        tab->setThumbnailsVisible(true);
    showNormal();
    resize(1200, 800);
    statusBar()->showMessage(tr("Workspace layout reset."), 8000);
}

void MainWindow::openDocumentTools()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    DocumentToolsDialog dialog(m_jobs, tab->filePath(),
                               QFileInfo(tab->filePath()).absolutePath(),
                               tab->pageCount(), this);
    connect(&dialog, &DocumentToolsDialog::openOutputRequested, this,
            [this](const QString &path) { openPaths({path}); });
    connect(&dialog, &DocumentToolsDialog::outputsReady, this,
            [this](const QStringList &paths) {
                for (const QString &path : paths) {
                    if (!path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
                        statusBar()->showMessage(tr("Output written: %1").arg(path),
                                                 12000);
                }
            });
    dialog.exec();
}

void MainWindow::openWorkflowStudio()
{
    WorkflowStudioDialog dialog(m_jobs, m_application.database(), this);
    connect(&dialog, &WorkflowStudioDialog::openOutputRequested, this,
            [this](const QString &path) { openPaths({path}); });
    dialog.exec();
}

void MainWindow::openBatchDialog()
{
    QString directory = Settings::lastDirectory();
    if (PdfTab *tab = currentTab(); tab && tab->hasDocument())
        directory = QFileInfo(tab->filePath()).absolutePath();
    BatchDialog dialog(m_jobs, directory, this);
    connect(&dialog, &BatchDialog::openOutputRequested, this,
            [this](const QString &path) { openPaths({path}); });
    dialog.exec();
}

void MainWindow::openVersionHistory()
{
    PdfTab *tab = requirePdfTab();
    if (!tab) {
        showWarning(tr("Open a managed document from the library to view its versions."));
        return;
    }
    const QString path = tab->filePath();
    qint64 id = 0;
    bool managed = false;
    if (m_application.database()) {
        for (const LibraryItem &item : m_application.database()->libraryItems(1000)) {
            if (item.id == m_application.database()->libraryItemByPath(path) ||
                item.id == m_application.database()->libraryItemByManagedPath(path)) {
                id = item.id;
                managed = !item.managedPath.isEmpty();
                break;
            }
        }
    }
    if (id == 0 || !managed) {
        showWarning(tr("This document is not an application-managed library item."));
        return;
    }
    VersionHistoryDialog dialog(m_application.database(), m_lifecycle.get(),
                                m_jobs, id, this);
    connect(&dialog, &VersionHistoryDialog::openPathRequested, this,
            [this](const QString &versionPath) { openPaths({versionPath}); });
    connect(&dialog, &VersionHistoryDialog::libraryChanged, this, [this] {
        if (m_library)
            m_library->refresh();
    });
    dialog.exec();
}

void MainWindow::openTrash()
{
    TrashDialog dialog(m_application.database(), m_lifecycle.get(), this);
    dialog.exec();
    if (m_library)
        m_library->refresh();
}

void MainWindow::openBackupDialog()
{
    BackupDialog dialog(m_application.database(), this);
    dialog.exec();
}

void MainWindow::openPdfaValidation()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    PdfaValidationDialog dialog(m_jobs, tab->filePath(), this);
    dialog.exec();
}

void MainWindow::openPrintDialog()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    PrintDialog dialog(tab->document(), tab->filePath(),
                       tab->view() ? tab->view()->currentPage() : 0, this);
    dialog.exec();
}

void MainWindow::openAttachmentManager()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    AttachmentManagerDialog dialog(m_jobs, tab->filePath(),
                                   QFileInfo(tab->filePath()).absolutePath(),
                                   this);
    connect(&dialog, &AttachmentManagerDialog::openOutputRequested, this,
            [this](const QString &path) { openPaths({path}); });
    dialog.exec();
}

void MainWindow::applyEditorAids()
{
    PdfTab *tab = currentTab();
    if (!tab || !tab->editorOverlay())
        return;
    EditorOverlay *overlay = tab->editorOverlay();
    overlay->setShowRulers(Settings::editorShowRulers());
    overlay->setShowGrid(Settings::editorShowGrid());
    overlay->setSnapToGrid(Settings::editorSnapGrid());
    overlay->setSnapToObjects(Settings::editorSnapObjects());
    const QString unit = Settings::editorUnit();
    if (unit == QLatin1String("mm"))
        overlay->setUnit(EditorOverlay::Unit::Millimeters);
    else if (unit == QLatin1String("cm"))
        overlay->setUnit(EditorOverlay::Unit::Centimeters);
    else if (unit == QLatin1String("in"))
        overlay->setUnit(EditorOverlay::Unit::Inches);
    else
        overlay->setUnit(EditorOverlay::Unit::Points);
}

void MainWindow::openImageEditor()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    ImageEditDialog dialog(m_jobs, tab->filePath(),
                           QFileInfo(tab->filePath()).absolutePath(), this);
    connect(&dialog, &ImageEditDialog::openOutputRequested, this,
            [this](const QString &path) { openPaths({path}); });
    dialog.exec();
}

void MainWindow::openCommandPalette()
{
    QList<CommandPaletteItem> items;
    QSet<QAction *> seen;
    const QList<QAction *> actions = findChildren<QAction *>();
    for (QAction *action : actions) {
        if (!action || action == m_commandPaletteAction || seen.contains(action))
            continue;
        const QString title = action->text().remove(QLatin1Char('&')).trimmed();
        if (title.isEmpty())
            continue;
        seen.insert(action);
        CommandPaletteItem item;
        item.title = title;
        item.subtitle = action->toolTip();
        item.shortcut = action->shortcut().toString(QKeySequence::NativeText);
        item.enabled = action->isEnabled();
        item.callback = [action] {
            if (action->isEnabled())
                action->trigger();
        };
        items.append(item);
    }
    if (m_application.database()) {
        for (const RecentFile &recent : m_application.database()->recentFiles(20)) {
            if (recent.missing)
                continue;
            CommandPaletteItem item;
            item.title = tr("Open recent: %1").arg(recent.displayName);
            item.subtitle = recent.path;
            item.callback = [this, path = recent.path] { openPaths({path}); };
            items.append(item);
        }
        for (const WorkflowDefinition &workflow :
             m_application.database()->workflows(50)) {
            CommandPaletteItem item;
            item.title = tr("Open workflow: %1").arg(workflow.name);
            item.subtitle = workflow.description;
            item.callback = [this, id = workflow.id] {
                WorkflowStudioDialog dialog(m_jobs, m_application.database(), this);
                dialog.selectWorkflow(id);
                dialog.exec();
            };
            items.append(item);
        }
    }
    CommandPaletteDialog dialog(items, this);
    dialog.exec();
}

void MainWindow::openFormDialog()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    FormDialog dialog(m_jobs, tab->filePath(),
                      QFileInfo(tab->filePath()).absolutePath(), this);
    connect(&dialog, &FormDialog::openOutputRequested, this,
            [this](const QString &path) { openPaths({path}); });
    dialog.exec();
}

void MainWindow::openTechnicalInspector()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    TechnicalInspectorDialog dialog(tab->filePath(), this);
    dialog.exec();
}

void MainWindow::openAnnotationDialog()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    AnnotationDialog dialog(m_jobs, tab->filePath(), tab->pageCount(),
                            tab->view()->currentPage(),
                            QFileInfo(tab->filePath()).absolutePath(), this);
    connect(&dialog, &AnnotationDialog::openOutputRequested, this,
            [this](const QString &path) { openPaths({path}); });
    dialog.exec();
}

void MainWindow::manageAnnotations()
{
    PdfTab *tab = requirePdfTab();
    if (!tab)
        return;
    AnnotationManagerDialog dialog(m_jobs, tab->filePath(), tab->pageCount(),
                                   QFileInfo(tab->filePath()).absolutePath(),
                                   this);
    connect(&dialog, &AnnotationManagerDialog::openOutputRequested, this,
            [this](const QString &path) { openPaths({path}); });
    dialog.exec();
}

void MainWindow::openNewDocument()
{
    NewDocumentDialog dialog(this, m_application.database());
    connect(&dialog, &NewDocumentDialog::documentExported, this,
            [this](const QString &path) { openPaths({path}); });
    dialog.exec();
}

void MainWindow::openPageOrganizer()
{
    QStringList sources;
    for (int index = 0; index < m_tabs->count(); ++index) {
        if (auto *tab = qobject_cast<PdfTab *>(m_tabs->widget(index)); tab && tab->hasDocument())
            sources.append(tab->filePath());
    }
    if (sources.isEmpty() && currentTab() && currentTab()->hasDocument())
        sources.append(currentTab()->filePath());
    const QString defaultDir = sources.isEmpty()
                                   ? Settings::lastDirectory()
                                   : QFileInfo(sources.front()).absolutePath();
    auto *dialog = new PageOrganizerDialog(m_jobs, m_application.database(),
                                            sources, defaultDir, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &PageOrganizerDialog::openOutputRequested, this,
            [this](const QString &path) { openPaths({path}); });
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}


void MainWindow::exportEditedPdf()
{
    PdfTab *tab = currentTab();
    if (!tab || !tab->editorActive() || !tab->hasDocument())
        return;
    const QFileInfo sourceInfo(tab->filePath());
    const QString suggested = sourceInfo.dir().filePath(
        sourceInfo.completeBaseName() + QStringLiteral("-edited.pdf"));
    const QString target = QFileDialog::getSaveFileName(
        this, tr("Export edited PDF"), suggested,
        tr("PDF documents (*.pdf)"));
    if (target.isEmpty())
        return;
    QString error;
    exportEditedPdfTo(target, &error);
    if (!error.isEmpty())
        QMessageBox::warning(this, tr("Export failed"), error);
}

quint64 MainWindow::exportEditedPdfTo(const QString &target, QString *error)
{
    PdfTab *tab = currentTab();
    if (!tab || !tab->editorActive() || !tab->hasDocument()) {
        if (error)
            *error = tr("No document is open in the editor.");
        return 0;
    }
    EditorDocument *document = tab->editor();
    if (document->objects().isEmpty() && document->replacements().isEmpty()) {
        if (error)
            *error = tr("Add an object or edit some text first.");
        return 0;
    }
    if (target.isEmpty()) {
        if (error)
            *error = tr("Choose an output file.");
        return 0;
    }
    if (QFileInfo::exists(target)) {
        if (error)
            *error = tr("DocForge does not overwrite documents. Choose a new "
                        "file name or remove the existing file first.");
        return 0;
    }
    const QFileInfo targetInfo(target);
    Operation operation;
    operation.kind = OperationKind::EditorExport;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildEditorPlan(*document)).toJson(QJsonDocument::Compact));
    options.outputName = targetInfo.fileName();
    operation.options = options;
    const quint64 id = m_jobs->submit(operation, {tab->filePath()},
                                      targetInfo.absolutePath(),
                                      targetInfo.completeBaseName());
    if (id == 0) {
        if (error)
            *error = tr("Wait for the current jobs to finish.");
        return 0;
    }
    statusBar()->showMessage(
        tr("Exporting the edited PDF in the background…"), 12000);
    updateJobStatus();
    return id;
}

void MainWindow::applyIcons()
{
    const auto set = [](QAction *action, const QString &name) {
        if (action)
            action->setIcon(themeIcon(name));
    };
    set(m_openAction, QStringLiteral("open"));
    set(m_openImagesAction, QStringLiteral("image"));
    set(m_closeTabAction, QStringLiteral("close"));
    set(m_exportEditedAction, QStringLiteral("save"));
    set(m_undoAction, QStringLiteral("undo"));
    set(m_redoAction, QStringLiteral("redo"));
    set(m_zoomInAction, QStringLiteral("zoom-in"));
    set(m_zoomOutAction, QStringLiteral("zoom-out"));
    set(m_fitWidthAction, QStringLiteral("fit-width"));
    set(m_fitPageAction, QStringLiteral("fit-page"));
    set(m_rotateLeftAction, QStringLiteral("rotate-left"));
    set(m_rotateRightAction, QStringLiteral("rotate-right"));
    set(m_thumbnailsAction, QStringLiteral("thumbnails"));
    set(m_outlineAction, QStringLiteral("outline"));
    set(m_editModeAction, QStringLiteral("edit-text"));
    set(m_nativeTextAction, QStringLiteral("text-add"));
    set(m_insertImageAction, QStringLiteral("image"));
    set(m_groupAction, QStringLiteral("group"));
    set(m_ungroupAction, QStringLiteral("ungroup"));
    set(m_lockAction, QStringLiteral("lock"));
    set(m_visibleAction, QStringLiteral("eye"));
    set(m_frontAction, QStringLiteral("bring-front"));
    set(m_backAction, QStringLiteral("send-back"));
    set(m_selectToolAction, QStringLiteral("select"));
    set(m_textToolAction, QStringLiteral("text-add"));
    set(m_rectToolAction, QStringLiteral("rect"));
    set(m_ellipseToolAction, QStringLiteral("ellipse"));
    set(m_lineToolAction, QStringLiteral("line"));
    set(m_inkToolAction, QStringLiteral("ink"));
    set(m_highlightToolAction, QStringLiteral("highlight"));
    set(m_stampToolAction, QStringLiteral("stamp"));
    set(m_mergeAction, QStringLiteral("merge"));
    set(m_splitAction, QStringLiteral("split"));
    set(m_compressAction, QStringLiteral("compress"));
    set(m_jobsAction, QStringLiteral("jobs"));
    set(m_propertiesAction, QStringLiteral("properties"));
    set(m_organizerAction, QStringLiteral("organizer"));
    set(m_documentToolsAction, QStringLiteral("tools"));
    set(m_workflowAction, QStringLiteral("workflow"));
    set(m_batchAction, QStringLiteral("batch"));
    set(m_versionHistoryAction, QStringLiteral("versions"));
    set(m_trashAction, QStringLiteral("trash"));
    set(m_backupAction, QStringLiteral("backup"));
    set(m_pdfaValidationAction, QStringLiteral("validate"));
    set(m_printAction, QStringLiteral("print"));
    set(m_attachmentsAction, QStringLiteral("attachment"));
    set(m_imageEditAction, QStringLiteral("image"));
    set(m_commandPaletteAction, QStringLiteral("search"));
    set(m_formAction, QStringLiteral("properties"));
    set(m_technicalInspectorAction, QStringLiteral("search"));
    set(m_draftsAction, QStringLiteral("draft"));
    set(m_newDocumentAction, QStringLiteral("new-doc"));
    set(m_annotateAction, QStringLiteral("annotation"));
    set(m_manageAnnotationsAction, QStringLiteral("annotation"));
    if (m_undoAction)
        m_undoAction->setObjectName(QStringLiteral("UndoAction"));
    if (m_redoAction)
        m_redoAction->setObjectName(QStringLiteral("RedoAction"));
    set(m_reconstructAction, QStringLiteral("new-doc"));
    set(m_resetWorkspaceAction, QStringLiteral("organizer"));
    set(m_findAction, QStringLiteral("search"));
    if (m_tabs) {
        for (int index = 0; index < m_tabs->count(); ++index) {
            if (auto *button = qobject_cast<QToolButton *>(
                    m_tabs->tabBar()->tabButton(index, QTabBar::RightSide)))
                button->setIcon(themeIcon(QStringLiteral("close")));
        }
    }
}

void MainWindow::updateTabTitle(PdfTab *tab)
{
    if (!tab || !m_tabs)
        return;
    const int index = m_tabs->indexOf(tab);
    if (index < 0)
        return;
    const QString marker = tab->isEditorModified() ? QStringLiteral(" •") : QString();
    m_tabs->setTabText(index, tab->displayName() + marker);
    if (currentTab() == tab) {
        setWindowTitle(
            tr("%1 — DocForge Desktop").arg(tab->displayName() + marker));
    }
}

void MainWindow::retranslateUi()
{
    applyIcons();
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
    m_reconstructAction->setText(tr("Reconstruct as &flowing document…"));
    m_reconstructAction->setToolTip(
        tr("Create an approximate flowing-text document from the current PDF"));
    m_resetWorkspaceAction->setText(tr("Reset &workspace layout"));
    m_resetWorkspaceAction->setToolTip(
        tr("Reset only DocForge panel and window layout preferences"));
    m_manageAnnotationsAction->setText(tr("Manage existing &annotations…"));
    m_manageAnnotationsAction->setToolTip(
        tr("Inspect, edit or delete supported existing annotations"));
    m_annotateAction->setText(tr("Add &annotation…"));
    m_annotateAction->setToolTip(tr("Add a native square, note, highlight or underline"));
    m_newDocumentAction->setText(tr("&New document…"));
    m_newDocumentAction->setToolTip(tr("Create a flowing rich-text document"));
    m_draftsAction->setText(tr("&Drafts…"));
    m_draftsAction->setToolTip(tr("Recover, rename or delete local drafts"));
    m_workflowAction->setText(tr("Workflow &Studio…"));
    m_workflowAction->setToolTip(
        tr("Build, save and run ordered local document workflows"));
    m_batchAction->setText(tr("&Batch processing…"));
    m_batchAction->setToolTip(
        tr("Process many documents with per-document results"));
    m_versionHistoryAction->setText(tr("Version &history…"));
    m_versionHistoryAction->setToolTip(
        tr("Save, compare and restore explicit managed-document versions"));
    m_trashAction->setText(tr("&Trash…"));
    m_trashAction->setToolTip(
        tr("Restore or permanently delete managed documents and versions"));
    m_backupAction->setText(tr("&Backup and restore…"));
    m_backupAction->setToolTip(
        tr("Create or verify a local DocForge backup archive"));
    m_pdfaValidationAction->setText(tr("Validate &PDF/A…"));
    m_pdfaValidationAction->setToolTip(
        tr("Validate a PDF independently with veraPDF"));
    m_printAction->setText(tr("&Print…"));
    m_printAction->setToolTip(
        tr("Preview, print or save a print-ready PDF"));
    m_attachmentsAction->setText(tr("&Attachments…"));
    m_attachmentsAction->setToolTip(
        tr("List, add, extract or remove embedded PDF attachments"));
    m_imageEditAction->setText(tr("Existing &images…"));
    m_imageEditAction->setToolTip(
        tr("Inspect, extract, replace or transform existing image occurrences"));
    m_commandPaletteAction->setText(tr("Command &palette"));
    m_commandPaletteAction->setToolTip(
        tr("Search commands, recent documents, workflows and settings"));
    m_rulersAction->setText(tr("Show &rulers"));
    m_gridAction->setText(tr("Show &grid"));
    m_snapGridAction->setText(tr("Snap to &grid"));
    m_snapObjectsAction->setText(tr("Snap to &objects and page"));
    const QStringList unitNames = {tr("Points"), tr("Millimeters"),
                                   tr("Centimeters"), tr("Inches")};
    for (int index = 0; index < m_editorUnitGroup->actions().size(); ++index)
        m_editorUnitGroup->actions().at(index)->setText(unitNames.value(index));
    m_documentToolsAction->setText(tr("&Document tools…"));
    m_documentToolsAction->setToolTip(
        tr("OCR, conversion, tables, comparison, redaction and utilities"));
    m_formAction->setText(tr("PDF &forms…"));
    m_formAction->setToolTip(tr("Inspect, fill and flatten AcroForm fields"));
    m_technicalInspectorAction->setText(tr("Technical &inspector…"));
    m_technicalInspectorAction->setToolTip(
        tr("Inspect fonts, boxes, resources, forms, annotations and signatures"));
    m_organizerAction->setText(tr("Page &organizer…"));
    m_organizerAction->setToolTip(tr("Arrange pages from multiple documents"));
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
    if (m_tabs && m_tabs->count() > 1)
        m_tabs->setTabText(1, tr("Library"));
    if (m_library)
        m_library->retranslate();
    if (m_home)
        m_home->retranslate();

    m_objectMenu->setTitle(tr("&Object"));
    m_editModeAction->setText(tr("&Edit PDF"));
    m_editModeAction->setToolTip(tr("Edit PDF overlays and supported text"));
    m_nativeTextAction->setText(tr("Edit &text"));
    m_nativeTextAction->setToolTip(tr("Replace text in supported PDF text runs"));
    m_exportEditedAction->setText(tr("&Export edited PDF…"));
    m_undoAction->setText(tr("&Undo"));
    m_redoAction->setText(tr("&Redo"));
    m_insertImageAction->setText(tr("Insert &image…"));
    m_duplicatePageObjectAction->setText(tr("Duplicate to next page"));
    m_groupAction->setText(tr("&Group"));
    m_ungroupAction->setText(tr("&Ungroup"));
    m_lockAction->setText(tr("&Lock object"));
    m_visibleAction->setText(tr("&Visible"));
    m_frontAction->setText(tr("Bring to &front"));
    m_backAction->setText(tr("Send to &back"));
    m_alignLeftAction->setText(tr("Align left"));
    m_alignCenterAction->setText(tr("Align center"));
    m_alignRightAction->setText(tr("Align right"));
    m_alignTopAction->setText(tr("Align top"));
    m_alignMiddleAction->setText(tr("Align middle"));
    m_alignBottomAction->setText(tr("Align bottom"));
    m_distributeHAction->setText(tr("Distribute horizontally"));
    m_distributeVAction->setText(tr("Distribute vertically"));
    m_selectToolAction->setText(tr("Select"));
    m_selectToolAction->setToolTip(tr("Select, move and resize objects"));
    m_textToolAction->setText(tr("Text"));
    m_textToolAction->setToolTip(tr("Add a text object"));
    m_rectToolAction->setText(tr("Rectangle"));
    m_rectToolAction->setToolTip(tr("Draw a rectangle"));
    m_ellipseToolAction->setText(tr("Ellipse"));
    m_ellipseToolAction->setToolTip(tr("Draw an ellipse"));
    m_lineToolAction->setText(tr("Line"));
    m_lineToolAction->setToolTip(tr("Draw a line"));
    m_inkToolAction->setText(tr("Ink"));
    m_inkToolAction->setToolTip(tr("Draw freehand ink"));
    m_highlightToolAction->setText(tr("Highlight"));
    m_highlightToolAction->setToolTip(tr("Draw a highlight"));
    m_stampToolAction->setText(tr("Stamp"));
    m_stampToolAction->setToolTip(tr("Place a stamp"));
    m_editToolBar->setWindowTitle(tr("Edit tools"));
    m_commandBar->setWindowTitle(tr("Commands"));
    m_inspectorDock->setWindowTitle(tr("Properties"));
    m_layersDock->setWindowTitle(tr("Layers"));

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
    }
    bool saved = true;
    for (int index = 0; index < m_tabs->count(); ++index) {
        if (auto *tab = qobject_cast<PdfTab *>(m_tabs->widget(index)); tab &&
            tab->isEditorModified())
            saved = saveEditorDraft(tab) && saved;
    }
    if (!saved && QMessageBox::warning(
                       this, tr("Cannot save draft"),
                       tr("Some local drafts could not be saved. Quit anyway?"),
                       QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        event->ignore();
        return;
    }
    m_jobs->shutdown();
    Settings::setWindowGeometry(saveGeometry());
    Settings::setWindowState(saveState());
    Settings::sync();
    QMainWindow::closeEvent(event);
}

}  // namespace df
