#pragma once

#include <QMainWindow>
#include <QHash>
#include <QStringList>

#include <memory>

#include "editor/EditorOverlay.h"
#include "pdf/PdfView.h"
#include "processing/Capabilities.h"
#include "processing/Operation.h"

class QAction;
class QActionGroup;
class QComboBox;
class QDockWidget;
class QLabel;
class QLineEdit;
class QMenu;
class QProgressBar;
class QSpinBox;
class QTabWidget;
class QTimer;
class QToolBar;
class QTreeView;
class QToolButton;

namespace df {

class Application;
class HomeWidget;
class DocumentLifecycle;
class JobManager;
class PdfTab;
class EditorInspector;
class EditorLayers;
class LibraryWidget;
class DraftsDialog;
class AnnotationDialog;
struct ToolRequest;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(Application &application, QWidget *parent = nullptr);
    ~MainWindow() override;

    void openPaths(const QStringList &paths);
    void showWarning(const QString &text);
    void activateEditorForCurrentTab();
    JobManager *jobManager() const { return m_jobs; }
    quint64 exportEditedPdfTo(const QString &target, QString *error = nullptr);
    QString insertImageObjectFrom(const QString &path, QString *error = nullptr);
    void recoverDraft(qint64 id);

protected:
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void createActions();
    void createMenus();
    void createToolBars();
    void createDocks();
    void createStatusBar();
    void retranslateUi();
    void updateAppearanceMenu();
    void restoreSettings();

    void addHomeTab();
    PdfTab *currentTab() const;
    PdfTab *openPdf(const QString &path, bool offerDraft = true);
    void closeTab(int index);
    void updateTabState();
    void updateOutlineForTab();
    void updateSearchUi();
    void updateZoomUi();
    void updateRecentMenu();
    void openFileDialog();
    QStringList currentInputs() const;
    PdfTab *requirePdfTab();

    void runSimpleTool(OperationKind kind);
    void openMergeDialog(const QStringList &inputs = {});
    void openSplitDialog();
    void openPagesDialog(OperationKind kind);
    void openReorderDialog();
    void openRotateDialog();
    void openBlankDialog();
    void openCompressDialog();
    void openRenderImagesDialog();
    void openImagesToPdfDialog(const QStringList &inputs = {});
    void openMetadataDialog();
    void submitRequest(const ToolRequest &request);

    void toggleEditorMode(bool active);
    void exportEditedPdf();
    void openPageOrganizer();
    void openNewDocument();
    void openAnnotationDialog();
    void openDocumentTools();
    void openWorkflowStudio();
    void openBatchDialog();
    void openVersionHistory();
    void openTrash();
    void openBackupDialog();
    void openPdfaValidation();
    void openPrintDialog();
    void openAttachmentManager();
    void openImageEditor();
    void openCommandPalette();
    void applyEditorAids();
    void openFormDialog();
    void openTechnicalInspector();
    void manageAnnotations();
    void reconstructFlowingDocument();
    void resetWorkspace();
    void openDraftsDialog();
    void scheduleEditorDraft(PdfTab *tab);
    bool saveEditorDraft(PdfTab *tab);
    void toggleNativeText(bool active);
    void insertImageObject();
    void setEditorTool(EditorOverlay::Tool tool);
    void updateEditorUi();
    void applyIcons();
    void updateTabTitle(PdfTab *tab);

    void showJobCenter();
    void showDependencies();
    void showProperties();
    void showAbout();
    void updateJobStatus();

    Application &m_application;
    JobManager *m_jobs{nullptr};
    std::unique_ptr<DocumentLifecycle> m_lifecycle;

    QTabWidget *m_tabs{nullptr};
    HomeWidget *m_home{nullptr};
    LibraryWidget *m_library{nullptr};

    QToolBar *m_mainToolBar{nullptr};
    QLineEdit *m_searchEdit{nullptr};
    QToolButton *m_searchPrevious{nullptr};
    QToolButton *m_searchNext{nullptr};
    QLabel *m_searchCount{nullptr};
    QSpinBox *m_pageSpin{nullptr};
    QLabel *m_pageTotal{nullptr};
    QComboBox *m_zoomCombo{nullptr};

    QDockWidget *m_outlineDock{nullptr};
    QTreeView *m_outlineView{nullptr};
    QDockWidget *m_inspectorDock{nullptr};
    QDockWidget *m_layersDock{nullptr};
    EditorInspector *m_inspector{nullptr};
    EditorLayers *m_layers{nullptr};
    QToolBar *m_editToolBar{nullptr};
    QToolBar *m_commandBar{nullptr};
    QHash<PdfTab *, QTimer *> m_draftTimers;
    bool m_editorUiActive{false};

    QLabel *m_statusPage{nullptr};
    QLabel *m_statusZoom{nullptr};
    QProgressBar *m_jobProgress{nullptr};
    QTimer *m_searchTimer{nullptr};

    QMenu *m_fileMenu{nullptr};
    QMenu *m_editMenu{nullptr};
    QMenu *m_viewMenu{nullptr};
    QMenu *m_toolsMenu{nullptr};
    QMenu *m_helpMenu{nullptr};
    QMenu *m_recentMenu{nullptr};
    QMenu *m_themeMenu{nullptr};
    QMenu *m_languageMenu{nullptr};
    QMenu *m_objectMenu{nullptr};
    QActionGroup *m_themeGroup{nullptr};
    QActionGroup *m_languageGroup{nullptr};

    QAction *m_openAction{nullptr};
    QAction *m_openImagesAction{nullptr};
    QAction *m_closeTabAction{nullptr};
    QAction *m_quitAction{nullptr};
    QAction *m_clearRecentAction{nullptr};
    QAction *m_copyAction{nullptr};
    QAction *m_findAction{nullptr};
    QAction *m_findNextAction{nullptr};
    QAction *m_findPreviousAction{nullptr};
    QAction *m_zoomInAction{nullptr};
    QAction *m_zoomOutAction{nullptr};
    QAction *m_fitWidthAction{nullptr};
    QAction *m_fitPageAction{nullptr};
    QAction *m_rotateLeftAction{nullptr};
    QAction *m_rotateRightAction{nullptr};
    QAction *m_singlePageAction{nullptr};
    QAction *m_multiPageAction{nullptr};
    QAction *m_thumbnailsAction{nullptr};
    QAction *m_outlineAction{nullptr};
    QAction *m_systemThemeAction{nullptr};
    QAction *m_lightThemeAction{nullptr};
    QAction *m_darkThemeAction{nullptr};
    QAction *m_systemLanguageAction{nullptr};
    QAction *m_englishAction{nullptr};
    QAction *m_romanianAction{nullptr};
    QAction *m_mergeAction{nullptr};
    QAction *m_splitAction{nullptr};
    QAction *m_extractAction{nullptr};
    QAction *m_removeAction{nullptr};
    QAction *m_reorderAction{nullptr};
    QAction *m_rotatePagesAction{nullptr};
    QAction *m_reverseAction{nullptr};
    QAction *m_oddEvenAction{nullptr};
    QAction *m_blankAction{nullptr};
    QAction *m_compressAction{nullptr};
    QAction *m_textAction{nullptr};
    QAction *m_imagesAction{nullptr};
    QAction *m_imagesToPdfAction{nullptr};
    QAction *m_metadataAction{nullptr};
    QAction *m_stripMetadataAction{nullptr};
    QAction *m_repairAction{nullptr};
    QAction *m_linearizeAction{nullptr};
    QAction *m_jobsAction{nullptr};
    QAction *m_dependenciesAction{nullptr};
    QAction *m_propertiesAction{nullptr};
    QAction *m_aboutAction{nullptr};
    QAction *m_aboutQtAction{nullptr};
    QAction *m_editModeAction{nullptr};
    QAction *m_exportEditedAction{nullptr};
    QAction *m_organizerAction{nullptr};
    QAction *m_draftsAction{nullptr};
    QAction *m_newDocumentAction{nullptr};
    QAction *m_annotateAction{nullptr};
    QAction *m_manageAnnotationsAction{nullptr};
    QAction *m_documentToolsAction{nullptr};
    QAction *m_workflowAction{nullptr};
    QAction *m_batchAction{nullptr};
    QAction *m_versionHistoryAction{nullptr};
    QAction *m_trashAction{nullptr};
    QAction *m_backupAction{nullptr};
    QAction *m_pdfaValidationAction{nullptr};
    QAction *m_printAction{nullptr};
    QAction *m_attachmentsAction{nullptr};
    QAction *m_imageEditAction{nullptr};
    QAction *m_commandPaletteAction{nullptr};
    QAction *m_rulersAction{nullptr};
    QAction *m_gridAction{nullptr};
    QAction *m_snapGridAction{nullptr};
    QAction *m_snapObjectsAction{nullptr};
    QActionGroup *m_editorUnitGroup{nullptr};
    QAction *m_formAction{nullptr};
    QAction *m_technicalInspectorAction{nullptr};
    QAction *m_reconstructAction{nullptr};
    QAction *m_resetWorkspaceAction{nullptr};
    QAction *m_nativeTextAction{nullptr};
    QAction *m_undoAction{nullptr};
    QAction *m_redoAction{nullptr};
    QAction *m_insertImageAction{nullptr};
    QAction *m_duplicatePageObjectAction{nullptr};
    QAction *m_groupAction{nullptr};
    QAction *m_ungroupAction{nullptr};
    QAction *m_lockAction{nullptr};
    QAction *m_visibleAction{nullptr};
    QAction *m_frontAction{nullptr};
    QAction *m_backAction{nullptr};
    QAction *m_alignLeftAction{nullptr};
    QAction *m_alignCenterAction{nullptr};
    QAction *m_alignRightAction{nullptr};
    QAction *m_alignTopAction{nullptr};
    QAction *m_alignMiddleAction{nullptr};
    QAction *m_alignBottomAction{nullptr};
    QAction *m_distributeHAction{nullptr};
    QAction *m_distributeVAction{nullptr};
    QAction *m_selectToolAction{nullptr};
    QAction *m_textToolAction{nullptr};
    QAction *m_rectToolAction{nullptr};
    QAction *m_ellipseToolAction{nullptr};
    QAction *m_lineToolAction{nullptr};
    QAction *m_inkToolAction{nullptr};
    QAction *m_highlightToolAction{nullptr};
    QAction *m_stampToolAction{nullptr};
    QActionGroup *m_toolGroup{nullptr};
};

}  // namespace df
