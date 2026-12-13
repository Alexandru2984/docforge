#include "pdf/PdfTab.h"

#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPdfBookmarkModel>
#include <QPdfLinkModel>
#include <QPdfSearchModel>
#include <QSignalBlocker>
#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>

#include "editor/EditorDocument.h"
#include "editor/EditorOverlay.h"
#include "editor/NativeText.h"
#include "pdf/PdfView.h"
#include "pdf/ThumbnailList.h"

namespace df {

PdfTab::PdfTab(QWidget *parent)
    : QWidget(parent)
{
    m_document = new QPdfDocument(this);
    m_searchModel = new QPdfSearchModel(this);
    m_bookmarkModel = new QPdfBookmarkModel(this);
    m_linkModel = new QPdfLinkModel(this);
    m_view = new PdfView(this);
    m_view->setSearchModel(m_searchModel);
    m_view->setLinkModel(m_linkModel);
    m_thumbnails = new ThumbnailList(this);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->addWidget(m_thumbnails);
    m_splitter->addWidget(m_view);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);
    m_splitter->setCollapsible(0, true);
    m_splitter->setCollapsible(1, false);
    m_thumbnails->hide();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_splitter);

    connect(m_view, &PdfView::pageChanged, this, [this](int page) {
        m_thumbnails->setCurrentPage(page);
        if (m_editor)
            m_editor->setActivePage(page);
        if (m_editorOverlay)
            m_editorOverlay->setActivePage(page);
        if (m_editorActive)
            loadPageTextBounds(page);
        emit pageChanged(page);
    });
    connect(m_view, &PdfView::zoomChanged, this, &PdfTab::zoomChanged);
    connect(m_view, &PdfView::selectionChanged, this, &PdfTab::selectionChanged);
    connect(m_view, &PdfView::externalLinkActivated, this,
            &PdfTab::externalLinkActivated);
    connect(m_view, &PdfView::internalLinkActivated, this,
            &PdfTab::internalLinkActivated);
    connect(m_thumbnails, &ThumbnailList::pageActivated, m_view,
            &PdfView::goToPage);
    connect(m_thumbnails, &ThumbnailList::pageActivated, this,
            [this](int) { emit pageChanged(m_view->currentPage()); });
    m_editor = new EditorDocument(this);
    m_editorOverlay = new EditorOverlay(m_view, m_view->viewport());
    m_editorOverlay->setDocument(m_editor);
    m_editorOverlay->hide();
    connect(m_editorOverlay, &EditorOverlay::statusMessage, this,
            &PdfTab::editorStatusMessage);
    connect(m_editor, &EditorDocument::changed, this, [this] {
        emit editorModifiedChanged(m_editor->isModified());
    });
    connect(m_searchModel, &QPdfSearchModel::countChanged, this, [this] {
        const int count = m_searchModel->count();
        emit searchCountChanged(count);
        // Results are produced asynchronously. Select the first match as soon
        // as results are available so typing and Enter both land on a hit.
        if (count > 0 && m_view->currentSearchResult() < 0 &&
            !m_searchModel->searchString().trimmed().isEmpty()) {
            m_view->setCurrentSearchResult(0);
            emit searchIndexChanged(0, count);
        }
    });
}

PdfTab::~PdfTab()
{
    const QSignalBlocker blockSignals(this);
    m_view->setDocument(nullptr);
    m_thumbnails->setDocument(nullptr);
}

QString PdfTab::loadErrorText(QPdfDocument::Error error) const
{
    switch (error) {
    case QPdfDocument::Error::FileNotFound:
        return tr("The file does not exist.");
    case QPdfDocument::Error::InvalidFileFormat:
        return tr("The file is not a valid PDF document.");
    case QPdfDocument::Error::IncorrectPassword:
        return tr("The document password is incorrect.");
    case QPdfDocument::Error::UnsupportedSecurityScheme:
        return tr("This document uses an unsupported security scheme.");
    case QPdfDocument::Error::DataNotYetAvailable:
        return tr("The document data is not available.");
    case QPdfDocument::Error::None:
        return {};
    case QPdfDocument::Error::Unknown:
    default:
        return tr("The document could not be opened.");
    }
}

bool PdfTab::openFile(const QString &path, QString *error, QWidget *dialogParent)
{
    closeDocument();
    QPdfDocument::Error result = m_document->load(path);
    int attempts = 0;
    while (result == QPdfDocument::Error::IncorrectPassword && attempts < 3) {
        bool accepted = false;
        const QString password = QInputDialog::getText(
            dialogParent, tr("Password required"),
            tr("This PDF is protected. Enter the password:"), QLineEdit::Password,
            QString(), &accepted);
        if (!accepted)
            break;
        m_document->setPassword(password);
        result = m_document->load(path);
        ++attempts;
    }
    if (result != QPdfDocument::Error::None ||
        m_document->status() != QPdfDocument::Status::Ready) {
        if (error) {
            const QString detail = loadErrorText(result);
            *error = detail.isEmpty() ? tr("The document could not be opened.") : detail;
        }
        m_document->close();
        return false;
    }

    m_path = QFileInfo(path).absoluteFilePath();
    m_view->setDocument(m_document);
    m_searchModel->setDocument(m_document);
    m_bookmarkModel->setDocument(m_document);
    m_linkModel->setDocument(m_document);
    m_thumbnails->setDocument(m_document);
    QList<QSizeF> sizes;
    for (int page = 0; page < m_document->pageCount(); ++page)
        sizes.append(m_document->pagePointSize(page));
    m_collisionPages.clear();
    m_editor->reset();
    m_editor->setSource(m_path, sizes);
    m_editorOverlay->setActivePage(0);
    emit titleChanged();
    emit pageChanged(0);
    emit zoomChanged(m_view->zoomFactor());
    return true;
}

void PdfTab::closeDocument()
{
    m_view->setDocument(nullptr);
    m_searchModel->setDocument(nullptr);
    m_bookmarkModel->setDocument(nullptr);
    m_linkModel->setDocument(nullptr);
    m_thumbnails->setDocument(nullptr);
    m_document->close();
    m_collisionPages.clear();
    m_editor->reset();
    setEditorActive(false);
    m_path.clear();
}

void PdfTab::setEditorActive(bool active)
{
    if (m_editorActive == active)
        return;
    m_editorActive = active && hasDocument();
    m_editorOverlay->setVisible(m_editorActive);
    if (m_editorActive) {
        m_editorOverlay->refreshGeometry();
        m_editorOverlay->raise();
        m_editorOverlay->setFocus(Qt::ShortcutFocusReason);
        m_editorOverlay->setActivePage(m_view->currentPage());
        loadPageTextBounds(m_view->currentPage());
    }
    emit editorActiveChanged(m_editorActive);
}

bool PdfTab::isEditorModified() const
{
    return m_editor && m_editor->isModified();
}

void PdfTab::loadPageTextBounds(int page)
{
    if (!hasDocument() || page < 0 || page >= m_document->pageCount())
        return;
    if (m_collisionPages.contains(page))
        return;
    m_collisionPages.insert(page);
    const QPdfSelection text = m_document->getAllText(page);
    QList<QRectF> bounds;
    for (const QPolygonF &polygon : text.bounds()) {
        const QRectF rect = polygon.boundingRect();
        if (rect.isValid() && rect.width() > 0.5 && rect.height() > 0.5)
            bounds.append(rect);
    }
    m_editor->setPageTextBounds(page, bounds);
}

bool PdfTab::loadNativeText(QString *error)
{
    if (!hasDocument())
        return false;
    QList<NativeTextRun> runs;
    if (!NativeTextService::listRuns(m_path, &runs, error))
        return false;
    m_editorOverlay->setNativeRuns(runs);
    return true;
}

bool PdfTab::hasDocument() const
{
    return m_document && m_document->status() == QPdfDocument::Status::Ready &&
           m_document->pageCount() > 0;
}

QString PdfTab::displayName() const
{
    return m_path.isEmpty() ? tr("Untitled") : QFileInfo(m_path).fileName();
}

int PdfTab::pageCount() const
{
    return hasDocument() ? m_document->pageCount() : 0;
}

void PdfTab::setThumbnailsVisible(bool visible)
{
    m_thumbnailsVisible = visible;
    m_thumbnails->setVisible(visible);
    if (visible && m_splitter) {
        const int total = m_splitter->width();
        m_splitter->setSizes({200, std::max(320, total - 200)});
    }
    if (visible)
        m_thumbnails->refreshVisible();
}

void PdfTab::search(const QString &text)
{
    if (!hasDocument())
        return;
    m_view->resetSearchState();
    m_searchModel->setSearchString(text);
    if (text.trimmed().isEmpty())
        emit searchCountChanged(0);
}

int PdfTab::searchCount() const
{
    return m_searchModel->count();
}

void PdfTab::nextSearchResult()
{
    m_view->nextSearchResult();
    emit searchIndexChanged(m_view->currentSearchResult(), m_searchModel->count());
}

void PdfTab::previousSearchResult()
{
    m_view->previousSearchResult();
    emit searchIndexChanged(m_view->currentSearchResult(), m_searchModel->count());
}

QString PdfTab::pageLabel(int page) const
{
    if (!hasDocument() || page < 0 || page >= m_document->pageCount())
        return QString::number(page + 1);
    return m_document->pageLabel(page);
}

QVariant PdfTab::metaData(QPdfDocument::MetaDataField field) const
{
    return hasDocument() ? m_document->metaData(field) : QVariant();
}

}  // namespace df
