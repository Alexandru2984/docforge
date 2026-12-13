#include "ui/NewDocumentDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QInputDialog>
#include <QMessageBox>
#include <QSaveFile>
#include <QPageLayout>
#include <QPdfWriter>
#include <QPushButton>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QUuid>
#include <QTextImageFormat>
#include <QUrl>
#include <QScrollArea>
#include <QSpinBox>
#include <QTextBlock>
#include <QTextTable>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include "core/AppPaths.h"
#include "core/Database.h"
#include "core/Settings.h"
#include "flow/FlowDocument.h"

namespace df {

NewDocumentDialog::NewDocumentDialog(QWidget *parent, Database *database)
    : QDialog(parent), m_database(database)
{
    setWindowTitle(tr("New document"));
    resize(920, 760);
    buildUi();
}

void NewDocumentDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(6);

    auto *toolbar = new QHBoxLayout;
    toolbar->setSpacing(3);
    const auto toolButton = [this, toolbar](const QString &text,
                                            const QString &tooltip) {
        auto *button = new QToolButton(this);
        button->setText(text);
        button->setToolTip(tooltip);
        button->setCheckable(true);
        button->setAutoRaise(true);
        toolbar->addWidget(button);
        return button;
    };
    auto *bold = toolButton(tr("B"), tr("Bold"));
    auto *italic = toolButton(tr("I"), tr("Italic"));
    auto *underline = toolButton(tr("U"), tr("Underline"));
    QFont boldFont = bold->font();
    boldFont.setBold(true);
    bold->setFont(boldFont);
    QFont italicFont = italic->font();
    italicFont.setItalic(true);
    italic->setFont(italicFont);
    QFont underlineFont = underline->font();
    underlineFont.setUnderline(true);
    underline->setFont(underlineFont);

    auto *family = new QFontComboBox(this);
    family->setMinimumWidth(150);
    toolbar->addWidget(family);
    auto *size = new QDoubleSpinBox(this);
    size->setRange(6, 96);
    size->setValue(11);
    size->setSuffix(tr(" pt"));
    size->setFixedWidth(76);
    toolbar->addWidget(size);
    toolbar->addSpacing(8);
    auto *image = new QPushButton(tr("Image…"), this);
    auto *table = new QPushButton(tr("Table"), this);
    auto *pageBreak = new QPushButton(tr("Page break"), this);
    pageBreak->setObjectName(QStringLiteral("NewDocumentPageBreak"));
    auto *bullet = new QPushButton(tr("• List"), this);
    auto *numbered = new QPushButton(tr("1. List"), this);
    auto *alignLeft = new QPushButton(tr("Left"), this);
    auto *alignCenter = new QPushButton(tr("Center"), this);
    auto *alignRight = new QPushButton(tr("Right"), this);
    auto *alignJustify = new QPushButton(tr("Justify"), this);
    auto *indentMore = new QPushButton(tr("Indent +"), this);
    auto *indentLess = new QPushButton(tr("Indent −"), this);
    toolbar->addWidget(image);
    toolbar->addWidget(table);
    toolbar->addWidget(pageBreak);
    toolbar->addWidget(bullet);
    toolbar->addWidget(numbered);
    toolbar->addWidget(alignLeft);
    toolbar->addWidget(alignCenter);
    toolbar->addWidget(alignRight);
    toolbar->addWidget(alignJustify);
    toolbar->addWidget(indentMore);
    toolbar->addWidget(indentLess);
    toolbar->addStretch();
    layout->addLayout(toolbar);

    m_editor = new QTextEdit(this);
    m_editor->setObjectName(QStringLiteral("NewDocumentEditor"));
    m_editor->setAcceptRichText(true);
    m_editor->setPlaceholderText(
        tr("Write a document. Text flows across pages when exported."));
    QFont editorFont(QStringLiteral("DejaVu Sans"));
    editorFont.setPointSizeF(11);
    m_editor->setFont(editorFont);
    layout->addWidget(m_editor, 1);

    auto *setup = new QHBoxLayout;
    m_pageSize = new QComboBox(this);
    m_pageSize->setObjectName(QStringLiteral("NewDocumentPageSize"));
    m_pageSize->addItem(QStringLiteral("A4"), QSizeF(595, 842));
    m_pageSize->addItem(QStringLiteral("A5"), QSizeF(420, 595));
    m_pageSize->addItem(QStringLiteral("US Letter"), QSizeF(612, 792));
    m_pageSize->addItem(QStringLiteral("US Legal"), QSizeF(612, 1008));
    m_pageSize->addItem(tr("Custom"), QSizeF());
    m_orientation = new QComboBox(this);
    m_orientation->setObjectName(QStringLiteral("NewDocumentOrientation"));
    m_orientation->addItem(tr("Portrait"), 0);
    m_orientation->addItem(tr("Landscape"), 1);
    m_margin = new QDoubleSpinBox(this);
    m_margin->setObjectName(QStringLiteral("NewDocumentMargin"));
    m_margin->setRange(5, 60);
    m_margin->setValue(20);
    m_margin->setSuffix(tr(" mm"));
    setup->addWidget(new QLabel(tr("Page size"), this));
    setup->addWidget(m_pageSize);
    setup->addWidget(new QLabel(tr("Orientation"), this));
    setup->addWidget(m_orientation);
    setup->addWidget(new QLabel(tr("Margin"), this));
    setup->addWidget(m_margin);
    setup->addStretch();
    layout->addLayout(setup);

    auto *bands = new QGridLayout;
    bands->setHorizontalSpacing(6);
    bands->setVerticalSpacing(4);
    bands->addWidget(new QLabel(tr("Header"), this), 0, 0);
    m_headerLeft = new QLineEdit(this);
    m_headerLeft->setObjectName(QStringLiteral("HeaderLeft"));
    m_headerLeft->setPlaceholderText(tr("Left"));
    m_headerCenter = new QLineEdit(this);
    m_headerCenter->setObjectName(QStringLiteral("HeaderCenter"));
    m_headerCenter->setPlaceholderText(tr("Center"));
    m_headerRight = new QLineEdit(this);
    m_headerRight->setObjectName(QStringLiteral("HeaderRight"));
    m_headerRight->setPlaceholderText(tr("Right"));
    bands->addWidget(m_headerLeft, 0, 1);
    bands->addWidget(m_headerCenter, 0, 2);
    bands->addWidget(m_headerRight, 0, 3);
    bands->addWidget(new QLabel(tr("Footer"), this), 1, 0);
    m_footerLeft = new QLineEdit(this);
    m_footerLeft->setObjectName(QStringLiteral("FooterLeft"));
    m_footerLeft->setPlaceholderText(tr("Left"));
    m_footerCenter = new QLineEdit(this);
    m_footerCenter->setObjectName(QStringLiteral("FooterCenter"));
    m_footerCenter->setPlaceholderText(tr("Center · {page} of {pages}"));
    m_footerRight = new QLineEdit(this);
    m_footerRight->setObjectName(QStringLiteral("FooterRight"));
    m_footerRight->setPlaceholderText(tr("Right"));
    bands->addWidget(m_footerLeft, 1, 1);
    bands->addWidget(m_footerCenter, 1, 2);
    bands->addWidget(m_footerRight, 1, 3);
    bands->addWidget(new QLabel(tr("Start page"), this), 2, 0);
    m_startPage = new QSpinBox(this);
    m_startPage->setObjectName(QStringLiteral("NewDocumentStartPage"));
    m_startPage->setRange(0, 100000);
    m_startPage->setValue(1);
    bands->addWidget(m_startPage, 2, 1);
    m_skipFirstHeader = new QCheckBox(tr("No header/footer on first page"), this);
    m_skipFirstHeader->setObjectName(QStringLiteral("NewDocumentSkipFirst"));
    bands->addWidget(m_skipFirstHeader, 2, 2, 1, 2);
    bands->addWidget(new QLabel(tr("Header spacing"), this), 3, 0);
    m_headerSpacing = new QDoubleSpinBox(this);
    m_headerSpacing->setObjectName(QStringLiteral("NewDocumentHeaderSpacing"));
    m_headerSpacing->setRange(0, 50);
    m_headerSpacing->setValue(8);
    m_headerSpacing->setSuffix(tr(" pt"));
    bands->addWidget(m_headerSpacing, 3, 1);
    bands->addWidget(new QLabel(tr("Footer spacing"), this), 3, 2);
    m_footerSpacing = new QDoubleSpinBox(this);
    m_footerSpacing->setObjectName(QStringLiteral("NewDocumentFooterSpacing"));
    m_footerSpacing->setRange(0, 50);
    m_footerSpacing->setValue(8);
    m_footerSpacing->setSuffix(tr(" pt"));
    bands->addWidget(m_footerSpacing, 3, 3);
    layout->addLayout(bands);
    auto *placeholderHint = new QLabel(
        tr("Use {page} and {pages} in headers or footers."), this);
    placeholderHint->setProperty("role", "muted");
    layout->addWidget(placeholderHint);

    auto *buttons = new QDialogButtonBox(this);
    auto *previewButton = buttons->addButton(tr("Page preview"),
                                             QDialogButtonBox::ActionRole);
    previewButton->setObjectName(QStringLiteral("NewDocumentPreview"));
    auto *saveDraftButton = buttons->addButton(tr("Save draft…"),
                                               QDialogButtonBox::ActionRole);
    saveDraftButton->setObjectName(QStringLiteral("NewDocumentSaveDraft"));
    auto *exportButton = buttons->addButton(tr("Export PDF…"),
                                            QDialogButtonBox::AcceptRole);
    exportButton->setProperty("accent", true);
    buttons->addButton(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    connect(exportButton, &QPushButton::clicked, this, [this] {
        const QString suggested = QDir(Settings::lastDirectory())
                                      .filePath(QStringLiteral("document.pdf"));
        const QString path = QFileDialog::getSaveFileName(
            this, tr("Export document"), suggested, tr("PDF documents (*.pdf)"));
        if (path.isEmpty())
            return;
        if (QFileInfo::exists(path)) {
            QMessageBox::warning(
                this, tr("File already exists"),
                tr("DocForge does not overwrite documents. Choose a new name."));
            return;
        }
        QString error;
        if (!exportToPdf(path, &error)) {
            QMessageBox::warning(this, tr("Export failed"), error);
            return;
        }
        emit documentExported(path);
        accept();
    });
    layout->addWidget(buttons);

    connect(bold, &QToolButton::toggled, this, [this](bool checked) {
        QTextCharFormat format;
        format.setFontWeight(checked ? QFont::Bold : QFont::Normal);
        m_editor->mergeCurrentCharFormat(format);
    });
    connect(italic, &QToolButton::toggled, this, [this](bool checked) {
        QTextCharFormat format;
        format.setFontItalic(checked);
        m_editor->mergeCurrentCharFormat(format);
    });
    connect(underline, &QToolButton::toggled, this, [this](bool checked) {
        QTextCharFormat format;
        format.setFontUnderline(checked);
        m_editor->mergeCurrentCharFormat(format);
    });
    connect(family, &QFontComboBox::currentFontChanged, this,
            [this](const QFont &font) {
                QTextCharFormat format;
                format.setFontFamilies({font.family()});
                m_editor->mergeCurrentCharFormat(format);
            });
    connect(size, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        QTextCharFormat format;
        format.setFontPointSize(value);
        m_editor->mergeCurrentCharFormat(format);
    });
    connect(image, &QPushButton::clicked, this, &NewDocumentDialog::insertImage);
    connect(table, &QPushButton::clicked, this, &NewDocumentDialog::insertTable);
    connect(pageBreak, &QPushButton::clicked, this,
            &NewDocumentDialog::insertPageBreak);
    connect(saveDraftButton, &QPushButton::clicked, this, [this] {
        if (!m_database) {
            QMessageBox::information(this, tr("Drafts"),
                                     tr("Local history is unavailable."));
            return;
        }
        bool accepted = false;
        const QString name = QInputDialog::getText(
            this, tr("Save flowing-document draft"), tr("Draft name:"),
            QLineEdit::Normal,
            tr("Document %1").arg(QDateTime::currentDateTime().toString(
                QStringLiteral("yyyy-MM-dd HH:mm"))),
            &accepted);
        if (!accepted || name.trimmed().isEmpty())
            return;
        const QString path = QDir(AppPaths::draftsDir())
                                 .filePath(QStringLiteral("flow-%1.json")
                                               .arg(QUuid::createUuid().toString(
                                                   QUuid::WithoutBraces)));
        QString error;
        if (!saveDraftToFile(name.trimmed(), path, &error)) {
            QMessageBox::warning(this, tr("Cannot save draft"), error);
            return;
        }
        QMessageBox::information(this, tr("Draft saved"),
                                 tr("The flowing document draft was saved locally."));
    });
    connect(previewButton, &QPushButton::clicked, this, [this] {
        QTextDocument document;
        document.setHtml(m_editor->toHtml());
        const QList<QImage> pages = FlowDocument::renderPages(
            document, flowSettings(), 0.85);
        QDialog preview(this);
        preview.setWindowTitle(tr("Page preview"));
        preview.resize(760, 820);
        auto *scroll = new QScrollArea(&preview);
        scroll->setWidgetResizable(true);
        auto *container = new QWidget(scroll);
        auto *column = new QVBoxLayout(container);
        for (int index = 0; index < pages.size(); ++index) {
            auto *label = new QLabel(container);
            label->setPixmap(QPixmap::fromImage(pages.at(index)));
            label->setAlignment(Qt::AlignCenter);
            label->setToolTip(tr("Page %1").arg(index + 1));
            column->addWidget(label);
        }
        scroll->setWidget(container);
        auto *layout = new QVBoxLayout(&preview);
        layout->addWidget(scroll, 1);
        auto *close = new QDialogButtonBox(QDialogButtonBox::Close, &preview);
        connect(close, &QDialogButtonBox::rejected, &preview, &QDialog::reject);
        layout->addWidget(close);
        preview.exec();
    });
    connect(bullet, &QPushButton::clicked, this, [this] {
        QTextCursor cursor = m_editor->textCursor();
        QTextListFormat format;
        format.setStyle(QTextListFormat::ListDisc);
        cursor.createList(format);
    });
    connect(numbered, &QPushButton::clicked, this, [this] {
        QTextCursor cursor = m_editor->textCursor();
        QTextListFormat format;
        format.setStyle(QTextListFormat::ListDecimal);
        cursor.createList(format);
    });
    const auto alignment = [this](Qt::Alignment align) {
        m_editor->setAlignment(align);
    };
    connect(alignLeft, &QPushButton::clicked, this,
            [alignment] { alignment(Qt::AlignLeft); });
    connect(alignCenter, &QPushButton::clicked, this,
            [alignment] { alignment(Qt::AlignHCenter); });
    connect(alignRight, &QPushButton::clicked, this,
            [alignment] { alignment(Qt::AlignRight); });
    connect(alignJustify, &QPushButton::clicked, this,
            [alignment] { alignment(Qt::AlignJustify); });
    connect(indentMore, &QPushButton::clicked, this, [this] {
        QTextBlockFormat format = m_editor->textCursor().blockFormat();
        format.setIndent(format.indent() + 1);
        m_editor->textCursor().setBlockFormat(format);
    });
    connect(indentLess, &QPushButton::clicked, this, [this] {
        QTextBlockFormat format = m_editor->textCursor().blockFormat();
        format.setIndent(std::max(0, format.indent() - 1));
        m_editor->textCursor().setBlockFormat(format);
    });
}

QString NewDocumentDialog::html() const
{
    return m_editor ? m_editor->toHtml() : QString();
}

void NewDocumentDialog::setHtml(const QString &html)
{
    if (m_editor)
        m_editor->setHtml(html);
}

QSizeF NewDocumentDialog::pageSizePoints() const
{
    QSizeF size = m_pageSize->currentData().toSizeF();
    if (!size.isValid() || size.isEmpty())
        size = QSizeF(595, 842);
    if (!portrait())
        size.transpose();
    return size;
}

bool NewDocumentDialog::portrait() const
{
    return m_orientation->currentData().toInt() == 0;
}

QJsonObject NewDocumentDialog::flowState() const
{
    FlowSettings settings = flowSettings();
    QJsonObject state;
    state.insert(QStringLiteral("version"), 1);
    state.insert(QStringLiteral("html"), m_editor->toHtml());
    state.insert(QStringLiteral("pageWidth"), settings.pageSizePt.width());
    state.insert(QStringLiteral("pageHeight"), settings.pageSizePt.height());
    state.insert(QStringLiteral("pageSizeIndex"), m_pageSize->currentIndex());
    state.insert(QStringLiteral("orientation"), m_orientation->currentIndex());
    state.insert(QStringLiteral("margin"), m_margin->value());
    state.insert(QStringLiteral("headerLeft"), settings.headerLeft);
    state.insert(QStringLiteral("headerCenter"), settings.headerCenter);
    state.insert(QStringLiteral("headerRight"), settings.headerRight);
    state.insert(QStringLiteral("footerLeft"), settings.footerLeft);
    state.insert(QStringLiteral("footerCenter"), settings.footerCenter);
    state.insert(QStringLiteral("footerRight"), settings.footerRight);
    state.insert(QStringLiteral("headerSpacing"), settings.headerSpacingPt);
    state.insert(QStringLiteral("footerSpacing"), settings.footerSpacingPt);
    state.insert(QStringLiteral("startPage"), settings.startPageNumber);
    state.insert(QStringLiteral("skipFirst"), settings.skipFirstPageHeaderFooter);
    return state;
}

bool NewDocumentDialog::restoreFlowState(const QJsonObject &state, QString *error)
{
    if (state.value(QStringLiteral("version")).toInt() != 1) {
        if (error)
            *error = tr("Unsupported flowing-document draft version.");
        return false;
    }
    if (!state.contains(QStringLiteral("html"))) {
        if (error)
            *error = tr("The flowing-document draft is damaged.");
        return false;
    }
    setHtml(state.value(QStringLiteral("html")).toString());
    const int pageIndex = state.value(QStringLiteral("pageSizeIndex")).toInt(0);
    if (pageIndex >= 0 && pageIndex < m_pageSize->count())
        m_pageSize->setCurrentIndex(pageIndex);
    const int orientation = state.value(QStringLiteral("orientation")).toInt(0);
    if (orientation >= 0 && orientation < m_orientation->count())
        m_orientation->setCurrentIndex(orientation);
    m_margin->setValue(state.value(QStringLiteral("margin")).toDouble(20));
    m_headerLeft->setText(state.value(QStringLiteral("headerLeft")).toString());
    m_headerCenter->setText(state.value(QStringLiteral("headerCenter")).toString());
    m_headerRight->setText(state.value(QStringLiteral("headerRight")).toString());
    m_footerLeft->setText(state.value(QStringLiteral("footerLeft")).toString());
    m_footerCenter->setText(state.value(QStringLiteral("footerCenter")).toString());
    m_footerRight->setText(state.value(QStringLiteral("footerRight")).toString());
    m_headerSpacing->setValue(
        state.value(QStringLiteral("headerSpacing")).toDouble(8));
    m_footerSpacing->setValue(
        state.value(QStringLiteral("footerSpacing")).toDouble(8));
    m_startPage->setValue(state.value(QStringLiteral("startPage")).toInt(1));
    m_skipFirstHeader->setChecked(
        state.value(QStringLiteral("skipFirst")).toBool());
    return true;
}

bool NewDocumentDialog::saveDraftToFile(const QString &name,
                                        const QString &path, QString *error)
{
    if (!m_database) {
        if (error)
            *error = tr("Local history is unavailable.");
        return false;
    }
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (error)
            *error = tr("The drafts folder is unavailable.");
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray bytes = QJsonDocument(flowState()).toJson(QJsonDocument::Compact);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    if (m_database->saveDraft(QStringLiteral("flow"), QStringLiteral(""), name,
                              path, 0, 0) <= 0) {
        if (error)
            *error = m_database->lastError();
        return false;
    }
    return true;
}

bool NewDocumentDialog::loadDraftFromFile(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        if (error)
            *error = tr("The flowing-document draft is damaged.");
        return false;
    }
    return restoreFlowState(document.object(), error);
}

bool NewDocumentDialog::exportToPdf(const QString &path, QString *error)
{
    if (!m_editor)
        return false;
    if (m_editor->toPlainText().trimmed().isEmpty()) {
        if (error)
            *error = tr("The document is empty.");
        return false;
    }
    QTextDocument document;
    document.setHtml(m_editor->toHtml());
    if (!FlowDocument::exportPdf(document, flowSettings(), path, error))
        return false;
    if (!QFileInfo::exists(path) || QFileInfo(path).size() == 0) {
        if (error)
            *error = tr("The PDF file could not be written.");
        return false;
    }
    return true;
}

FlowSettings NewDocumentDialog::flowSettings() const
{
    FlowSettings settings;
    settings.pageSizePt = pageSizePoints();
    const qreal margin = m_margin->value() * 72.0 / 25.4;
    settings.marginsPt = QMarginsF(margin, margin, margin, margin);
    settings.headerLeft = m_headerLeft->text();
    settings.headerCenter = m_headerCenter->text();
    settings.headerRight = m_headerRight->text();
    settings.footerLeft = m_footerLeft->text();
    settings.footerCenter = m_footerCenter->text();
    settings.footerRight = m_footerRight->text();
    settings.headerSpacingPt = m_headerSpacing->value();
    settings.footerSpacingPt = m_footerSpacing->value();
    settings.startPageNumber = m_startPage->value();
    settings.skipFirstPageHeaderFooter = m_skipFirstHeader->isChecked();
    return settings;
}

void NewDocumentDialog::insertPageBreak()
{
    QTextCursor cursor = m_editor->textCursor();
    cursor.insertBlock();
    QTextBlockFormat format = cursor.blockFormat();
    format.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
    cursor.setBlockFormat(format);
    m_editor->setTextCursor(cursor);
}

void NewDocumentDialog::insertImage()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Insert image"), Settings::lastDirectory(),
        tr("Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!insertImageFile(path, &error))
        QMessageBox::warning(this, tr("Cannot insert image"), error);
}

bool NewDocumentDialog::insertImageFile(const QString &path, QString *error)
{
    QImage image(path);
    if (image.isNull()) {
        if (error)
            *error = tr("The image could not be read.");
        return false;
    }
    if (image.width() > 640)
        image = image.scaledToWidth(640, Qt::SmoothTransformation);
    QTextCursor cursor = m_editor->textCursor();
    const QUrl url = QUrl::fromLocalFile(path);
    m_editor->document()->addResource(QTextDocument::ImageResource, url, image);
    QTextImageFormat format;
    format.setName(url.toString());
    format.setWidth(image.width());
    format.setHeight(image.height());
    cursor.insertImage(format);
    return true;
}

void NewDocumentDialog::insertTableRows(int rows, int columns)
{
    QTextCursor cursor = m_editor->textCursor();
    QTextTableFormat format;
    format.setBorder(0.8);
    format.setCellPadding(4);
    format.setCellSpacing(0);
    format.setBorderCollapse(true);
    cursor.insertTable(std::max(1, rows), std::max(1, columns), format);
}

void NewDocumentDialog::insertTable()
{
    insertTableRows(3, 3);
}

}  // namespace df
