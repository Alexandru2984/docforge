#include "ui/WorkflowParamEditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QVBoxLayout>

namespace df {

WorkflowParamEditor::WorkflowParamEditor(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_form = new QFormLayout;
    layout->addLayout(m_form);
    layout->addStretch();
}

void WorkflowParamEditor::clearForm()
{
    while (m_form->rowCount() > 0)
        m_form->removeRow(0);
    m_text = nullptr;
    m_pages = nullptr;
    m_languages = nullptr;
    m_format = nullptr;
    m_password = nullptr;
    m_mode = nullptr;
    m_preset = nullptr;
    m_profile = nullptr;
    m_tableFormat = nullptr;
    m_position = nullptr;
    m_pageSize = nullptr;
    m_angle = nullptr;
    m_dpi = nullptr;
    m_quality = nullptr;
    m_minRows = nullptr;
    m_minColumns = nullptr;
    m_fontSize = nullptr;
    m_rotation = nullptr;
    m_start = nullptr;
    m_margin = nullptr;
    m_columns = nullptr;
    m_rows = nullptr;
    m_marginMm = nullptr;
    m_gapMm = nullptr;
    m_opacity = nullptr;
    m_deskew = nullptr;
    m_rotate = nullptr;
    m_landscape = nullptr;
}

void WorkflowParamEditor::setStep(const WorkflowStep &step)
{
    m_step = step;
    buildForm(step);
}

void WorkflowParamEditor::buildForm(const WorkflowStep &step)
{
    clearForm();
    const QJsonObject &params = step.params;
    auto line = [this](const QString &label, const QString &value) {
        auto *edit = new QLineEdit(value, this);
        m_form->addRow(label, edit);
        connect(edit, &QLineEdit::textChanged, this,
                [this] { notifyChanged(); });
        return edit;
    };

    if (step.kind == QLatin1String("ocr")) {
        m_languages = line(tr("Languages"), params.value(QStringLiteral("languages"))
                                               .toString(QStringLiteral("eng+ron")));
        m_mode = new QComboBox(this);
        m_mode->addItem(tr("Skip pages with text"), QStringLiteral("skip"));
        m_mode->addItem(tr("Redo existing OCR"), QStringLiteral("redo"));
        m_mode->addItem(tr("Force OCR"), QStringLiteral("force"));
        const QString mode = params.value(QStringLiteral("mode")).toString(QStringLiteral("skip"));
        const int index = m_mode->findData(mode);
        m_mode->setCurrentIndex(index >= 0 ? index : 0);
        m_form->addRow(tr("Mode"), m_mode);
        connect(m_mode, &QComboBox::currentIndexChanged, this,
                [this] { notifyChanged(); });
        m_deskew = new QCheckBox(tr("Deskew pages"), this);
        m_deskew->setChecked(params.value(QStringLiteral("deskew")).toBool(true));
        m_rotate = new QCheckBox(tr("Correct page rotation"), this);
        m_rotate->setChecked(params.value(QStringLiteral("rotate")).toBool(true));
        m_form->addRow(m_deskew);
        m_form->addRow(m_rotate);
        connect(m_deskew, &QCheckBox::toggled, this, [this] { notifyChanged(); });
        connect(m_rotate, &QCheckBox::toggled, this, [this] { notifyChanged(); });
    } else if (step.kind == QLatin1String("compress")) {
        m_preset = new QComboBox(this);
        m_preset->addItem(tr("Lossless"), QStringLiteral("lossless"));
        m_preset->addItem(tr("Balanced"), QStringLiteral("balanced"));
        m_preset->addItem(tr("High compression"), QStringLiteral("high"));
        const QString preset = params.value(QStringLiteral("preset")).toString(QStringLiteral("balanced"));
        const int index = m_preset->findData(preset);
        m_preset->setCurrentIndex(index >= 0 ? index : 1);
        m_form->addRow(tr("Preset"), m_preset);
        connect(m_preset, &QComboBox::currentIndexChanged, this,
                [this] { notifyChanged(); });
        m_dpi = new QSpinBox(this);
        m_dpi->setRange(72, 600);
        m_dpi->setValue(params.value(QStringLiteral("dpi")).toInt(150));
        m_dpi->setSuffix(tr(" DPI"));
        m_form->addRow(tr("Image resolution"), m_dpi);
        m_quality = new QSpinBox(this);
        m_quality->setRange(30, 100);
        m_quality->setValue(params.value(QStringLiteral("quality")).toInt(80));
        m_quality->setSuffix(tr("%"));
        m_form->addRow(tr("JPEG quality"), m_quality);
        connect(m_dpi, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
        connect(m_quality, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
    } else if (step.kind == QLatin1String("pdf_to_docx")) {
        m_mode = new QComboBox(this);
        m_mode->addItem(tr("Text-first"), QStringLiteral("text"));
        m_mode->addItem(tr("Best-effort layout"), QStringLiteral("layout"));
        m_mode->addItem(tr("OCR-assisted text"), QStringLiteral("ocr"));
        const QString mode = params.value(QStringLiteral("mode")).toString(QStringLiteral("text"));
        const int index = m_mode->findData(mode);
        m_mode->setCurrentIndex(index >= 0 ? index : 0);
        m_form->addRow(tr("Mode"), m_mode);
        m_pages = line(tr("Pages"), params.value(QStringLiteral("pages")).toString());
        m_pages->setPlaceholderText(tr("All pages, or e.g. 1-3,5"));
        connect(m_mode, &QComboBox::currentIndexChanged, this,
                [this] { notifyChanged(); });
    } else if (step.kind == QLatin1String("tables")) {
        m_tableFormat = new QComboBox(this);
        m_tableFormat->addItem(QStringLiteral("CSV"), QStringLiteral("csv"));
        m_tableFormat->addItem(QStringLiteral("XLSX"), QStringLiteral("xlsx"));
        const QString format = params.value(QStringLiteral("format")).toString(QStringLiteral("csv"));
        const int index = m_tableFormat->findData(format);
        m_tableFormat->setCurrentIndex(index >= 0 ? index : 0);
        m_form->addRow(tr("Format"), m_tableFormat);
        m_pages = line(tr("Pages"), params.value(QStringLiteral("pages")).toString(QStringLiteral("1-z")));
        m_minRows = new QSpinBox(this);
        m_minRows->setRange(2, 50);
        m_minRows->setValue(params.value(QStringLiteral("min_rows")).toInt(2));
        m_form->addRow(tr("Minimum rows"), m_minRows);
        m_minColumns = new QSpinBox(this);
        m_minColumns->setRange(2, 30);
        m_minColumns->setValue(params.value(QStringLiteral("min_columns")).toInt(2));
        m_form->addRow(tr("Minimum columns"), m_minColumns);
        connect(m_tableFormat, &QComboBox::currentIndexChanged, this,
                [this] { notifyChanged(); });
        connect(m_minRows, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
        connect(m_minColumns, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
    } else if (step.kind == QLatin1String("pdfa")) {
        m_profile = new QComboBox(this);
        m_profile->addItem(QStringLiteral("PDF/A-1b"), QStringLiteral("1b"));
        m_profile->addItem(QStringLiteral("PDF/A-2b"), QStringLiteral("2b"));
        m_profile->addItem(QStringLiteral("PDF/A-3b"), QStringLiteral("3b"));
        const QString profile = params.value(QStringLiteral("profile")).toString(QStringLiteral("2b"));
        const int index = m_profile->findData(profile);
        m_profile->setCurrentIndex(index >= 0 ? index : 1);
        m_form->addRow(tr("Profile"), m_profile);
        connect(m_profile, &QComboBox::currentIndexChanged, this,
                [this] { notifyChanged(); });
    } else if (step.kind == QLatin1String("watermark")) {
        m_text = line(tr("Text"), params.value(QStringLiteral("text")).toString(QStringLiteral("CONFIDENTIAL")));
        m_fontSize = new QSpinBox(this);
        m_fontSize->setRange(8, 300);
        m_fontSize->setValue(params.value(QStringLiteral("fontSize")).toInt(56));
        m_form->addRow(tr("Font size"), m_fontSize);
        m_rotation = new QSpinBox(this);
        m_rotation->setRange(-180, 180);
        m_rotation->setValue(params.value(QStringLiteral("rotation")).toInt(45));
        m_form->addRow(tr("Rotation"), m_rotation);
        m_opacity = new QDoubleSpinBox(this);
        m_opacity->setRange(0.02, 1.0);
        m_opacity->setSingleStep(0.02);
        m_opacity->setDecimals(2);
        m_opacity->setValue(params.value(QStringLiteral("opacity")).toDouble(0.18));
        m_form->addRow(tr("Opacity"), m_opacity);
        for (QWidget *widget : {static_cast<QWidget *>(m_fontSize),
                                static_cast<QWidget *>(m_rotation)}) {
            Q_UNUSED(widget);
        }
        connect(m_fontSize, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
        connect(m_rotation, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
        connect(m_opacity, &QDoubleSpinBox::valueChanged, this, [this] { notifyChanged(); });
    } else if (step.kind == QLatin1String("page_numbers")) {
        m_position = new QComboBox(this);
        m_position->addItem(tr("Bottom center"), QStringLiteral("bottom-center"));
        m_position->addItem(tr("Bottom left"), QStringLiteral("bottom-left"));
        m_position->addItem(tr("Bottom right"), QStringLiteral("bottom-right"));
        m_position->addItem(tr("Top center"), QStringLiteral("top-center"));
        m_position->addItem(tr("Top left"), QStringLiteral("top-left"));
        m_position->addItem(tr("Top right"), QStringLiteral("top-right"));
        const QString position = params.value(QStringLiteral("position")).toString(QStringLiteral("bottom-center"));
        const int index = m_position->findData(position);
        m_position->setCurrentIndex(index >= 0 ? index : 0);
        m_form->addRow(tr("Position"), m_position);
        m_format = line(tr("Format"), params.value(QStringLiteral("format")).toString(QStringLiteral("{n} / {total}")));
        m_start = new QSpinBox(this);
        m_start->setRange(1, 100000);
        m_start->setValue(params.value(QStringLiteral("start")).toInt(1));
        m_form->addRow(tr("First number"), m_start);
        m_fontSize = new QSpinBox(this);
        m_fontSize->setRange(6, 48);
        m_fontSize->setValue(params.value(QStringLiteral("fontSize")).toInt(10));
        m_form->addRow(tr("Font size"), m_fontSize);
        m_margin = new QSpinBox(this);
        m_margin->setRange(0, 200);
        m_margin->setValue(params.value(QStringLiteral("margin")).toInt(28));
        m_margin->setSuffix(tr(" pt"));
        m_form->addRow(tr("Margin"), m_margin);
        connect(m_position, &QComboBox::currentIndexChanged, this,
                [this] { notifyChanged(); });
        connect(m_start, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
        connect(m_fontSize, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
        connect(m_margin, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
    } else if (step.kind == QLatin1String("rotate_pages")) {
        m_angle = new QComboBox(this);
        m_angle->addItem(QStringLiteral("90°"), 90);
        m_angle->addItem(QStringLiteral("180°"), 180);
        m_angle->addItem(QStringLiteral("270°"), 270);
        const int angle = params.value(QStringLiteral("angle")).toInt(90);
        const int index = m_angle->findData(angle);
        m_angle->setCurrentIndex(index >= 0 ? index : 0);
        m_form->addRow(tr("Angle"), m_angle);
        m_pages = line(tr("Pages"), params.value(QStringLiteral("pages")).toString(QStringLiteral("1-z")));
        connect(m_angle, &QComboBox::currentIndexChanged, this,
                [this] { notifyChanged(); });
    } else if (step.kind == QLatin1String("extract_pages")) {
        m_pages = line(tr("Pages"), params.value(QStringLiteral("pages")).toString(QStringLiteral("1")));
    } else if (step.kind == QLatin1String("nup") ||
               step.kind == QLatin1String("booklet")) {
        m_pageSize = new QComboBox(this);
        m_pageSize->addItem(tr("A4"), QStringLiteral("a4"));
        m_pageSize->addItem(tr("Letter"), QStringLiteral("letter"));
        m_pageSize->addItem(tr("Automatic"), QStringLiteral("auto"));
        const QString pageSize = params.value(QStringLiteral("page_size")).toString(QStringLiteral("a4"));
        const int index = m_pageSize->findData(pageSize);
        m_pageSize->setCurrentIndex(index >= 0 ? index : 0);
        m_form->addRow(tr("Sheet size"), m_pageSize);
        if (step.kind == QLatin1String("nup")) {
            m_columns = new QSpinBox(this);
            m_columns->setRange(1, 4);
            m_columns->setValue(params.value(QStringLiteral("cols")).toInt(2));
            m_rows = new QSpinBox(this);
            m_rows->setRange(1, 4);
            m_rows->setValue(params.value(QStringLiteral("rows")).toInt(2));
            m_form->addRow(tr("Columns"), m_columns);
            m_form->addRow(tr("Rows"), m_rows);
            connect(m_columns, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
            connect(m_rows, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
        } else {
            m_landscape = new QCheckBox(tr("Landscape sheets"), this);
            m_landscape->setChecked(params.value(QStringLiteral("landscape")).toBool(true));
            m_form->addRow(m_landscape);
            connect(m_landscape, &QCheckBox::toggled, this, [this] { notifyChanged(); });
        }
        m_marginMm = new QSpinBox(this);
        m_marginMm->setRange(0, 80);
        m_marginMm->setValue(params.value(QStringLiteral("margin_mm")).toInt(8));
        m_marginMm->setSuffix(tr(" mm"));
        m_gapMm = new QSpinBox(this);
        m_gapMm->setRange(0, 80);
        m_gapMm->setValue(params.value(QStringLiteral("gap_mm")).toInt(6));
        m_gapMm->setSuffix(tr(" mm"));
        m_form->addRow(tr("Margin"), m_marginMm);
        m_form->addRow(tr("Gap"), m_gapMm);
        connect(m_pageSize, &QComboBox::currentIndexChanged, this,
                [this] { notifyChanged(); });
        connect(m_marginMm, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
        connect(m_gapMm, &QSpinBox::valueChanged, this, [this] { notifyChanged(); });
    } else if (step.kind == QLatin1String("encrypt")) {
        m_password = new QLineEdit(this);
        m_password->setEchoMode(QLineEdit::Password);
        m_password->setText(params.value(QStringLiteral("user_password")).toString());
        m_form->addRow(tr("Password"), m_password);
        connect(m_password, &QLineEdit::textChanged, this, [this] { notifyChanged(); });
        auto *hint = new QLabel(tr("Password is kept only in this batch request; "
                                   "it is never saved in history."), this);
        hint->setWordWrap(true);
        m_form->addRow(hint);
    } else {
        m_form->addRow(new QLabel(tr("This step has no configurable parameters."), this));
    }
}

WorkflowStep WorkflowParamEditor::step() const
{
    WorkflowStep step = m_step;
    step.params = params();
    return step;
}

QJsonObject WorkflowParamEditor::params() const
{
    QJsonObject params = m_step.params;
    if (m_text)
        params.insert(QStringLiteral("text"), m_text->text());
    if (m_pages)
        params.insert(QStringLiteral("pages"), m_pages->text());
    if (m_languages)
        params.insert(QStringLiteral("languages"), m_languages->text());
    if (m_format)
        params.insert(QStringLiteral("format"), m_format->text());
    if (m_password) {
        params.insert(QStringLiteral("user_password"), m_password->text());
        params.insert(QStringLiteral("owner_password"), m_password->text());
    }
    if (m_mode)
        params.insert(QStringLiteral("mode"), m_mode->currentData().toString());
    if (m_preset)
        params.insert(QStringLiteral("preset"), m_preset->currentData().toString());
    if (m_profile)
        params.insert(QStringLiteral("profile"), m_profile->currentData().toString());
    if (m_tableFormat)
        params.insert(QStringLiteral("format"), m_tableFormat->currentData().toString());
    if (m_position)
        params.insert(QStringLiteral("position"), m_position->currentData().toString());
    if (m_pageSize)
        params.insert(QStringLiteral("page_size"), m_pageSize->currentData().toString());
    if (m_angle)
        params.insert(QStringLiteral("angle"), m_angle->currentData().toInt());
    if (m_dpi)
        params.insert(QStringLiteral("dpi"), m_dpi->value());
    if (m_quality)
        params.insert(QStringLiteral("quality"), m_quality->value());
    if (m_minRows)
        params.insert(QStringLiteral("min_rows"), m_minRows->value());
    if (m_minColumns)
        params.insert(QStringLiteral("min_columns"), m_minColumns->value());
    if (m_fontSize)
        params.insert(QStringLiteral("fontSize"), m_fontSize->value());
    if (m_rotation)
        params.insert(QStringLiteral("rotation"), m_rotation->value());
    if (m_start)
        params.insert(QStringLiteral("start"), m_start->value());
    if (m_margin)
        params.insert(QStringLiteral("margin"), m_margin->value());
    if (m_columns)
        params.insert(QStringLiteral("cols"), m_columns->value());
    if (m_rows)
        params.insert(QStringLiteral("rows"), m_rows->value());
    if (m_marginMm)
        params.insert(QStringLiteral("margin_mm"), m_marginMm->value());
    if (m_gapMm)
        params.insert(QStringLiteral("gap_mm"), m_gapMm->value());
    if (m_opacity)
        params.insert(QStringLiteral("opacity"), m_opacity->value());
    if (m_deskew)
        params.insert(QStringLiteral("deskew"), m_deskew->isChecked());
    if (m_rotate)
        params.insert(QStringLiteral("rotate"), m_rotate->isChecked());
    if (m_landscape)
        params.insert(QStringLiteral("landscape"), m_landscape->isChecked());
    return params;
}

void WorkflowParamEditor::notifyChanged()
{
    m_step.params = params();
    emit changed();
}

}  // namespace df
