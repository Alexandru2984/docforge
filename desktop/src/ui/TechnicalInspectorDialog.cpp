#include "ui/TechnicalInspectorDialog.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "processing/InspectionService.h"

namespace df {
namespace {

QTreeWidgetItem *section(QTreeWidget *tree, const QString &title,
                         bool warning = false)
{
    auto *item = new QTreeWidgetItem(tree, {title});
    if (warning)
        item->setForeground(0, QColor(180, 90, 20));
    return item;
}

void addRow(QTreeWidgetItem *parent, const QString &key, const QString &value)
{
    new QTreeWidgetItem(parent, {key, value});
}

QString jsonValue(const QJsonValue &value)
{
    if (value.isBool())
        return value.toBool()
                   ? QCoreApplication::translate("TechnicalInspectorDialog", "yes")
                   : QCoreApplication::translate("TechnicalInspectorDialog", "no");
    if (value.isDouble())
        return QString::number(value.toDouble(), 'g', 6);
    if (value.isString())
        return value.toString();
    if (value.isArray())
        return QCoreApplication::translate("TechnicalInspectorDialog", "%1 item(s)")
            .arg(value.toArray().size());
    return {};
}

}  // namespace

TechnicalInspectorDialog::TechnicalInspectorDialog(const QString &source,
                                                   QWidget *parent)
    : QDialog(parent), m_source(source)
{
    setWindowTitle(tr("Technical inspector"));
    resize(860, 680);
    buildUi();
    if (!InspectionService::available()) {
        new QTreeWidgetItem(m_tree, {tr("The document helper runtime is not available.")});
        return;
    }
    m_watcher = new QFutureWatcher<InspectionResult>(this);
    connect(m_watcher, &QFutureWatcher<InspectionResult>::finished, this, [this] {
        const InspectionResult result = m_watcher->result();
        if (!result.ok) {
            new QTreeWidgetItem(m_tree, {result.error});
            return;
        }
        m_tree->clear();
        populate(result.data);
        m_loaded = true;
    });
    m_watcher->setFuture(InspectionService::inspectAsync(source));
}

void TechnicalInspectorDialog::buildUi()
{
    auto *layout = new QVBoxLayout(this);
    auto *header = new QLabel(
        tr("Read-only technical structure. This is not a PDF/X or eIDAS "
           "conformance claim."), this);
    header->setWordWrap(true);
    header->setProperty("role", "muted");
    layout->addWidget(header);
    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("TechnicalInspectorTree"));
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({tr("Property"), tr("Value")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    layout->addWidget(m_tree, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

int TechnicalInspectorDialog::topLevelCount() const
{
    return m_tree ? m_tree->topLevelItemCount() : 0;
}

void TechnicalInspectorDialog::populate(const QJsonObject &inspection)
{
    auto *file = section(m_tree, tr("Document"));
    addRow(file, tr("File"), QFileInfo(m_source).fileName());
    addRow(file, tr("PDF version"),
           inspection.value(QStringLiteral("pdf_version")).toString());
    addRow(file, tr("Pages"), QString::number(
                                 inspection.value(QStringLiteral("page_count")).toInt()));
    addRow(file, tr("Encrypted"),
           jsonValue(inspection.value(QStringLiteral("encrypted"))));
    addRow(file, tr("Linearized"),
           jsonValue(inspection.value(QStringLiteral("linearized"))));
    addRow(file, tr("JavaScript actions"),
           jsonValue(inspection.value(QStringLiteral("has_javascript"))));
    addRow(file, tr("XMP metadata"),
           jsonValue(inspection.value(QStringLiteral("has_xmp"))));
    for (const QString &profile :
         {QStringLiteral("declared_pdfa"), QStringLiteral("declared_pdfx")}) {
        const QJsonArray values = inspection.value(profile).toArray();
        if (!values.isEmpty()) {
            auto *item = section(m_tree, profile == QLatin1String("declared_pdfa")
                                             ? tr("Declared PDF/A")
                                             : tr("Declared PDF/X"), true);
            for (const QJsonValue &value : values)
                new QTreeWidgetItem(item, {value.toString()});
        }
    }

    auto *pages = section(m_tree, tr("Pages and boxes"));
    for (const QJsonValue &value :
         inspection.value(QStringLiteral("pages")).toArray()) {
        const QJsonObject page = value.toObject();
        auto *item = new QTreeWidgetItem(
            pages, {tr("Page"), QString::number(page.value(QStringLiteral("width")).toDouble(), 'g', 6) +
                                  QStringLiteral(" × ") +
                                  QString::number(page.value(QStringLiteral("height")).toDouble(), 'g', 6) +
                                  tr(" pt, rotation %1").arg(
                                      page.value(QStringLiteral("rotation")).toInt())});
        const QJsonObject boxes = page.value(QStringLiteral("boxes")).toObject();
        for (auto it = boxes.begin(); it != boxes.end(); ++it) {
            QStringList components;
            for (const QJsonValue &component : it.value().toArray())
                components.append(QString::number(component.toDouble(), 'g', 6));
            addRow(item, it.key(), components.join(QStringLiteral(", ")));
        }
    }

    auto *fonts = section(m_tree, tr("Fonts"));
    for (const QJsonValue &value :
         inspection.value(QStringLiteral("fonts")).toArray()) {
        const QJsonObject font = value.toObject();
        addRow(fonts, font.value(QStringLiteral("base_font")).toString(),
               tr("%1, %2").arg(font.value(QStringLiteral("subtype")).toString(),
                                font.value(QStringLiteral("embedded")).toBool()
                                    ? tr("embedded")
                                    : tr("not embedded")));
    }

    auto *resources = section(m_tree, tr("Resources"));
    addRow(resources, tr("Images"),
           QString::number(inspection.value(QStringLiteral("images")).toInt()));
    addRow(resources, tr("Maximum image pixels"),
           QString::number(inspection.value(QStringLiteral("max_image_pixels")).toInt()));
    addRow(resources, tr("Transparency"),
           jsonValue(inspection.value(QStringLiteral("transparency"))));
    addRow(resources, tr("Color spaces"),
           jsonValue(inspection.value(QStringLiteral("color_spaces"))));
    addRow(resources, tr("ICC profiles"),
           jsonValue(inspection.value(QStringLiteral("icc_profiles"))));
    addRow(resources, tr("Optional-content layers"),
           jsonValue(inspection.value(QStringLiteral("layers"))));
    addRow(resources, tr("Attachments"),
           jsonValue(inspection.value(QStringLiteral("attachments"))));
    addRow(resources, tr("Outlines"),
           jsonValue(inspection.value(QStringLiteral("outline"))));

    auto *forms = section(m_tree, tr("Forms"));
    for (const QJsonValue &value :
         inspection.value(QStringLiteral("form_fields")).toArray()) {
        const QJsonObject field = value.toObject();
        QStringList constraints;
        if (field.value(QStringLiteral("required")).toBool())
            constraints.append(tr("required"));
        if (field.value(QStringLiteral("read_only")).toBool())
            constraints.append(tr("read-only"));
        addRow(forms, field.value(QStringLiteral("name")).toString(),
               tr("%1 · %2").arg(field.value(QStringLiteral("type")).toString(),
                                 constraints.join(QStringLiteral(", "))));
    }

    auto *annotations = section(m_tree, tr("Annotations"));
    addRow(annotations, tr("Count"),
           QString::number(inspection.value(QStringLiteral("annotation_count")).toInt()));
    for (const QJsonValue &value :
         inspection.value(QStringLiteral("annotations")).toArray()) {
        const QJsonObject annotation = value.toObject();
        if (annotations->childCount() > 200)
            break;
        addRow(annotations,
               tr("Page %1 · %2").arg(annotation.value(QStringLiteral("page")).toInt())
                   .arg(annotation.value(QStringLiteral("subtype")).toString()),
               annotation.value(QStringLiteral("contents")).toString().left(200));
    }

    auto *signatures = section(m_tree, tr("Digital signatures"), true);
    const QJsonArray signatureArray =
        inspection.value(QStringLiteral("signatures")).toArray();
    if (signatureArray.isEmpty()) {
        addRow(signatures, tr("Present"), tr("no"));
    } else {
        for (const QJsonValue &value : signatureArray) {
            const QJsonObject signature = value.toObject();
            auto *item = new QTreeWidgetItem(
                signatures, {signature.value(QStringLiteral("name")).toString(),
                             signature.value(QStringLiteral("subfilter")).toString()});
            addRow(item, tr("Certificate subject"),
                   signature.value(QStringLiteral("subject")).toString());
            addRow(item, tr("Signing time"),
                   signature.value(QStringLiteral("signing_time")).toString());
            addRow(item, tr("Coverage"),
                   signature.value(QStringLiteral("coverage")).toString());
        }
        addRow(signatures, tr("Warning"),
               tr("Cryptographic integrity, chain trust and revocation were not "
                  "validated by a certificate authority service."));
    }

    auto *metadata = section(m_tree, tr("Metadata"));
    const QJsonObject meta = inspection.value(QStringLiteral("metadata")).toObject();
    for (auto it = meta.begin(); it != meta.end(); ++it)
        addRow(metadata, it.key(), it.value().toString());
    m_tree->expandItem(file);
}

}  // namespace df
