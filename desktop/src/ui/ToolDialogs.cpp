#include "ui/ToolDialogs.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#include "core/PageSelection.h"
#include "core/Settings.h"

namespace df {
namespace {

QString defaultDirectoryFor(const QStringList &inputs)
{
    const QString stored = Settings::lastDirectory();
    if (!stored.isEmpty() && QFileInfo(stored).isDir())
        return stored;
    if (!inputs.isEmpty())
        return QFileInfo(inputs.front()).absolutePath();
    return QDir::homePath();
}

void addStandardButtons(ToolDialog *dialog, QVBoxLayout *layout,
                        const QString &acceptText = QString())
{
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok |
                                         QDialogButtonBox::Cancel,
                                         dialog);
    if (buttons->button(QDialogButtonBox::Ok) && !acceptText.isEmpty())
        buttons->button(QDialogButtonBox::Ok)->setText(acceptText);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog,
                     &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog,
                     &QDialog::reject);
    layout->addWidget(buttons);
}

QString pagesHelp()
{
    return QObject::tr("Use page numbers and ranges, for example 1-3,7,9-z. "
                       "\"1-z\" selects every page.");
}

}  // namespace

ToolDialog::ToolDialog(const QString &title, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(title);
    setModal(true);
    setMinimumWidth(520);
}

void ToolDialog::setRequestBase(const QStringList &inputs)
{
    m_request.inputs = inputs;
    m_request.baseName = inputBaseName();
    m_request.outputDir = defaultDirectoryFor(inputs);
}

QString ToolDialog::inputBaseName() const
{
    if (m_request.inputs.isEmpty())
        return QStringLiteral("document");
    const QString stem = QFileInfo(m_request.inputs.front()).completeBaseName();
    return stem.isEmpty() ? QStringLiteral("document") : stem;
}

QWidget *ToolDialog::createOutputRow(QFormLayout *form, const QString &label)
{
    auto *row = new QWidget(this);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    m_outputDirEdit = new QLineEdit(m_request.outputDir, row);
    auto *browse = new QToolButton(row);
    browse->setText(QStringLiteral("…"));
    browse->setToolTip(tr("Choose output folder"));
    layout->addWidget(m_outputDirEdit, 1);
    layout->addWidget(browse);
    connect(browse, &QToolButton::clicked, this, [this] {
        const QString directory = QFileDialog::getExistingDirectory(
            this, tr("Choose output folder"), m_outputDirEdit->text());
        if (!directory.isEmpty())
            m_outputDirEdit->setText(directory);
    });
    form->addRow(label, row);
    return row;
}

QString ToolDialog::outputDirectory() const
{
    return m_outputDirEdit ? m_outputDirEdit->text().trimmed() : QString();
}

bool ToolDialog::validateOutputDirectory()
{
    const QString directory = outputDirectory();
    if (directory.isEmpty()) {
        QMessageBox::warning(this, windowTitle(),
                             tr("Choose an output folder."));
        return false;
    }
    if (!QDir().mkpath(directory) || !QFileInfo(directory).isDir() ||
        !QFileInfo(directory).isWritable()) {
        QMessageBox::warning(
            this, windowTitle(),
            tr("The output folder is not writable:\n%1").arg(directory));
        return false;
    }
    return true;
}

void ToolDialog::accept()
{
    if (!validateDialog())
        return;
    if (!validateOutputDirectory())
        return;
    m_request.outputDir = QDir(outputDirectory()).absolutePath();
    Settings::setLastDirectory(m_request.outputDir);
    QDialog::accept();
}

FileListWidget::FileListWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_list = new QListWidget(this);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    layout->addWidget(m_list, 1);

    auto *buttons = new QVBoxLayout;
    auto addButton = [this, buttons](const QString &text, auto slot) {
        auto *button = new QPushButton(text, this);
        button->setMinimumWidth(92);
        buttons->addWidget(button);
        connect(button, &QPushButton::clicked, this, slot);
    };
    addButton(tr("Add…"), [this] { addFiles(); });
    addButton(tr("Remove"), [this] { removeSelected(); });
    addButton(tr("Move up"), [this] { move(-1); });
    addButton(tr("Move down"), [this] { move(1); });
    buttons->addStretch();
    layout->addLayout(buttons);
}

void FileListWidget::setFilter(const QString &filter)
{
    m_filter = filter;
}

void FileListWidget::addPaths(const QStringList &paths)
{
    for (const QString &path : paths) {
        auto *item = new QListWidgetItem(QFileInfo(path).fileName(), m_list);
        item->setData(Qt::UserRole, QFileInfo(path).absoluteFilePath());
        item->setToolTip(path);
    }
}

QStringList FileListWidget::paths() const
{
    QStringList result;
    for (int row = 0; row < m_list->count(); ++row)
        result.append(m_list->item(row)->data(Qt::UserRole).toString());
    return result;
}

int FileListWidget::count() const
{
    return m_list->count();
}

void FileListWidget::addFiles()
{
    const QString filter = m_filter.isEmpty()
                               ? tr("Documents (*.pdf)")
                               : m_filter;
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Add files"), Settings::lastDirectory(), filter);
    if (!files.isEmpty())
        addPaths(files);
}

void FileListWidget::removeSelected()
{
    const QList<QListWidgetItem *> selected = m_list->selectedItems();
    for (QListWidgetItem *item : selected)
        delete item;
}

void FileListWidget::move(int delta)
{
    const int row = m_list->currentRow();
    const int target = row + delta;
    if (row < 0 || target < 0 || target >= m_list->count())
        return;
    QListWidgetItem *item = m_list->takeItem(row);
    m_list->insertItem(target, item);
    m_list->setCurrentRow(target);
}

MergeDialog::MergeDialog(const QStringList &initialInputs, QWidget *parent)
    : ToolDialog(tr("Merge PDFs"), parent)
{
    setRequestBase(initialInputs);
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Documents are merged in the order shown. The source files are never modified."),
        this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    m_files = new FileListWidget(this);
    m_files->setFilter(tr("PDF documents (*.pdf)"));
    m_files->addPaths(initialInputs);
    layout->addWidget(m_files, 1);

    auto *form = new QFormLayout;
    m_nameEdit = new QLineEdit(tr("merged.pdf"), this);
    form->addRow(tr("Output file name"), m_nameEdit);
    createOutputRow(form, tr("Output folder"));
    layout->addLayout(form);
    addStandardButtons(this, layout, tr("Merge"));
    resize(620, 460);
}

bool MergeDialog::validateDialog()
{
    const QStringList files = m_files->paths();
    if (files.size() < 2) {
        QMessageBox::warning(this, windowTitle(),
                             tr("Add at least two PDF files to merge."));
        return false;
    }
    for (const QString &file : files) {
        if (!QFileInfo(file).isFile() ||
            QFileInfo(file).suffix().compare(QStringLiteral("pdf"),
                                             Qt::CaseInsensitive) != 0) {
            QMessageBox::warning(
                this, windowTitle(),
                tr("Not a readable PDF file:\n%1").arg(file));
            return false;
        }
    }
    QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty())
        name = QStringLiteral("merged.pdf");
    if (!name.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
        name += QStringLiteral(".pdf");
    MergeOptions options;
    options.outputName = name;
    m_request.operation.kind = OperationKind::Merge;
    m_request.operation.options = options;
    m_request.baseName = QFileInfo(name).completeBaseName();
    return true;
}

SplitDialog::SplitDialog(const QString &input, int pageCount, QWidget *parent)
    : ToolDialog(tr("Split PDF"), parent), m_input(input), m_pageCount(pageCount)
{
    setRequestBase({input});
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_mode = new QComboBox(this);
    m_mode->addItem(tr("One file per page"), int(SplitMode::EachPage));
    m_mode->addItem(tr("Fixed-size chunks"), int(SplitMode::Chunks));
    m_mode->addItem(tr("Custom ranges"), int(SplitMode::Ranges));
    form->addRow(tr("Split mode"), m_mode);

    m_chunkSize = new QSpinBox(this);
    m_chunkSize->setRange(1, 500);
    m_chunkSize->setValue(10);
    form->addRow(tr("Pages per chunk"), m_chunkSize);

    m_ranges = new QTableWidget(0, 2, this);
    m_ranges->setHorizontalHeaderLabels({tr("Pages"), tr("Output name")});
    m_ranges->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_ranges->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_ranges->verticalHeader()->hide();
    m_ranges->setMinimumHeight(150);
    form->addRow(tr("Ranges"), m_ranges);
    layout->addLayout(form);

    auto *rangeButtons = new QHBoxLayout;
    auto *addRange = new QPushButton(tr("Add range"), this);
    auto *removeRange = new QPushButton(tr("Remove range"), this);
    rangeButtons->addWidget(addRange);
    rangeButtons->addWidget(removeRange);
    rangeButtons->addStretch();
    layout->addLayout(rangeButtons);
    connect(addRange, &QPushButton::clicked, this, [this] {
        const int row = m_ranges->rowCount();
        m_ranges->insertRow(row);
        m_ranges->setItem(row, 0, new QTableWidgetItem(QString()));
        m_ranges->setItem(row, 1, new QTableWidgetItem(QString()));
    });
    connect(removeRange, &QPushButton::clicked, this, [this] {
        if (m_ranges->currentRow() >= 0)
            m_ranges->removeRow(m_ranges->currentRow());
    });

    createOutputRow(form, tr("Output folder"));
    connect(m_mode, &QComboBox::currentIndexChanged, this,
            [this] { updateMode(); });
    addStandardButtons(this, layout, tr("Split"));
    updateMode();
    resize(620, 430);
}

void SplitDialog::updateMode()
{
    const auto mode = SplitMode(m_mode->currentData().toInt());
    m_chunkSize->setEnabled(mode == SplitMode::Chunks);
    m_ranges->setEnabled(mode == SplitMode::Ranges);
}

bool SplitDialog::validateDialog()
{
    SplitOptions options;
    options.mode = SplitMode(m_mode->currentData().toInt());
    options.chunkSize = m_chunkSize->value();
    if (options.mode == SplitMode::Ranges) {
        for (int row = 0; row < m_ranges->rowCount(); ++row) {
            const QString pages =
                m_ranges->item(row, 0) ? m_ranges->item(row, 0)->text().trimmed()
                                       : QString();
            if (pages.isEmpty())
                continue;
            try {
                parsePageSelection(pages, m_pageCount);
            } catch (const PageSelectionError &error) {
                QMessageBox::warning(this, windowTitle(), error.message());
                return false;
            }
            options.ranges.append(
                {m_ranges->item(row, 1) ? m_ranges->item(row, 1)->text().trimmed()
                                        : QString(),
                 pages});
        }
        if (options.ranges.isEmpty()) {
            QMessageBox::warning(this, windowTitle(),
                                 tr("Add at least one page range."));
            return false;
        }
    }
    if (options.mode == SplitMode::EachPage && m_pageCount > 200) {
        QMessageBox::warning(
            this, windowTitle(),
            tr("This document has %1 pages. Splitting into one file per page is limited to 200 outputs.")
                .arg(m_pageCount));
        return false;
    }
    m_request.operation.kind = OperationKind::Split;
    m_request.operation.options = options;
    return true;
}

PagesDialog::PagesDialog(OperationKind kind, const QString &input, int pageCount,
                         QWidget *parent)
    : ToolDialog(kind == OperationKind::RemovePages ? tr("Remove pages")
                                                     : tr("Extract pages"),
                 parent),
      m_kind(kind),
      m_input(input),
      m_pageCount(pageCount)
{
    setRequestBase({input});
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_pages = new QLineEdit(this);
    m_pages->setText(kind == OperationKind::ExtractPages
                         ? QStringLiteral("1-z")
                         : QString());
    m_pages->setPlaceholderText(tr("e.g. 1-3,7,9-z"));
    form->addRow(tr("Pages"), m_pages);
    layout->addLayout(form);
    auto *hint = new QLabel(pagesHelp(), this);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(hint);
    createOutputRow(form, tr("Output folder"));
    addStandardButtons(this, layout,
                       kind == OperationKind::RemovePages ? tr("Remove")
                                                          : tr("Extract"));
    resize(540, 240);
}

bool PagesDialog::validateDialog()
{
    QList<int> selected;
    try {
        selected = parsePageSelection(m_pages->text(), m_pageCount);
    } catch (const PageSelectionError &error) {
        QMessageBox::warning(this, windowTitle(), error.message());
        return false;
    }
    if (m_kind == OperationKind::RemovePages && selected.size() == m_pageCount) {
        QMessageBox::warning(this, windowTitle(),
                             tr("No pages would remain in the document."));
        return false;
    }
    m_request.operation.kind = m_kind;
    m_request.operation.options = PagesOptions{m_pages->text().trimmed()};
    return true;
}

ReorderDialog::ReorderDialog(const QString &input, int pageCount,
                             QWidget *parent)
    : ToolDialog(tr("Reorder pages"), parent), m_input(input), m_pageCount(pageCount)
{
    setRequestBase({input});
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_order = new QLineEdit(QStringLiteral("1-z"), this);
    m_order->setPlaceholderText(tr("e.g. 3,1,2,5-8"));
    form->addRow(tr("New page order"), m_order);
    createOutputRow(form, tr("Output folder"));
    layout->addLayout(form);
    auto *hint = new QLabel(
        tr("List source pages in the desired order. Pages may be repeated or omitted. "
           "Ranges are allowed."),
        this);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(hint);
    addStandardButtons(this, layout, tr("Reorder"));
    resize(540, 240);
}

bool ReorderDialog::validateDialog()
{
    try {
        const QList<int> order = parsePageSelection(m_order->text(), m_pageCount);
        ReorderOptions options;
        options.order = order;
        m_request.operation.kind = OperationKind::ReorderPages;
        m_request.operation.options = options;
        return true;
    } catch (const PageSelectionError &error) {
        QMessageBox::warning(this, windowTitle(), error.message());
        return false;
    }
}

RotateDialog::RotateDialog(const QString &input, int pageCount, QWidget *parent)
    : ToolDialog(tr("Rotate pages"), parent), m_input(input), m_pageCount(pageCount)
{
    setRequestBase({input});
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_angle = new QComboBox(this);
    m_angle->addItem(tr("Clockwise 90°"), 90);
    m_angle->addItem(tr("180°"), 180);
    m_angle->addItem(tr("Counter-clockwise 90°"), -90);
    m_angle->addItem(tr("270°"), 270);
    form->addRow(tr("Rotation"), m_angle);
    m_pages = new QLineEdit(QStringLiteral("1-z"), this);
    form->addRow(tr("Pages"), m_pages);
    createOutputRow(form, tr("Output folder"));
    layout->addLayout(form);
    auto *hint = new QLabel(pagesHelp(), this);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(hint);
    addStandardButtons(this, layout, tr("Rotate"));
    resize(540, 240);
}

bool RotateDialog::validateDialog()
{
    try {
        parsePageSelection(m_pages->text(), m_pageCount);
    } catch (const PageSelectionError &error) {
        QMessageBox::warning(this, windowTitle(), error.message());
        return false;
    }
    RotateOptions options;
    options.rotations.append({m_angle->currentData().toInt(), m_pages->text().trimmed()});
    m_request.operation.kind = OperationKind::RotatePages;
    m_request.operation.options = options;
    return true;
}

BlankDialog::BlankDialog(const QString &input, int pageCount, QWidget *parent)
    : ToolDialog(tr("Insert blank pages"), parent), m_input(input)
{
    setRequestBase({input});
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_afterPage = new QSpinBox(this);
    m_afterPage->setRange(0, pageCount);
    m_afterPage->setValue(pageCount);
    m_afterPage->setSpecialValueText(tr("At the beginning"));
    form->addRow(tr("Insert after page"), m_afterPage);

    m_count = new QSpinBox(this);
    m_count->setRange(1, 20);
    form->addRow(tr("Number of pages"), m_count);

    m_sizeMode = new QComboBox(this);
    m_sizeMode->addItem(tr("Same size as the document"), 0);
    m_sizeMode->addItem(tr("A4"), 1);
    m_sizeMode->addItem(tr("A5"), 2);
    m_sizeMode->addItem(tr("US Letter"), 3);
    m_sizeMode->addItem(tr("Custom"), 4);
    form->addRow(tr("Page size"), m_sizeMode);

    m_widthMm = new QDoubleSpinBox(this);
    m_widthMm->setRange(10, 2000);
    m_widthMm->setValue(210);
    m_widthMm->setSuffix(tr(" mm"));
    form->addRow(tr("Width"), m_widthMm);
    m_heightMm = new QDoubleSpinBox(this);
    m_heightMm->setRange(10, 2000);
    m_heightMm->setValue(297);
    m_heightMm->setSuffix(tr(" mm"));
    form->addRow(tr("Height"), m_heightMm);

    createOutputRow(form, tr("Output folder"));
    layout->addLayout(form);
    connect(m_sizeMode, &QComboBox::currentIndexChanged, this,
            [this] { updateSizeMode(); });
    addStandardButtons(this, layout, tr("Insert"));
    updateSizeMode();
    resize(540, 340);
}

void BlankDialog::updateSizeMode()
{
    const int mode = m_sizeMode->currentData().toInt();
    if (mode == 1) {
        m_widthMm->setValue(210);
        m_heightMm->setValue(297);
    } else if (mode == 2) {
        m_widthMm->setValue(148);
        m_heightMm->setValue(210);
    } else if (mode == 3) {
        m_widthMm->setValue(215.9);
        m_heightMm->setValue(279.4);
    }
    const bool custom = mode == 4;
    m_widthMm->setEnabled(custom);
    m_heightMm->setEnabled(custom);
}

bool BlankDialog::validateDialog()
{
    BlankOptions options;
    options.afterPage = m_afterPage->value();
    options.count = m_count->value();
    options.useFirstPageSize = m_sizeMode->currentData().toInt() == 0;
    options.widthPt = m_widthMm->value() * 72.0 / 25.4;
    options.heightPt = m_heightMm->value() * 72.0 / 25.4;
    m_request.operation.kind = OperationKind::InsertBlank;
    m_request.operation.options = options;
    return true;
}

CompressDialog::CompressDialog(const QString &input, QWidget *parent)
    : ToolDialog(tr("Compress PDF"), parent), m_input(input)
{
    setRequestBase({input});
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_preset = new QComboBox(this);
    m_preset->addItem(tr("Lossless structural compression"), int(CompressionPreset::Lossless));
    m_preset->addItem(tr("Balanced (150 dpi images)"), int(CompressionPreset::Balanced));
    m_preset->addItem(tr("Strong (smaller images)"), int(CompressionPreset::High));
    m_preset->setCurrentIndex(1);
    form->addRow(tr("Preset"), m_preset);
    m_dpi = new QSpinBox(this);
    m_dpi->setRange(72, 300);
    m_dpi->setValue(110);
    form->addRow(tr("Image resolution"), m_dpi);
    m_quality = new QSpinBox(this);
    m_quality->setRange(30, 95);
    m_quality->setValue(62);
    form->addRow(tr("JPEG quality"), m_quality);
    createOutputRow(form, tr("Output folder"));
    layout->addLayout(form);
    auto *hint = new QLabel(
        tr("Ghostscript is used for image downsampling when it is available. "
           "The generated file is validated before it is published."),
        this);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(hint);
    connect(m_preset, &QComboBox::currentIndexChanged, this,
            [this] { updatePreset(); });
    addStandardButtons(this, layout, tr("Compress"));
    updatePreset();
    resize(560, 300);
}

void CompressDialog::updatePreset()
{
    const bool strong =
        CompressionPreset(m_preset->currentData().toInt()) == CompressionPreset::High;
    m_dpi->setEnabled(strong);
    m_quality->setEnabled(strong);
}

bool CompressDialog::validateDialog()
{
    CompressOptions options;
    options.preset = CompressionPreset(m_preset->currentData().toInt());
    options.dpi = m_dpi->value();
    options.quality = m_quality->value();
    m_request.operation.kind = OperationKind::Compress;
    m_request.operation.options = options;
    return true;
}

RenderImagesDialog::RenderImagesDialog(const QString &input, int pageCount,
                                       QWidget *parent)
    : ToolDialog(tr("Convert pages to images"), parent),
      m_input(input),
      m_pageCount(pageCount)
{
    setRequestBase({input});
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_pages = new QLineEdit(QStringLiteral("1-z"), this);
    form->addRow(tr("Pages"), m_pages);
    m_dpi = new QSpinBox(this);
    m_dpi->setRange(72, 300);
    m_dpi->setValue(150);
    m_dpi->setSuffix(tr(" dpi"));
    form->addRow(tr("Resolution"), m_dpi);
    m_format = new QComboBox(this);
    m_format->addItem(tr("PNG"), int(RasterFormat::Png));
    m_format->addItem(tr("JPEG"), int(RasterFormat::Jpeg));
    form->addRow(tr("Format"), m_format);
    createOutputRow(form, tr("Output folder"));
    layout->addLayout(form);
    auto *hint = new QLabel(tr("At most 100 pages can be exported in one job."), this);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(hint);
    addStandardButtons(this, layout, tr("Export"));
    resize(540, 280);
}

bool RenderImagesDialog::validateDialog()
{
    QList<int> selected;
    try {
        selected = parsePageSelection(m_pages->text(), m_pageCount);
    } catch (const PageSelectionError &error) {
        QMessageBox::warning(this, windowTitle(), error.message());
        return false;
    }
    if (selected.size() > 100) {
        QMessageBox::warning(this, windowTitle(),
                             tr("Select at most 100 pages."));
        return false;
    }
    RenderImagesOptions options;
    options.pages = m_pages->text().trimmed();
    options.dpi = m_dpi->value();
    options.format = RasterFormat(m_format->currentData().toInt());
    m_request.operation.kind = OperationKind::PdfToImages;
    m_request.operation.options = options;
    return true;
}

ImagesToPdfDialog::ImagesToPdfDialog(const QStringList &initialInputs,
                                     QWidget *parent)
    : ToolDialog(tr("Convert images to PDF"), parent)
{
    setRequestBase(initialInputs);
    auto *layout = new QVBoxLayout(this);
    m_files = new FileListWidget(this);
    m_files->setFilter(tr("Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp)"));
    m_files->addPaths(initialInputs);
    layout->addWidget(m_files, 1);

    auto *form = new QFormLayout;
    m_pageSize = new QComboBox(this);
    m_pageSize->addItem(tr("Auto (first image size)"), QStringLiteral("auto"));
    m_pageSize->addItem(tr("A4"), QStringLiteral("a4"));
    m_pageSize->addItem(tr("A3"), QStringLiteral("a3"));
    m_pageSize->addItem(tr("US Letter"), QStringLiteral("letter"));
    m_pageSize->addItem(tr("US Legal"), QStringLiteral("legal"));
    form->addRow(tr("Page size"), m_pageSize);
    m_margin = new QSpinBox(this);
    m_margin->setRange(0, 100);
    m_margin->setSuffix(tr(" mm"));
    form->addRow(tr("Margin"), m_margin);
    m_nameEdit = new QLineEdit(tr("images.pdf"), this);
    form->addRow(tr("Output file name"), m_nameEdit);
    createOutputRow(form, tr("Output folder"));
    layout->addLayout(form);
    addStandardButtons(this, layout, tr("Create PDF"));
    resize(620, 460);
}

bool ImagesToPdfDialog::validateDialog()
{
    const QStringList files = m_files->paths();
    if (files.isEmpty()) {
        QMessageBox::warning(this, windowTitle(),
                             tr("Add at least one image."));
        return false;
    }
    for (const QString &file : files) {
        QImageReader reader(file);
        if (!reader.canRead()) {
            QMessageBox::warning(
                this, windowTitle(),
                tr("Unsupported or unreadable image:\n%1").arg(file));
            return false;
        }
    }
    QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty())
        name = QStringLiteral("images.pdf");
    if (!name.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
        name += QStringLiteral(".pdf");
    ImagesToPdfOptions options;
    options.pageSize = m_pageSize->currentData().toString();
    options.marginMm = m_margin->value();
    options.outputName = name;
    m_request.operation.kind = OperationKind::ImagesToPdf;
    m_request.operation.options = options;
    m_request.baseName = QFileInfo(name).completeBaseName();
    return true;
}

MetadataDialog::MetadataDialog(const QString &input, const QVariantMap &values,
                               QWidget *parent)
    : ToolDialog(tr("Metadata"), parent), m_input(input)
{
    setRequestBase({input});
    auto *layout = new QVBoxLayout(this);
    m_removeAll = new QCheckBox(tr("Remove all document metadata"), this);
    layout->addWidget(m_removeAll);

    auto *form = new QFormLayout;
    auto addField = [this, form, values](const QString &label, const QString &key) {
        auto *edit = new QLineEdit(values.value(key).toString(), this);
        edit->setObjectName(key);
        form->addRow(label, edit);
        return edit;
    };
    m_title = addField(tr("Title"), QStringLiteral("title"));
    m_author = addField(tr("Author"), QStringLiteral("author"));
    m_subject = addField(tr("Subject"), QStringLiteral("subject"));
    m_keywords = addField(tr("Keywords"), QStringLiteral("keywords"));
    m_creator = addField(tr("Creator"), QStringLiteral("creator"));
    m_producer = addField(tr("Producer"), QStringLiteral("producer"));
    layout->addLayout(form);
    createOutputRow(form, tr("Output folder"));
    auto *hint = new QLabel(
        tr("Metadata is written by qpdf. The source document is preserved."), this);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(hint);
    connect(m_removeAll, &QCheckBox::toggled, this,
            [this] { updateEnabled(); });
    addStandardButtons(this, layout, tr("Save"));
    updateEnabled();
    resize(560, 380);
}

void MetadataDialog::updateEnabled()
{
    const bool enabled = !m_removeAll->isChecked();
    for (QLineEdit *field : {m_title, m_author, m_subject, m_keywords, m_creator,
                             m_producer})
        field->setEnabled(enabled);
}

bool MetadataDialog::validateDialog()
{
    if (m_removeAll->isChecked()) {
        m_request.operation.kind = OperationKind::MetadataStrip;
        m_request.operation.options = std::monostate{};
        return true;
    }
    MetadataOptions options;
    options.title = m_title->text();
    options.author = m_author->text();
    options.subject = m_subject->text();
    options.keywords = m_keywords->text();
    options.creator = m_creator->text();
    options.producer = m_producer->text();
    m_request.operation.kind = OperationKind::MetadataEdit;
    m_request.operation.options = options;
    return true;
}

SimpleOperationDialog::SimpleOperationDialog(OperationKind kind,
                                             const QString &input,
                                             QWidget *parent)
    : ToolDialog(operationTitle(kind), parent)
{
    setRequestBase({input});
    m_request.operation.kind = kind;
    m_request.operation.options = std::monostate{};
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(tr("The source file is never modified. The result is "
                               "written to a new file in the folder below."),
                            this);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto *form = new QFormLayout;
    createOutputRow(form, tr("Output folder"));
    layout->addLayout(form);
    addStandardButtons(this, layout, tr("Run"));
    resize(540, 200);
}

}  // namespace df
