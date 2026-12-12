#pragma once

#include <QDialog>
#include <QHash>
#include <QJsonObject>
#include <QJsonArray>
#include <QList>
#include <QSizeF>

class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QTimer;
class QPdfDocument;

namespace df {

class JobManager;
class Database;
class PdfView;

struct OrganizerPage
{
    QString source;
    int page{0};
    int rotation{0};
    qreal crop[4]{0, 0, 0, 0};  // left, top, right, bottom in display points
    bool blank{false};
    QSizeF blankSize{595, 842};

    QJsonObject toJson() const;
    static OrganizerPage fromJson(const QJsonObject &object);
};

class PageOrganizerDialog : public QDialog
{
    Q_OBJECT

public:
    PageOrganizerDialog(JobManager *jobs, Database *database,
                        const QStringList &sources,
                        const QString &defaultOutputDir, QWidget *parent = nullptr);

    bool loadPlanFile(const QString &path, QString *error = nullptr);
    void addSourceFiles(const QStringList &paths);
    void selectPageRows(const QList<int> &rows);
    QList<int> selectedPageRows() const { return selectedRows(); }
    int pageRowCount() const;
    QList<OrganizerPage> pages() const { return m_pages; }
    void rotateSelectedPages(int degrees);
    void duplicateSelectedPages();
    void removeSelectedPages();
    void insertBlankPage(const QSizeF &size);
    void cropSelectedPages(qreal left, qreal top, qreal right, qreal bottom);
    void moveSelectedPages(int offset);
    bool saveDraftToFile(const QString &name, const QString &path,
                         QString *error = nullptr);
    void undoOrganizer() { undo(); }
    void redoOrganizer() { redo(); }
    quint64 exportTo(const QString &target, QString *error = nullptr);

signals:
    void openOutputRequested(const QString &path);

private:
    void buildUi();
    bool loadSource(const QString &path, bool addPages = true);
    void saveDraft();
    void addSources();
    void rebuild();
    void syncFromItems();
    void pushUndo();
    void undo();
    void redo();
    void updateButtons();
    void updateSummary();
    QList<int> selectedRows() const;
    void rotateSelected(int degrees);
    void removeSelected();
    void duplicateSelected();
    void insertBlank();
    void cropSelected();
    void reversePages();
    void buildPlan(QJsonObject *plan, QStringList *sources) const;
    quint64 submitJob(const QString &outputDir, const QString &outputName,
                      bool preview);
    void preview();
    void exportPdf();
    void showPreview(const QString &path);
    void renderThumbnails();
    void applyPageIcon(QListWidgetItem *item);

    JobManager *m_jobs{nullptr};
    Database *m_database{nullptr};
    QString m_defaultOutputDir;
    QList<OrganizerPage> m_pages;
    QList<QJsonArray> m_undo;
    QList<QJsonArray> m_redo;
    QHash<QString, QPdfDocument *> m_documents;
    QHash<QString, int> m_pageCounts;
    QListWidget *m_list{nullptr};
    QLabel *m_summary{nullptr};
    QPushButton *m_previewButton{nullptr};
    QPushButton *m_exportButton{nullptr};
    QTimer *m_thumbnailTimer{nullptr};
    quint64 m_previewJob{0};
    bool m_updating{false};
};

}  // namespace df
