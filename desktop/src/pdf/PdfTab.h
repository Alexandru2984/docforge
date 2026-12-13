#pragma once

#include <QPdfDocument>
#include <QSet>
#include <QWidget>

class QPdfBookmarkModel;
class QPdfLinkModel;
class QPdfSearchModel;
class QSplitter;

namespace df {

class PdfView;
class ThumbnailList;
class EditorDocument;
class EditorOverlay;

class PdfTab : public QWidget
{
    Q_OBJECT

public:
    explicit PdfTab(QWidget *parent = nullptr);
    ~PdfTab() override;

    bool openFile(const QString &path, QString *error = nullptr,
                  QWidget *dialogParent = nullptr);
    void closeDocument();

    bool hasDocument() const;
    QString filePath() const { return m_path; }
    QString displayName() const;
    int pageCount() const;

    PdfView *view() const { return m_view; }
    QPdfDocument *document() const { return m_document; }
    QPdfSearchModel *searchModel() const { return m_searchModel; }
    QPdfBookmarkModel *bookmarkModel() const { return m_bookmarkModel; }
    ThumbnailList *thumbnails() const { return m_thumbnails; }

    void setThumbnailsVisible(bool visible);
    bool thumbnailsVisible() const { return m_thumbnailsVisible; }

    EditorDocument *editor() const { return m_editor; }
    EditorOverlay *editorOverlay() const { return m_editorOverlay; }
    void setEditorActive(bool active);
    bool editorActive() const { return m_editorActive; }
    bool isEditorModified() const;
    bool loadNativeText(QString *error = nullptr);

    void search(const QString &text);
    int searchCount() const;
    void nextSearchResult();
    void previousSearchResult();

    QString pageLabel(int page) const;
    QVariant metaData(QPdfDocument::MetaDataField field) const;

signals:
    void titleChanged();
    void pageChanged(int page);
    void zoomChanged(qreal zoom);
    void selectionChanged(bool hasSelection);
    void searchCountChanged(int count);
    void searchIndexChanged(int index, int count);
    void editorActiveChanged(bool active);
    void editorModifiedChanged(bool modified);
    void editorStatusMessage(const QString &message);
    void externalLinkActivated(const QUrl &url);
    void internalLinkActivated(int page, const QPointF &location);

private:
    QString loadErrorText(QPdfDocument::Error error) const;
    void loadPageTextBounds(int page);

    QPdfDocument *m_document{nullptr};
    QPdfSearchModel *m_searchModel{nullptr};
    QPdfBookmarkModel *m_bookmarkModel{nullptr};
    QPdfLinkModel *m_linkModel{nullptr};
    PdfView *m_view{nullptr};
    ThumbnailList *m_thumbnails{nullptr};
    QSplitter *m_splitter{nullptr};
    EditorDocument *m_editor{nullptr};
    EditorOverlay *m_editorOverlay{nullptr};
    bool m_editorActive{false};
    QSet<int> m_collisionPages;
    QString m_path;
    bool m_thumbnailsVisible{false};
};

}  // namespace df
