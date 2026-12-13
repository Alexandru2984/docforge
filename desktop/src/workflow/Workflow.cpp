#include "workflow/Workflow.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSet>

#include <algorithm>

namespace df {
namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("Workflow", text);
}

QJsonObject defaultsFor(const QString &kind)
{
    if (kind == QLatin1String("ocr")) {
        return QJsonObject{{QStringLiteral("languages"), QStringLiteral("eng+ron")},
                           {QStringLiteral("mode"), QStringLiteral("skip")},
                           {QStringLiteral("deskew"), true},
                           {QStringLiteral("rotate"), true}};
    }
    if (kind == QLatin1String("compress")) {
        return QJsonObject{{QStringLiteral("preset"), QStringLiteral("balanced")},
                           {QStringLiteral("dpi"), 150},
                           {QStringLiteral("quality"), 80}};
    }
    if (kind == QLatin1String("pdfa")) {
        return QJsonObject{{QStringLiteral("profile"), QStringLiteral("2b")}};
    }
    if (kind == QLatin1String("pdf_to_docx")) {
        return QJsonObject{{QStringLiteral("mode"), QStringLiteral("text")},
                           {QStringLiteral("pages"), QString()}};
    }
    if (kind == QLatin1String("tables")) {
        return QJsonObject{{QStringLiteral("format"), QStringLiteral("csv")},
                           {QStringLiteral("pages"), QStringLiteral("1-z")},
                           {QStringLiteral("min_rows"), 2},
                           {QStringLiteral("min_columns"), 2}};
    }
    if (kind == QLatin1String("watermark")) {
        return QJsonObject{{QStringLiteral("text"), QStringLiteral("CONFIDENTIAL")},
                           {QStringLiteral("fontSize"), 56},
                           {QStringLiteral("rotation"), 45},
                           {QStringLiteral("opacity"), 0.18},
                           {QStringLiteral("color"), QStringLiteral("#6b7280")}};
    }
    if (kind == QLatin1String("page_numbers")) {
        return QJsonObject{{QStringLiteral("position"), QStringLiteral("bottom-center")},
                           {QStringLiteral("format"), QStringLiteral("{n} / {total}")},
                           {QStringLiteral("start"), 1},
                           {QStringLiteral("fontSize"), 10},
                           {QStringLiteral("margin"), 28}};
    }
    if (kind == QLatin1String("rotate_pages")) {
        return QJsonObject{{QStringLiteral("angle"), 90},
                           {QStringLiteral("pages"), QStringLiteral("1-z")}};
    }
    if (kind == QLatin1String("extract_pages")) {
        return QJsonObject{{QStringLiteral("pages"), QStringLiteral("1")}};
    }
    if (kind == QLatin1String("encrypt")) {
        return QJsonObject{{QStringLiteral("user_password"), QString()},
                           {QStringLiteral("owner_password"), QString()}};
    }
    if (kind == QLatin1String("nup")) {
        return QJsonObject{{QStringLiteral("mode"), QStringLiteral("nup")},
                           {QStringLiteral("cols"), 2},
                           {QStringLiteral("rows"), 2},
                           {QStringLiteral("page_size"), QStringLiteral("a4")},
                           {QStringLiteral("margin_mm"), 8},
                           {QStringLiteral("gap_mm"), 6}};
    }
    if (kind == QLatin1String("booklet")) {
        return QJsonObject{{QStringLiteral("mode"), QStringLiteral("booklet")},
                           {QStringLiteral("page_size"), QStringLiteral("a4")},
                           {QStringLiteral("landscape"), true},
                           {QStringLiteral("margin_mm"), 8},
                           {QStringLiteral("gap_mm"), 6}};
    }
    return {};
}

QList<WorkflowKindInfo> makeKinds()
{
    QList<WorkflowKindInfo> kinds;
    auto add = [&kinds](const QString &id, const QString &label,
                        const QString &description, bool each, bool combined,
                        const QString &inputType, const QString &outputType,
                        bool multiOutput = false, bool firstOnly = false) {
        WorkflowKindInfo info;
        info.id = id;
        info.label = label;
        info.description = description;
        info.each = each;
        info.combined = combined;
        info.inputType = inputType;
        info.outputType = outputType;
        info.multiOutput = multiOutput;
        info.firstOnly = firstOnly;
        info.defaults = defaultsFor(id);
        kinds.append(info);
    };
    add(QStringLiteral("merge"), tr("Merge documents"),
        tr("Combine all selected PDF documents into one file."), false, true,
        QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("compress"), tr("Compress PDF"),
        tr("Reduce image resolution and stream size with a bounded preset."),
        true, false, QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("ocr"), tr("OCR searchable PDF"),
        tr("Add a local searchable text layer through OCRmyPDF."), true, false,
        QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("office_to_pdf"), tr("Office to PDF"),
        tr("Convert Office documents with an isolated LibreOffice profile."),
        true, false, QStringLiteral("office"), QStringLiteral("pdf"), false,
        true);
    add(QStringLiteral("pdf_to_docx"), tr("PDF to editable DOCX"),
        tr("Reconstruct editable text or a best-effort layout from a PDF."),
        true, false, QStringLiteral("pdf"), QStringLiteral("docx"));
    add(QStringLiteral("tables"), tr("Extract tables"),
        tr("Extract conservative text-aligned tables to CSV or XLSX."), true,
        false, QStringLiteral("pdf"), QStringLiteral("csv"), true);
    add(QStringLiteral("pdfa"), tr("PDF/A conversion"),
        tr("Convert to PDF/A and validate with veraPDF when available."), true,
        false, QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("sanitize"), tr("Sanitize copy"),
        tr("Remove active content, metadata and form structures from a copy."),
        true, false, QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("metadata_strip"), tr("Remove metadata"),
        tr("Remove document information and XMP metadata."), true, false,
        QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("watermark"), tr("Watermark"),
        tr("Add a local text watermark to every page."), true, false,
        QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("page_numbers"), tr("Page numbers"),
        tr("Add configurable page numbers to every page."), true, false,
        QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("text_extract"), tr("Extract text"),
        tr("Extract the existing PDF text layer to a UTF-8 text file."), true,
        false, QStringLiteral("pdf"), QStringLiteral("txt"));
    add(QStringLiteral("rotate_pages"), tr("Rotate pages"),
        tr("Rotate selected pages by 90, 180 or 270 degrees."), true, false,
        QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("reverse_pages"), tr("Reverse pages"),
        tr("Reverse the page order of each selected document."), true, false,
        QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("remove_blank"), tr("Remove blank pages"),
        tr("Detect visually blank pages and remove them from a copy."), true,
        false, QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("repair"), tr("Repair PDF"),
        tr("Rewrite recoverable PDF structure and report failures."), true,
        false, QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("extract_pages"), tr("Extract pages"),
        tr("Create a copy containing only the selected page ranges."), true,
        false, QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("nup"), tr("N-up layout"),
        tr("Place several pages on each sheet."), true, false,
        QStringLiteral("pdf"), QStringLiteral("pdf"));
    add(QStringLiteral("booklet"), tr("Booklet imposition"),
        tr("Create a saddle-stitch booklet imposition."), true, false,
        QStringLiteral("pdf"), QStringLiteral("pdf"));
    WorkflowKindInfo encrypt;
    encrypt.id = QStringLiteral("encrypt");
    encrypt.label = tr("Encrypt PDF (batch only)");
    encrypt.description = tr("Encrypt each document with a transient password. "
                            "Passwords are never saved in workflows or history.");
    encrypt.each = true;
    encrypt.combined = false;
    encrypt.inputType = QStringLiteral("pdf");
    encrypt.outputType = QStringLiteral("pdf");
    encrypt.persistedStep = false;
    encrypt.defaults = defaultsFor(encrypt.id);
    kinds.append(encrypt);
    return kinds;
}

QString paramsString(const QJsonObject &params, const QString &key,
                     const QString &fallback = {})
{
    return params.value(key).toString(fallback);
}

int paramsInt(const QJsonObject &params, const QString &key, int fallback)
{
    return params.value(key).toInt(fallback);
}

bool paramsBool(const QJsonObject &params, const QString &key, bool fallback)
{
    return params.value(key).toBool(fallback);
}

DocumentToolOptions toolOptions(const QString &helper, const QJsonObject &plan,
                                const QStringList &arguments,
                                const QString &outputName)
{
    DocumentToolOptions options;
    options.helper = helper;
    options.helperArguments = arguments;
    options.planJson = QString::fromUtf8(
        QJsonDocument(plan).toJson(QJsonDocument::Compact));
    options.outputName = outputName;
    return options;
}

QJsonObject planFor(const QString &input, const QJsonObject &params)
{
    QJsonObject plan = params;
    plan.insert(QStringLiteral("input"), input);
    return plan;
}

}  // namespace

namespace {
QList<WorkflowKindInfo> &workflowKindStorage()
{
    static QList<WorkflowKindInfo> kinds = makeKinds();
    return kinds;
}
}  // namespace

const QList<WorkflowKindInfo> &workflowKinds()
{
    return workflowKindStorage();
}

void reloadWorkflowTranslations()
{
    workflowKindStorage() = makeKinds();
}

const WorkflowKindInfo *workflowKind(const QString &id)
{
    for (const WorkflowKindInfo &info : workflowKinds())
        if (info.id == id)
            return &info;
    return nullptr;
}

QString workflowModeId(WorkflowStepMode mode)
{
    return mode == WorkflowStepMode::Combined ? QStringLiteral("combined")
                                               : QStringLiteral("each");
}

WorkflowStepMode workflowModeFromId(const QString &id)
{
    return id == QLatin1String("combined") ? WorkflowStepMode::Combined
                                            : WorkflowStepMode::Each;
}

QJsonArray workflowStepsToJson(const QList<WorkflowStep> &steps)
{
    QJsonArray array;
    for (const WorkflowStep &step : steps) {
        QJsonObject object;
        object.insert(QStringLiteral("kind"), step.kind);
        object.insert(QStringLiteral("mode"), workflowModeId(step.mode));
        object.insert(QStringLiteral("params"), step.params);
        array.append(object);
    }
    return array;
}

QList<WorkflowStep> workflowStepsFromJson(const QJsonArray &array)
{
    QList<WorkflowStep> steps;
    for (const QJsonValue &value : array) {
        const QJsonObject object = value.toObject();
        WorkflowStep step;
        step.kind = object.value(QStringLiteral("kind")).toString();
        step.mode = workflowModeFromId(
            object.value(QStringLiteral("mode")).toString());
        step.params = object.value(QStringLiteral("params")).toObject();
        if (!step.kind.isEmpty())
            steps.append(step);
    }
    return steps;
}

bool validateWorkflow(const WorkflowDefinition &workflow, QString *error)
{
    auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    const QString name = workflow.name.trimmed();
    if (name.isEmpty())
        return fail(tr("A workflow name is required."));
    if (name.size() > 120)
        return fail(tr("The workflow name is too long."));
    if (workflow.description.size() > 2000)
        return fail(tr("The workflow description is too long."));
    if (workflow.steps.isEmpty())
        return fail(tr("A workflow needs at least one step."));
    if (workflow.steps.size() > 10)
        return fail(tr("A workflow cannot contain more than 10 steps."));

    QString currentType = QStringLiteral("pdf");
    bool first = true;
    int operations = 0;
    for (int index = 0; index < workflow.steps.size(); ++index) {
        const WorkflowStep &step = workflow.steps.at(index);
        const WorkflowKindInfo *info = workflowKind(step.kind);
        if (!info)
            return fail(tr("Unsupported workflow step: %1").arg(step.kind));
        if (!info->persistedStep)
            return fail(tr("%1 cannot be saved in a workflow.").arg(info->label));
        if (step.mode == WorkflowStepMode::Each && !info->each)
            return fail(tr("%1 cannot run independently for each input.")
                            .arg(info->label));
        if (step.mode == WorkflowStepMode::Combined && !info->combined)
            return fail(tr("%1 cannot combine multiple inputs.")
                            .arg(info->label));
        if (index > 0 && info->firstOnly)
            return fail(tr("%1 must be the first step.").arg(info->label));
        if (!first && info->inputType != currentType)
            return fail(tr("%1 expects %2 input but the previous step produces %3.")
                            .arg(info->label, info->inputType, currentType));
        if (first) {
            first = false;
            currentType = info->inputType;
        }
        operations += 1;
        if (operations > 30)
            return fail(tr("The workflow exceeds the operation budget."));
        if (info->multiOutput && index != workflow.steps.size() - 1)
            return fail(tr("A step that produces multiple files must be last."));
        currentType = info->outputType;
    }
    if (error)
        error->clear();
    return true;
}

Operation workflowOperation(const WorkflowStep &step, const QString &input,
                            const QString &baseName)
{
    const WorkflowKindInfo *info = workflowKind(step.kind);
    Operation operation;
    operation.title = info ? info->label : step.kind;
    const QJsonObject &params = step.params;

    if (step.kind == QLatin1String("merge")) {
        operation.kind = OperationKind::Merge;
        operation.options = MergeOptions{baseName + QStringLiteral(".pdf")};
    } else if (step.kind == QLatin1String("compress")) {
        operation.kind = OperationKind::Compress;
        CompressOptions options;
        const QString preset = paramsString(params, QStringLiteral("preset"),
                                            QStringLiteral("balanced"));
        options.preset = preset == QLatin1String("lossless")
                             ? CompressionPreset::Lossless
                             : preset == QLatin1String("high")
                                   ? CompressionPreset::High
                                   : CompressionPreset::Balanced;
        options.dpi = std::clamp(paramsInt(params, QStringLiteral("dpi"), 150), 72, 600);
        options.quality =
            std::clamp(paramsInt(params, QStringLiteral("quality"), 80), 30, 100);
        operation.options = options;
    } else if (step.kind == QLatin1String("ocr")) {
        operation.kind = OperationKind::DocumentTool;
        operation.options = toolOptions(
            QStringLiteral("ocr.py"), planFor(input, params), {},
            baseName + QStringLiteral("-ocr.pdf"));
    } else if (step.kind == QLatin1String("office_to_pdf")) {
        operation.kind = OperationKind::DocumentTool;
        operation.options = toolOptions(
            QStringLiteral("office_to_pdf.py"), planFor(input, {}), {},
            baseName + QStringLiteral(".pdf"));
    } else if (step.kind == QLatin1String("pdf_to_docx")) {
        operation.kind = OperationKind::DocumentTool;
        operation.options = toolOptions(
            QStringLiteral("run_web_tool.py"),
            planFor(input, params), {QStringLiteral("pdf_to_docx.py")},
            baseName + QStringLiteral(".docx"));
    } else if (step.kind == QLatin1String("tables")) {
        operation.kind = OperationKind::DocumentTool;
        operation.options = toolOptions(
            QStringLiteral("run_web_tool.py"), planFor(input, params),
            {QStringLiteral("tables.py")},
            QStringLiteral("tables.") +
                paramsString(params, QStringLiteral("format"), QStringLiteral("csv")));
    } else if (step.kind == QLatin1String("pdfa")) {
        operation.kind = OperationKind::DocumentTool;
        operation.options = toolOptions(
            QStringLiteral("run_web_tool.py"), planFor(input, params),
            {QStringLiteral("pdfa.py")}, baseName + QStringLiteral("-pdfa.pdf"));
    } else if (step.kind == QLatin1String("sanitize")) {
        operation.kind = OperationKind::DocumentTool;
        QJsonObject plan = planFor(input, {});
        plan.insert(QStringLiteral("remove_forms"), true);
        plan.insert(QStringLiteral("remove_annotations"), false);
        operation.options = toolOptions(
            QStringLiteral("run_web_tool.py"), plan,
            {QStringLiteral("secure.py"), QStringLiteral("sanitize")},
            baseName + QStringLiteral("-sanitized.pdf"));
    } else if (step.kind == QLatin1String("metadata_strip")) {
        operation.kind = OperationKind::MetadataStrip;
    } else if (step.kind == QLatin1String("watermark") ||
               step.kind == QLatin1String("page_numbers")) {
        operation.kind = OperationKind::DocumentTool;
        QJsonObject plan = planFor(input, params);
        plan.insert(QStringLiteral("mode"), step.kind);
        operation.options = toolOptions(
            QStringLiteral("decorate.py"), plan, {},
            baseName + QStringLiteral("-decorated.pdf"));
    } else if (step.kind == QLatin1String("text_extract")) {
        operation.kind = OperationKind::PdfToText;
    } else if (step.kind == QLatin1String("rotate_pages")) {
        operation.kind = OperationKind::RotatePages;
        RotationSpec spec;
        spec.angle = paramsInt(params, QStringLiteral("angle"), 90);
        spec.pages = paramsString(params, QStringLiteral("pages"),
                                  QStringLiteral("1-z"));
        operation.options = RotateOptions{{spec}};
    } else if (step.kind == QLatin1String("reverse_pages")) {
        operation.kind = OperationKind::ReversePages;
    } else if (step.kind == QLatin1String("remove_blank")) {
        operation.kind = OperationKind::DocumentTool;
        operation.options = toolOptions(
            QStringLiteral("remove_blank.py"), planFor(input, params), {},
            baseName + QStringLiteral("-clean.pdf"));
    } else if (step.kind == QLatin1String("repair")) {
        operation.kind = OperationKind::Repair;
    } else if (step.kind == QLatin1String("extract_pages")) {
        operation.kind = OperationKind::ExtractPages;
        PagesOptions options;
        options.pages = paramsString(params, QStringLiteral("pages"),
                                     QStringLiteral("1"));
        operation.options = options;
    } else if (step.kind == QLatin1String("nup") ||
               step.kind == QLatin1String("booklet")) {
        operation.kind = OperationKind::DocumentTool;
        QJsonObject plan = planFor(input, params);
        plan.insert(QStringLiteral("mode"), step.kind == QLatin1String("booklet")
                                                ? QStringLiteral("booklet")
                                                : QStringLiteral("nup"));
        operation.options = toolOptions(
            QStringLiteral("run_web_tool.py"), plan,
            {QStringLiteral("impose.py")}, baseName + QStringLiteral("-imposed.pdf"));
    } else if (step.kind == QLatin1String("encrypt")) {
        operation.kind = OperationKind::DocumentTool;
        QJsonObject plan = planFor(input, params);
        plan.insert(QStringLiteral("allow_copy"), false);
        plan.insert(QStringLiteral("allow_print"), true);
        DocumentToolOptions options = toolOptions(
            QStringLiteral("run_web_tool.py"), plan,
            {QStringLiteral("secure.py"), QStringLiteral("encrypt")},
            baseName + QStringLiteral("-encrypted.pdf"));
        options.validationPassword = params.value(QStringLiteral("user_password")).toString();
        operation.options = options;
    }
    return operation;
}

QList<WorkflowDefinition> builtInWorkflowTemplates()
{
    QList<WorkflowDefinition> templates;
    auto add = [&templates](const QString &name, const QString &description,
                            const QList<WorkflowStep> &steps) {
        WorkflowDefinition workflow;
        workflow.name = name;
        workflow.description = description;
        workflow.steps = steps;
        templates.append(workflow);
    };
    auto step = [](const QString &kind, WorkflowStepMode mode,
                   const QJsonObject &params = {}) {
        WorkflowStep value;
        value.kind = kind;
        value.mode = mode;
        value.params = params.isEmpty() ? defaultsFor(kind) : params;
        return value;
    };

    add(tr("Scan to searchable compressed PDF"),
        tr("OCR scanned pages, then reduce the image-heavy output size."),
        {step(QStringLiteral("ocr"), WorkflowStepMode::Each),
         step(QStringLiteral("compress"), WorkflowStepMode::Each)});
    add(tr("Office documents to PDF"),
        tr("Convert selected Office documents to PDF without macros."),
        {step(QStringLiteral("office_to_pdf"), WorkflowStepMode::Each)});
    add(tr("Merge and number pages"),
        tr("Combine selected PDFs and add a page number footer."),
        {step(QStringLiteral("merge"), WorkflowStepMode::Combined),
         step(QStringLiteral("page_numbers"), WorkflowStepMode::Each)});
    add(tr("Compress and sanitize"),
        tr("Reduce size and remove active content and metadata from a copy."),
        {step(QStringLiteral("compress"), WorkflowStepMode::Each),
         step(QStringLiteral("sanitize"), WorkflowStepMode::Each)});
    add(tr("OCR and extract text"),
        tr("Make scans searchable, then export their text layer."),
        {step(QStringLiteral("ocr"), WorkflowStepMode::Each),
         step(QStringLiteral("text_extract"), WorkflowStepMode::Each)});
    add(tr("PDF to editable DOCX"),
        tr("Create an editable Word document from PDF text or layout."),
        {step(QStringLiteral("pdf_to_docx"), WorkflowStepMode::Each)});
    add(tr("PDF/A archival preparation"),
        tr("Convert to PDF/A and record independent validation when available."),
        {step(QStringLiteral("pdfa"), WorkflowStepMode::Each)});
    add(tr("Print-ready booklet"),
        tr("Create a saddle-stitch booklet with a landscape sheet size."),
        {step(QStringLiteral("booklet"), WorkflowStepMode::Each)});
    add(tr("Extract tables from PDFs"),
        tr("Write conservative CSV tables for each selected PDF."),
        {step(QStringLiteral("tables"), WorkflowStepMode::Each)});
    return templates;
}

}  // namespace df
