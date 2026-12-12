#include "ui/AnnotationDialog.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include "core/Settings.h"
#include "processing/HelperRuntime.h"
#include "processing/JobManager.h"
#include "processing/Operation.h"

namespace df {

AnnotationDialog::AnnotationDialog(JobManager *jobs, const QString &source,
                                   int pageCount, int currentPage,
                                   const QString &outputDir, QWidget *parent)
    : QDialog(parent),
      m_jobs(jobs),
      m_source(source),
      m_outputDir(outputDir),
      m_pageCount(std::max(1, pageCount))
{
    setWindowTitle(tr("Add PDF annotation"));
    resize(560, 560);
    buildUi();
    m_page->setRange(1, m_pageCount);
    m_page->setValue(std::clamp(currentPage + 1, 1, m_pageCount));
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
                QMessageBox::warning(this, tr("Annotation failed"), info.message);
            }
        });
    }
}

void AnnotationDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    m_type = new QComboBox(this);
    m_type->setObjectName(QStringLiteral("AnnotationType"));
    m_type->addItem(tr("Square"), QStringLiteral("square"));
    m_type->addItem(tr("Text note"), QStringLiteral("text"));
    m_type->addItem(tr("Highlight"), QStringLiteral("highlight"));
    m_type->addItem(tr("Underline"), QStringLiteral("underline"));
    m_type->addItem(tr("Line"), QStringLiteral("line"));
    m_page = new QSpinBox(this);
    m_page->setObjectName(QStringLiteral("AnnotationPage"));
    m_x = new QDoubleSpinBox(this);
    m_x->setObjectName(QStringLiteral("AnnotationX"));
    m_x->setRange(-10000, 10000);
    m_x->setValue(100);
    m_x->setSuffix(tr(" pt"));
    m_y = new QDoubleSpinBox(this);
    m_y->setObjectName(QStringLiteral("AnnotationY"));
    m_y->setRange(-10000, 10000);
    m_y->setValue(100);
    m_y->setSuffix(tr(" pt"));
    m_width = new QDoubleSpinBox(this);
    m_width->setObjectName(QStringLiteral("AnnotationWidth"));
    m_width->setRange(5, 10000);
    m_width->setValue(220);
    m_width->setSuffix(tr(" pt"));
    m_height = new QDoubleSpinBox(this);
    m_height->setObjectName(QStringLiteral("AnnotationHeight"));
    m_height->setRange(5, 10000);
    m_height->setValue(80);
    m_height->setSuffix(tr(" pt"));
    form->addRow(tr("Type"), m_type);
    form->addRow(tr("Page"), m_page);
    form->addRow(tr("X"), m_x);
    form->addRow(tr("Y"), m_y);
    form->addRow(tr("Width"), m_width);
    form->addRow(tr("Height"), m_height);
    layout->addLayout(form);

    m_contents = new QPlainTextEdit(this);
    m_contents->setObjectName(QStringLiteral("AnnotationContents"));
    m_contents->setPlaceholderText(tr("Comment or highlighted text"));
    m_contents->setMaximumHeight(110);
    layout->addWidget(new QLabel(tr("Contents"), this));
    layout->addWidget(m_contents);

    auto *appearance = new QHBoxLayout;
    m_color = new QPushButton(this);
    m_color->setFixedSize(40, 22);
    m_color->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; border: 1px solid #888; border-radius: 4px; }")
                               .arg(m_colorValue.name()));
    m_opacity = new QSlider(Qt::Horizontal, this);
    m_opacity->setRange(10, 100);
    m_opacity->setValue(50);
    m_opacityValue = new QLabel(QStringLiteral("50%"), this);
    appearance->addWidget(new QLabel(tr("Color"), this));
    appearance->addWidget(m_color);
    appearance->addSpacing(10);
    appearance->addWidget(new QLabel(tr("Opacity"), this));
    appearance->addWidget(m_opacity, 1);
    appearance->addWidget(m_opacityValue);
    layout->addLayout(appearance);

    auto *hint = new QLabel(
        tr("Annotations are added to the PDF without flattening or removing "
           "existing annotations and form fields."),
        this);
    hint->setWordWrap(true);
    hint->setProperty("role", "muted");
    layout->addWidget(hint);

    auto *buttons = new QDialogButtonBox(this);
    auto *add = buttons->addButton(tr("Add annotation…"),
                                   QDialogButtonBox::AcceptRole);
    add->setProperty("accent", true);
    buttons->addButton(QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(add, &QPushButton::clicked, this, &AnnotationDialog::submit);
    connect(m_color, &QPushButton::clicked, this, &AnnotationDialog::chooseColor);
    connect(m_opacity, &QSlider::valueChanged, this, [this](int value) {
        m_opacityValue->setText(QStringLiteral("%1%").arg(value));
    });
    layout->addWidget(buttons);
}

void AnnotationDialog::chooseColor()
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

QJsonObject AnnotationDialog::buildPlan() const
{
    QJsonObject spec;
    spec.insert(QStringLiteral("page"), m_page->value() - 1);
    spec.insert(QStringLiteral("type"), m_type->currentData().toString());
    spec.insert(QStringLiteral("rect"),
                QJsonArray{m_x->value(), m_y->value(), m_width->value(),
                           m_height->value()});
    spec.insert(QStringLiteral("contents"), m_contents->toPlainText());
    spec.insert(QStringLiteral("color"), m_colorValue.name());
    spec.insert(QStringLiteral("opacity"), m_opacity->value() / 100.0);
    if (m_type->currentData().toString() == QLatin1String("line")) {
        spec.insert(QStringLiteral("points"),
                    QJsonArray{QJsonArray{m_x->value(), m_y->value()},
                               QJsonArray{m_x->value() + m_width->value(),
                                          m_y->value() + m_height->value()}});
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("source"), m_source);
    plan.insert(QStringLiteral("adds"), QJsonArray{spec});
    return plan;
}

void AnnotationDialog::submit()
{
    if (!m_jobs)
        return;
    const QFileInfo sourceInfo(m_source);
    const QString suggested = QDir(m_outputDir).filePath(
        sourceInfo.completeBaseName() + QStringLiteral("-annotated.pdf"));
    const QString target = QFileDialog::getSaveFileName(
        this, tr("Save annotated PDF"), suggested, tr("PDF documents (*.pdf)"));
    if (target.isEmpty())
        return;
    QString error;
    if (submitTo(target, &error) == 0)
        QMessageBox::warning(this, tr("Annotation failed"), error);
}

quint64 AnnotationDialog::submitTo(const QString &target, QString *error)
{
    if (!m_jobs) {
        if (error)
            *error = tr("The job manager is unavailable.");
        return 0;
    }
    if (!HelperRuntime::instance().available()) {
        if (error)
            *error = tr("Create the project virtual environment with pikepdf and "
                        "reportlab to add native annotations.");
        return 0;
    }
    if (target.isEmpty() || QFileInfo::exists(target)) {
        if (error)
            *error = target.isEmpty()
                         ? tr("Choose an output file.")
                         : tr("DocForge does not overwrite documents. Choose a new name.");
        return 0;
    }
    const QFileInfo info(target);
    Operation operation;
    operation.kind = OperationKind::Annotate;
    HelperPlanOptions options;
    options.planJson = QString::fromUtf8(
        QJsonDocument(buildPlan()).toJson(QJsonDocument::Compact));
    options.outputName = info.fileName();
    operation.options = options;
    const quint64 id = m_jobs->submit(operation, {m_source}, info.absolutePath(),
                                      info.completeBaseName());
    if (id == 0 && error)
        *error = tr("Wait for the current jobs to finish.");
    if (id == 0)
        return 0;
    m_job = id;
    return id;
}

}  // namespace df
