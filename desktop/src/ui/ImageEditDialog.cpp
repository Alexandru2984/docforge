#include "ui/ImageEditDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "core/Settings.h"
#include "processing/ImageService.h"
#include "processing/JobManager.h"
#include "processing/Operation.h"

namespace df {
namespace {

class TransformDialog : public QDialog
{
public:
    explicit TransformDialog(const QJsonArray &rect, QWidget *parent = nullptr)
        : QDialog(parent)
    {
        setWindowTitle(tr("Transform existing image"));
        auto *layout = new QVBoxLayout(this);
        auto *hint = new QLabel(
            tr("Only direct image placements using the simple q/cm/Do pattern "
               "on unrotated pages without CropBox offsets can be transformed. "
               "Other placements remain read-only."), this);
        hint->setWordWrap(true);
        layout->addWidget(hint);
        auto *form = new QFormLayout;
        x = new QDoubleSpinBox(this);
        y = new QDoubleSpinBox(this);
        width = new QDoubleSpinBox(this);
        height = new QDoubleSpinBox(this);
        rotation = new QDoubleSpinBox(this);
        rotation->setRange(-360, 360);
        for (QDoubleSpinBox *box : {x, y, width, height})
            box->setRange(-10000, 10000);
        if (rect.size() == 4) {
            x->setValue(rect.at(0).toDouble());
            y->setValue(rect.at(1).toDouble());
            width->setValue(rect.at(2).toDouble());
            height->setValue(rect.at(3).toDouble());
        }
        form->addRow(tr("X"), x);
        form->addRow(tr("Y"), y);
        form->addRow(tr("Width"), width);
        form->addRow(tr("Height"), height);
        form->addRow(tr("Rotation"), rotation);
        layout->addLayout(form);
        auto *buttons = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);
        resize(420, 260);
    }
    QDoubleSpinBox *x{nullptr};
    QDoubleSpinBox *y{nullptr};
    QDoubleSpinBox *width{nullptr};
    QDoubleSpinBox *height{nullptr};
    QDoubleSpinBox *rotation{nullptr};
};

}  // namespace

ImageEditDialog::ImageEditDialog(JobManager *jobs, const QString &source,
                                 const QString &outputDir, QWidget *parent)
    : QDialog(parent), m_jobs(jobs), m_source(source), m_outputDir(outputDir)
{
    setWindowTitle(tr("Existing PDF images"));
    resize(900, 580);
    buildUi();
    auto *watcher = new QFutureWatcher<ImageListResult>(this);
    connect(watcher, &QFutureWatcher<ImageListResult>::finished, this,
            [this, watcher] {
                const ImageListResult result = watcher->result();
                watcher->deleteLater();
                if (!result.ok) {
                    m_summary->setText(result.error);
                    return;
                }
                m_images = result.images;
                m_loaded = true;
                fillTable();
            });
    watcher->setFuture(ImageService::listAsync(m_source));
    if (m_jobs) {
        connect(m_jobs, &JobManager::jobFinished, this, [this](quint64 id) {
            if (id != m_pendingJob)
                return;
            m_pendingJob = 0;
            const JobInfo info = m_jobs->job(id);
            if (info.state == JobState::Succeeded ||
                info.state == JobState::PartiallySucceeded) {
                if (m_action == QLatin1String("extract")) {
                    m_status->setText(tr("Extracted %1 image(s).")
                                          .arg(info.outputs.size()));
                } else {
                    if (!info.outputs.isEmpty())
                        emit openOutputRequested(info.outputs.front());
                    accept();
                }
            } else {
                m_status->setText(info.message);
            }
        });
    }
}

void ImageEditDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Image resources may be shared by several placements. Replacement "
           "redirects only the selected occurrence to a new image resource; "
           "unaffected page content and other occurrences are preserved."), this);
    hint->setWordWrap(true);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);
    m_summary = new QLabel(tr("Inspecting images…"), this);
    m_summary->setObjectName(QStringLiteral("ImageSummary"));
    layout->addWidget(m_summary);
    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("ImageTable"));
    m_table->setColumnCount(6);
    m_table->setHorizontalHeaderLabels(
        {tr("Page"), tr("Name"), tr("Pixels"), tr("Placement"), tr("Shared"),
         tr("Editable")});
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    layout->addWidget(m_table, 1);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("ImageStatus"));
    m_status->setWordWrap(true);
    m_status->setProperty("role", "muted");
    layout->addWidget(m_status);
    auto *buttons = new QHBoxLayout;
    auto *extract = new QPushButton(tr("Extract selected…"), this);
    auto *replace = new QPushButton(tr("Replace selected…"), this);
    auto *transform = new QPushButton(tr("Move / resize / rotate…"), this);
    auto *close = new QPushButton(tr("Close"), this);
    buttons->addWidget(extract);
    buttons->addWidget(replace);
    buttons->addWidget(transform);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(extract, &QPushButton::clicked, this, &ImageEditDialog::chooseExtract);
    connect(replace, &QPushButton::clicked, this, &ImageEditDialog::chooseReplace);
    connect(transform, &QPushButton::clicked, this,
            &ImageEditDialog::chooseTransform);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this] {
        const int row = selectedRow();
        const bool transformable = row >= 0 &&
            m_images.at(row).toObject().value(QStringLiteral("editable_transform")).toBool();
        m_status->setText(
            row < 0 ? QString()
                    : transformable
                          ? tr("This occurrence can be replaced or transformed.")
                          : tr("This occurrence can be replaced; its placement is read-only."));
    });
}

void ImageEditDialog::fillTable()
{
    m_table->setRowCount(m_images.size());
    int editable = 0;
    for (int row = 0; row < m_images.size(); ++row) {
        const QJsonObject item = m_images.at(row).toObject();
        m_table->setItem(row, 0, new QTableWidgetItem(
                                     QString::number(item.value(QStringLiteral("page")).toInt() + 1)));
        m_table->setItem(row, 1, new QTableWidgetItem(
                                     item.value(QStringLiteral("name")).toString()));
        m_table->setItem(row, 2, new QTableWidgetItem(
                                     tr("%1 × %2")
                                         .arg(item.value(QStringLiteral("width")).toInt())
                                         .arg(item.value(QStringLiteral("height")).toInt())));
        const QJsonArray rect = item.value(QStringLiteral("rect")).toArray();
        const QString placement =
            rect.size() == 4
                ? tr("%1, %2 · %3 × %4")
                      .arg(rect.at(0).toDouble(), 0, 'f', 1)
                      .arg(rect.at(1).toDouble(), 0, 'f', 1)
                      .arg(rect.at(2).toDouble(), 0, 'f', 1)
                      .arg(rect.at(3).toDouble(), 0, 'f', 1)
                : QString();
        m_table->setItem(row, 3, new QTableWidgetItem(placement));
        m_table->setItem(row, 4, new QTableWidgetItem(
                                     item.value(QStringLiteral("shared")).toBool()
                                         ? tr("yes")
                                         : tr("no")));
        const bool transformable =
            item.value(QStringLiteral("editable_transform")).toBool();
        m_table->setItem(row, 5, new QTableWidgetItem(transformable ? tr("yes")
                                                                     : tr("read-only")));
        if (transformable)
            ++editable;
    }
    m_summary->setText(
        tr("%1 image occurrence(s); %2 placement(s) editable.")
            .arg(m_images.size())
            .arg(editable));
    if (!m_images.isEmpty() && m_table->currentRow() < 0)
        m_table->selectRow(0);
}

int ImageEditDialog::imageCount() const
{
    return m_table ? m_table->rowCount() : 0;
}

int ImageEditDialog::selectedRow() const
{
    return m_table ? m_table->currentRow() : -1;
}

QJsonObject ImageEditDialog::favouriteSelected() const
{
    const int row = selectedRow();
    return row >= 0 && row < m_images.size() ? m_images.at(row).toObject()
                                             : QJsonObject();
}

quint64 ImageEditDialog::replaceSelected(const QString &imagePath, QString *error)
{
    const QJsonObject image = favouriteSelected();
    if (!m_jobs || image.isEmpty()) {
        if (error)
            *error = tr("Select an image occurrence first.");
        return 0;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), m_source);
    plan.insert(QStringLiteral("action"), QStringLiteral("replace"));
    plan.insert(QStringLiteral("page"), image.value(QStringLiteral("page")).toInt());
    plan.insert(QStringLiteral("occurrence"),
                image.value(QStringLiteral("occurrence")).toInt());
    plan.insert(QStringLiteral("image"), imagePath);
    const QString outputName = QFileInfo(m_source).completeBaseName() +
                               QStringLiteral("-image-replaced.pdf");
    Operation operation;
    operation.kind = OperationKind::DocumentTool;
    operation.title = tr("Replace existing PDF image");
    DocumentToolOptions options;
    options.helper = QStringLiteral("images.py");
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = outputName;
    operation.options = options;
    m_action = QStringLiteral("replace");
    m_pendingJob = m_jobs->submit(operation, {m_source}, m_outputDir,
                                  QFileInfo(outputName).completeBaseName());
    if (m_pendingJob == 0 && error)
        *error = tr("Wait for the current jobs to finish.");
    return m_pendingJob;
}

quint64 ImageEditDialog::transformSelected(qreal x, qreal y, qreal width,
                                           qreal height, qreal rotation,
                                           QString *error)
{
    const QJsonObject image = favouriteSelected();
    if (!m_jobs || image.isEmpty()) {
        if (error)
            *error = tr("Select an image occurrence first.");
        return 0;
    }
    if (!image.value(QStringLiteral("editable_transform")).toBool()) {
        if (error)
            *error = tr("This image placement is read-only.");
        return 0;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), m_source);
    plan.insert(QStringLiteral("action"), QStringLiteral("transform"));
    plan.insert(QStringLiteral("page"), image.value(QStringLiteral("page")).toInt());
    plan.insert(QStringLiteral("occurrence"),
                image.value(QStringLiteral("occurrence")).toInt());
    plan.insert(QStringLiteral("x"), x);
    plan.insert(QStringLiteral("y"), y);
    plan.insert(QStringLiteral("w"), width);
    plan.insert(QStringLiteral("h"), height);
    plan.insert(QStringLiteral("rotation"), rotation);
    const QString outputName = QFileInfo(m_source).completeBaseName() +
                               QStringLiteral("-image-transformed.pdf");
    Operation operation;
    operation.kind = OperationKind::DocumentTool;
    operation.title = tr("Transform existing PDF image");
    DocumentToolOptions options;
    options.helper = QStringLiteral("images.py");
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = outputName;
    operation.options = options;
    m_action = QStringLiteral("transform");
    m_pendingJob = m_jobs->submit(operation, {m_source}, m_outputDir,
                                  QFileInfo(outputName).completeBaseName());
    if (m_pendingJob == 0 && error)
        *error = tr("Wait for the current jobs to finish.");
    return m_pendingJob;
}

quint64 ImageEditDialog::extractSelected(const QString &directory, QString *error)
{
    const QJsonObject image = favouriteSelected();
    if (!m_jobs || image.isEmpty()) {
        if (error)
            *error = tr("Select an image occurrence first.");
        return 0;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("input"), m_source);
    plan.insert(QStringLiteral("action"), QStringLiteral("extract"));
    plan.insert(QStringLiteral("output_dir"), directory);
    plan.insert(QStringLiteral("items"), QJsonArray{image});
    Operation operation;
    operation.kind = OperationKind::DocumentTool;
    operation.title = tr("Extract existing PDF image");
    DocumentToolOptions options;
    options.helper = QStringLiteral("images.py");
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = QStringLiteral("image.png");
    operation.options = options;
    m_action = QStringLiteral("extract");
    m_pendingJob = m_jobs->submit(operation, {m_source}, directory,
                                  QStringLiteral("extracted-image"));
    if (m_pendingJob == 0 && error)
        *error = tr("Wait for the current jobs to finish.");
    return m_pendingJob;
}

void ImageEditDialog::chooseReplace()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Replace image with"), Settings::lastDirectory(),
        tr("Images (*.png *.jpg *.jpeg *.tif *.tiff *.bmp *.webp)"));
    if (path.isEmpty())
        return;
    Settings::setLastDirectory(QFileInfo(path).absolutePath());
    QString error;
    if (replaceSelected(path, &error) == 0)
        QMessageBox::warning(this, tr("Cannot replace image"), error);
}

void ImageEditDialog::chooseTransform()
{
    const QJsonObject image = favouriteSelected();
    if (image.isEmpty() || !image.value(QStringLiteral("editable_transform")).toBool()) {
        QMessageBox::information(this, tr("Transform image"),
                                 tr("Select an editable image placement first."));
        return;
    }
    TransformDialog dialog(image.value(QStringLiteral("rect")).toArray(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QString error;
    if (transformSelected(dialog.x->value(), dialog.y->value(),
                          dialog.width->value(), dialog.height->value(),
                          dialog.rotation->value(), &error) == 0)
        QMessageBox::warning(this, tr("Cannot transform image"), error);
}

void ImageEditDialog::chooseExtract()
{
    const QString directory = QFileDialog::getExistingDirectory(
        this, tr("Extract image"), m_outputDir);
    if (directory.isEmpty())
        return;
    QString error;
    if (extractSelected(directory, &error) == 0)
        QMessageBox::warning(this, tr("Cannot extract image"), error);
}

}  // namespace df
