#include "ui/AnnotationManagerDialog.h"

#include <QApplication>
#include <QColorDialog>
#include <QDir>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QTableWidget>
#include <QVBoxLayout>

#include "editor/AnnotationService.h"
#include "processing/HelperRuntime.h"
#include "processing/JobManager.h"
#include "processing/Operation.h"

namespace df {

AnnotationManagerDialog::AnnotationManagerDialog(JobManager *jobs,
                                                 const QString &source,
                                                 int pageCount,
                                                 const QString &outputDir,
                                                 QWidget *parent)
    : QDialog(parent),
      m_jobs(jobs),
      m_source(source),
      m_outputDir(outputDir),
      m_pageCount(std::max(1, pageCount))
{
    setWindowTitle(tr("Existing annotations"));
    resize(760, 620);
    buildUi();
    QString error;
    if (!loadAnnotations(&error))
        m_summary->setText(error);
    if (m_jobs) {
        connect(m_jobs, &JobManager::jobFinished, this, [this](quint64 id) {
            if (id != m_job)
                return;
            m_job = 0;
            const JobInfo info = m_jobs->job(id);
            if (info.state == JobState::Succeeded && !info.outputs.isEmpty()) {
                emit openOutputRequested(info.outputs.front());
                accept();
            } else if (info.state == JobState::Failed) {
                QMessageBox::warning(this, tr("Annotation edit failed"), info.message);
            }
        });
    }
}

void AnnotationManagerDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    m_summary = new QLabel(tr("Loading annotations…"), this);
    m_summary->setObjectName(QStringLiteral("AnnotationManagerSummary"));
    m_summary->setProperty("role", "muted");
    layout->addWidget(m_summary);

    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("AnnotationTable"));
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({tr("Type"), tr("Contents"), tr("Page")});
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    layout->addWidget(m_table, 1);

    auto *details = new QFormLayout;
    m_subtype = new QLabel(this);
    m_reason = new QLabel(this);
    m_reason->setObjectName(QStringLiteral("AnnotationManagerReason"));
    m_reason->setWordWrap(true);
    m_reason->setStyleSheet(QStringLiteral("color: #b06000;"));
    m_x = new QDoubleSpinBox(this);
    m_x->setObjectName(QStringLiteral("AnnotationManagerX"));
    m_x->setRange(-10000, 10000);
    m_y = new QDoubleSpinBox(this);
    m_y->setObjectName(QStringLiteral("AnnotationManagerY"));
    m_y->setRange(-10000, 10000);
    m_width = new QDoubleSpinBox(this);
    m_width->setObjectName(QStringLiteral("AnnotationManagerWidth"));
    m_width->setRange(1, 10000);
    m_height = new QDoubleSpinBox(this);
    m_height->setObjectName(QStringLiteral("AnnotationManagerHeight"));
    m_height->setRange(1, 10000);
    m_contents = new QPlainTextEdit(this);
    m_contents->setObjectName(QStringLiteral("AnnotationManagerContents"));
    m_contents->setMaximumHeight(80);
    m_color = new QPushButton(this);
    m_color->setObjectName(QStringLiteral("AnnotationManagerColor"));
    m_color->setFixedSize(40, 22);
    m_opacity = new QSlider(Qt::Horizontal, this);
    m_opacity->setObjectName(QStringLiteral("AnnotationManagerOpacity"));
    m_opacity->setRange(5, 100);
    m_opacityValue = new QLabel(QStringLiteral("100%"), this);
    m_borderWidth = new QDoubleSpinBox(this);
    m_borderWidth->setObjectName(QStringLiteral("AnnotationManagerBorder"));
    m_borderWidth->setRange(0, 20);
    m_borderWidth->setSuffix(tr(" pt"));
    auto *geometry = new QHBoxLayout;
    geometry->addWidget(new QLabel(tr("X"), this));
    geometry->addWidget(m_x);
    geometry->addWidget(new QLabel(tr("Y"), this));
    geometry->addWidget(m_y);
    geometry->addWidget(new QLabel(tr("W"), this));
    geometry->addWidget(m_width);
    geometry->addWidget(new QLabel(tr("H"), this));
    geometry->addWidget(m_height);
    details->addRow(tr("Type"), m_subtype);
    details->addRow(tr("Position"), geometry);
    details->addRow(tr("Contents"), m_contents);
    auto *appearance = new QHBoxLayout;
    appearance->addWidget(new QLabel(tr("Color"), this));
    appearance->addWidget(m_color);
    appearance->addSpacing(8);
    appearance->addWidget(new QLabel(tr("Opacity"), this));
    appearance->addWidget(m_opacity, 1);
    appearance->addWidget(m_opacityValue);
    appearance->addSpacing(8);
    appearance->addWidget(new QLabel(tr("Border"), this));
    appearance->addWidget(m_borderWidth);
    details->addRow(tr("Appearance"), appearance);
    details->addRow(QString(), m_reason);
    layout->addLayout(details);

    auto *buttons = new QHBoxLayout;
    m_apply = new QPushButton(tr("Apply changes…"), this);
    m_apply->setObjectName(QStringLiteral("AnnotationManagerApply"));
    m_apply->setProperty("accent", true);
    m_delete = new QPushButton(tr("Delete…"), this);
    m_delete->setObjectName(QStringLiteral("AnnotationManagerDelete"));
    auto *close = new QPushButton(tr("Close"), this);
    buttons->addWidget(m_apply);
    buttons->addWidget(m_delete);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);

    connect(m_table, &QTableWidget::itemSelectionChanged, this,
            &AnnotationManagerDialog::updateFields);
    connect(m_color, &QPushButton::clicked, this,
            &AnnotationManagerDialog::chooseColor);
    connect(m_opacity, &QSlider::valueChanged, this, [this](int value) {
        m_opacityValue->setText(QStringLiteral("%1%").arg(value));
    });
    connect(m_apply, &QPushButton::clicked, this,
            [this] { submitCurrent(false); });
    connect(m_delete, &QPushButton::clicked, this,
            [this] { submitCurrent(true); });
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    m_color->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; border: 1px solid #888; border-radius: 4px; }")
                               .arg(m_colorValue.name()));
}

bool AnnotationManagerDialog::loadAnnotations(QString *error)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = AnnotationService::listAnnotations(m_source, &m_annotations,
                                                       error);
    QApplication::restoreOverrideCursor();
    fillTable();
    return ok;
}

void AnnotationManagerDialog::fillTable()
{
    m_table->setRowCount(m_annotations.size());
    int editable = 0;
    for (int row = 0; row < m_annotations.size(); ++row) {
        const AnnotationInfo &info = m_annotations.at(row);
        if (info.editable)
            ++editable;
        m_table->setItem(row, 0, new QTableWidgetItem(info.subtype));
        m_table->setItem(row, 1, new QTableWidgetItem(info.contents));
        auto *page = new QTableWidgetItem(QString::number(info.page + 1));
        page->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_table->setItem(row, 2, page);
        if (!info.editable)
            for (int column = 0; column < 3; ++column)
                m_table->item(row, column)->setForeground(QColor(150, 150, 150));
    }
    m_summary->setText(tr("%1 annotation(s); %2 editable")
                           .arg(m_annotations.size())
                           .arg(editable));
    if (m_table->rowCount() > 0)
        m_table->selectRow(0);
    else
        updateFields();
}

int AnnotationManagerDialog::annotationCount() const
{
    return m_table ? m_table->rowCount() : 0;
}

int AnnotationManagerDialog::currentRow() const
{
    return m_table ? m_table->currentRow() : -1;
}

void AnnotationManagerDialog::updateFields()
{
    const int row = currentRow();
    const bool valid = row >= 0 && row < m_annotations.size();
    const AnnotationInfo info = valid ? m_annotations.at(row) : AnnotationInfo();
    m_subtype->setText(valid ? info.subtype : tr("No annotation selected"));
    m_reason->setText(valid && !info.editable ? info.reason : QString());
    m_reason->setVisible(valid && !info.editable && !info.reason.isEmpty());
    m_x->setValue(info.rect.x());
    m_y->setValue(info.rect.y());
    m_width->setValue(info.rect.width());
    m_height->setValue(info.rect.height());
    m_contents->setPlainText(info.contents);
    m_colorValue = QColor(info.color);
    if (!m_colorValue.isValid())
        m_colorValue = QColor(0x2f, 0x6b, 0xd8);
    m_color->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; border: 1px solid #888; border-radius: 4px; }")
                               .arg(m_colorValue.name()));
    m_opacity->setValue(qRound(std::clamp<qreal>(info.opacity, 0.05, 1.0) * 100));
    m_borderWidth->setValue(1);
    const bool editable = valid && info.editable;
    for (QWidget *widget :
         {static_cast<QWidget *>(m_x), static_cast<QWidget *>(m_y),
          static_cast<QWidget *>(m_width), static_cast<QWidget *>(m_height),
          static_cast<QWidget *>(m_contents), static_cast<QWidget *>(m_color),
          static_cast<QWidget *>(m_opacity), static_cast<QWidget *>(m_borderWidth),
          static_cast<QWidget *>(m_apply), static_cast<QWidget *>(m_delete)})
        widget->setEnabled(editable);
    if (editable) {
        const QString subtype = info.subtype;
        if (subtype == QLatin1String("/Highlight") ||
            subtype == QLatin1String("/Underline"))
            m_contents->setEnabled(false);
    }
}

void AnnotationManagerDialog::chooseColor()
{
    const QColor color =
        QColorDialog::getColor(m_colorValue, this, tr("Annotation color"));
    if (!color.isValid())
        return;
    m_colorValue = color;
    m_color->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; border: 1px solid #888; border-radius: 4px; }")
                               .arg(color.name()));
}

QJsonObject AnnotationManagerDialog::planForCurrent(bool deleteAnnotation) const
{
    const int row = currentRow();
    QJsonObject plan;
    if (row < 0 || row >= m_annotations.size())
        return plan;
    const AnnotationInfo &info = m_annotations.at(row);
    QJsonObject edit;
    edit.insert(QStringLiteral("page"), info.page);
    edit.insert(QStringLiteral("index"), info.index);
    if (deleteAnnotation) {
        edit.insert(QStringLiteral("delete"), true);
    } else {
        edit.insert(QStringLiteral("rect"),
                    QJsonArray{m_x->value(), m_y->value(), m_width->value(),
                               m_height->value()});
        edit.insert(QStringLiteral("contents"), m_contents->toPlainText());
        edit.insert(QStringLiteral("color"), m_colorValue.name());
        edit.insert(QStringLiteral("opacity"), m_opacity->value() / 100.0);
        edit.insert(QStringLiteral("borderWidth"), m_borderWidth->value());
    }
    plan.insert(QStringLiteral("source"), m_source);
    plan.insert(QStringLiteral("edits"), QJsonArray{edit});
    return plan;
}

quint64 AnnotationManagerDialog::submitTo(const QString &target,
                                          bool deleteAnnotation,
                                          QString *error)
{
    if (!m_jobs) {
        if (error)
            *error = tr("The job manager is unavailable.");
        return 0;
    }
    if (!HelperRuntime::instance().available()) {
        if (error)
            *error = tr("The document helper runtime is not available.");
        return 0;
    }
    if (target.isEmpty() || QFileInfo::exists(target)) {
        if (error)
            *error = target.isEmpty()
                         ? tr("Choose an output file.")
                         : tr("DocForge does not overwrite documents. Choose a new name.");
        return 0;
    }
    const QJsonObject plan = planForCurrent(deleteAnnotation);
    if (plan.isEmpty()) {
        if (error)
            *error = tr("Select an editable annotation.");
        return 0;
    }
    const QFileInfo info(target);
    Operation operation;
    operation.kind = OperationKind::Annotate;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = info.fileName();
    operation.options = options;
    const quint64 id = m_jobs->submit(operation, {m_source}, info.absolutePath(),
                                      info.completeBaseName());
    if (id == 0 && error)
        *error = tr("Wait for the current jobs to finish.");
    m_job = id;
    return id;
}

void AnnotationManagerDialog::submitCurrent(bool deleteAnnotation)
{
    if (!m_jobs)
        return;
    const QFileInfo sourceInfo(m_source);
    const QString suggested = QDir(m_outputDir).filePath(
        sourceInfo.completeBaseName() +
        (deleteAnnotation ? QStringLiteral("-annotation-removed.pdf")
                          : QStringLiteral("-annotation-edited.pdf")));
    const QString target = QFileDialog::getSaveFileName(
        this, tr("Save edited annotations"), suggested,
        tr("PDF documents (*.pdf)"));
    if (target.isEmpty())
        return;
    QString error;
    if (submitTo(target, deleteAnnotation, &error) == 0)
        QMessageBox::warning(this, tr("Annotation edit failed"), error);
}

}  // namespace df
