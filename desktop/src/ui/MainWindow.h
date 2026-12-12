#pragma once

#include <QMainWindow>
#include <QStringList>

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
class JobManager;
class PdfTab;
struct ToolRequest;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(Application &application, QWidget *parent = nullptr);
    ~MainWindow() override;

    void openPaths(const QStringList &paths);
    void showWarning(const QString &text);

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
    PdfTab *openPdf(const QString &path);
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

    void showJobCenter();
    void showDependencies();
    void showProperties();
    void showAbout();
    void updateJobStatus();

    Application &m_application;
    JobManager *m_jobs{nullptr};

    QTabWidget *m_tabs{nullptr};
    HomeWidget *m_home{nullptr};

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
};

}  // namespace df
