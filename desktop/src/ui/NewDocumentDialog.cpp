#include "ui/NewDocumentDialog.h"

#include <QComboBox>
#include <QDir>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QMessageBox>
#include <QPageLayout>
#include <QPdfWriter>
#include <QPushButton>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextImageFormat>
#include <QUrl>
#include <QTextTable>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include "core/Settings.h"

namespace df {

NewDocumentDialog::NewDocumentDialog(QWidget *parent) : QDialog(parent)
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
    toolbar->addWidget(image);
    toolbar->addWidget(table);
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

    auto *buttons = new QDialogButtonBox(this);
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

bool NewDocumentDialog::exportToPdf(const QString &path, QString *error)
{
    if (!m_editor)
        return false;
    if (m_editor->toPlainText().trimmed().isEmpty()) {
        if (error)
            *error = tr("The document is empty.");
        return false;
    }
    const QSizeF size = pageSizePoints();
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(size, QPageSize::Point));
    writer.setPageMargins(
        QMarginsF(m_margin->value(), m_margin->value(), m_margin->value(),
                  m_margin->value()),
        QPageLayout::Millimeter);
    writer.setTitle(tr("DocForge document"));
    writer.setCreator(QStringLiteral("DocForge Desktop"));
    writer.setResolution(300);

    QTextDocument document;
    document.setHtml(m_editor->toHtml());
    document.setDocumentMargin(0);
    document.print(&writer);
    if (!QFileInfo::exists(path) || QFileInfo(path).size() == 0) {
        if (error)
            *error = tr("The PDF file could not be written.");
        return false;
    }
    return true;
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
