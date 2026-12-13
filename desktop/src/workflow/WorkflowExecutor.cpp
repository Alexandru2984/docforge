#include "workflow/WorkflowExecutor.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVariantMap>

#include <algorithm>

namespace df {
namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("df::WorkflowExecutor", text);
}

QString safeBase(const QString &value)
{
    QString base = QFileInfo(value).completeBaseName().trimmed();
    if (base.isEmpty())
        base = QStringLiteral("document");
    return base.left(120);
}

QJsonObject stepSummary(int index, const WorkflowStep &step,
                        const QStringList &outputs)
{
    QJsonObject summary;
    summary.insert(QStringLiteral("index"), index + 1);
    summary.insert(QStringLiteral("kind"), step.kind);
    summary.insert(QStringLiteral("mode"), workflowModeId(step.mode));
    summary.insert(QStringLiteral("status"), QStringLiteral("succeeded"));
    QJsonArray names;
    for (const QString &output : outputs)
        names.append(QFileInfo(output).fileName());
    summary.insert(QStringLiteral("outputs"), names);
    return summary;
}

}  // namespace

WorkflowExecutor::WorkflowExecutor(Capabilities capabilities,
                                   WorkflowDefinition workflow,
                                   QStringList inputs, QString outputDir,
                                   QString baseName)
    : m_capabilities(std::move(capabilities)),
      m_workflow(std::move(workflow)),
      m_inputs(std::move(inputs)),
      m_outputDir(std::move(outputDir)),
      m_baseName(safeBase(baseName))
{
}

OperationResult WorkflowExecutor::run(const RunCallbacks &callbacks) const
{
    QElapsedTimer timer;
    timer.start();
    OperationResult result;
    auto fail = [&result](const QString &code, const QString &message) {
        result.ok = false;
        result.errorCode = code;
        result.errorMessage = message;
        return result;
    };
    if (m_inputs.isEmpty())
        return fail(QStringLiteral("no_input"), tr("Select at least one input file."));
    if (m_inputs.size() > 40)
        return fail(QStringLiteral("too_many_inputs"),
                    tr("A workflow can process at most 40 input files."));
    if (m_outputDir.trimmed().isEmpty())
        return fail(QStringLiteral("no_output"), tr("Select an output folder."));

    QString validationError;
    if (!validateWorkflow(m_workflow, &validationError))
        return fail(QStringLiteral("invalid_workflow"), validationError);

    if (!QDir().mkpath(m_outputDir))
        return fail(QStringLiteral("workflow_staging"),
                    tr("Cannot create a workflow staging folder."));

    QTemporaryDir work(
        QDir(m_outputDir).filePath(QStringLiteral(".docforge-workflow-XXXXXX")));
    if (!work.isValid())
        return fail(QStringLiteral("workflow_staging"),
                    tr("Cannot create a workflow staging folder."));

    int totalUnits = 0;
    int currentCount = m_inputs.size();
    for (const WorkflowStep &step : m_workflow.steps) {
        if (step.mode == WorkflowStepMode::Each)
            totalUnits += std::max(1, currentCount);
        else
            totalUnits += 1;
        currentCount = step.mode == WorkflowStepMode::Each ? currentCount : 1;
    }
    totalUnits = std::max(1, totalUnits);

    Processor processor(m_capabilities);
    QStringList current = m_inputs;
    QJsonArray stepSummaries;
    int unit = 0;
    const qint64 budgetMs = 45LL * 60LL * 1000LL;
    const auto stopped = [&] {
        return (callbacks.cancel && callbacks.cancel()) || timer.elapsed() >= budgetMs;
    };

    for (int index = 0; index < m_workflow.steps.size(); ++index) {
        if (callbacks.cancel && callbacks.cancel())
            return fail(QStringLiteral("canceled"), tr("The workflow was canceled."));
        if (timer.elapsed() > budgetMs)
            return fail(QStringLiteral("workflow_timeout"),
                        tr("The workflow exceeded its execution budget."));

        const WorkflowStep &step = m_workflow.steps[index];
        const WorkflowKindInfo *info = workflowKind(step.kind);
        const bool last = index == m_workflow.steps.size() - 1;
        QStringList next;
        QJsonArray producedNames;

        auto runOne = [&](const QStringList &inputs, const QString &baseName,
                          const QString &itemDir, int unitIndex) {
            Operation operation = workflowOperation(step, inputs.value(0), baseName);
            RunCallbacks stepCallbacks;
            const int base = 2 + (unitIndex * 90) / totalUnits;
            const int span = std::max(1, 90 / totalUnits);
            stepCallbacks.progress = [&](int value) {
                if (!callbacks.progress)
                    return;
                if (value < 0) {
                    callbacks.progress(-1);
                    return;
                }
                callbacks.progress(base + (value * span) / 100);
            };
            stepCallbacks.cancel = stopped;
            const OperationResult stepResult =
                processor.run(operation, inputs, itemDir, baseName, stepCallbacks);
            if (!stepResult.ok) {
                result.ok = false;
                result.errorCode = timer.elapsed() >= budgetMs
                                       ? QStringLiteral("workflow_timeout")
                                       : stepResult.errorCode.isEmpty()
                                       ? QStringLiteral("workflow_step_failed")
                                       : stepResult.errorCode;
                result.errorMessage =
                    tr("Step %1 (%2) failed: %3")
                        .arg(index + 1)
                        .arg(info ? info->label : step.kind,
                             stepResult.errorMessage);
                result.details.insert(QStringLiteral("failed_step"), index + 1);
                result.details.insert(QStringLiteral("failed_kind"), step.kind);
                result.details.insert(QStringLiteral("workflow_steps"),
                                      QString::fromUtf8(QJsonDocument(stepSummaries)
                                                            .toJson(QJsonDocument::Compact)));
                return false;
            }
            if (stepResult.outputs.isEmpty()) {
                result.ok = false;
                result.errorCode = QStringLiteral("workflow_output");
                result.errorMessage =
                    tr("Step %1 (%2) produced no output.")
                        .arg(index + 1)
                        .arg(info ? info->label : step.kind);
                result.details.insert(QStringLiteral("failed_step"), index + 1);
                return false;
            }
            next.append(stepResult.outputs);
            return true;
        };

        if (step.mode == WorkflowStepMode::Each) {
            for (int item = 0; item < current.size(); ++item) {
                if (callbacks.cancel && callbacks.cancel())
                    return fail(QStringLiteral("canceled"),
                                tr("The workflow was canceled."));
                const QString base =
                    current.size() == 1 ? m_baseName : safeBase(current.at(item));
                const QString itemDir = QDir(work.path()).filePath(
                    QStringLiteral("step-%1-%2").arg(index).arg(item));
                if (!QDir().mkpath(itemDir))
                    return fail(QStringLiteral("workflow_staging"),
                                tr("Cannot create a workflow step folder."));
                if (!runOne({current.at(item)}, base, itemDir, unit++))
                    return result;
            }
        } else {
            const QString itemDir = QDir(work.path()).filePath(
                QStringLiteral("step-%1").arg(index));
            if (!QDir().mkpath(itemDir))
                return fail(QStringLiteral("workflow_staging"),
                            tr("Cannot create a workflow step folder."));
            if (!runOne(current, m_baseName, itemDir, unit++))
                return result;
        }

        if (next.isEmpty())
            return fail(QStringLiteral("workflow_output"),
                        tr("The workflow produced no output."));
        if (!last && info && info->multiOutput)
            return fail(QStringLiteral("workflow_output"),
                        tr("A multi-file step must be the final step."));
        current = next;
        stepSummaries.append(stepSummary(index, step, next));
    }

    if (stopped())
        return timer.elapsed() >= budgetMs
                   ? fail(QStringLiteral("workflow_timeout"),
                          tr("The workflow exceeded its execution budget."))
                   : fail(QStringLiteral("canceled"), tr("The workflow was canceled."));

    result.details.insert(QStringLiteral("workflow_id"),
                          QString::number(m_workflow.id));
    result.details.insert(QStringLiteral("workflow_name"), m_workflow.name);
    result.details.insert(QStringLiteral("workflow_steps"),
                          QString::fromUtf8(QJsonDocument(stepSummaries)
                                                .toJson(QJsonDocument::Compact)));
    result.details.insert(QStringLiteral("step_count"), m_workflow.steps.size());
    for (const QString &source : current) {
        const QString path = Processor::publishStagedOutput(
            source, m_outputDir, QFileInfo(source).fileName(), m_inputs);
        if (path.isEmpty()) {
            result.details.insert(QStringLiteral("partial"), !result.outputs.isEmpty());
            result.durationMs = timer.elapsed();
            return fail(QStringLiteral("publish_failed"),
                        QCoreApplication::translate(
                            "Processor", "Cannot publish the output file: %1")
                            .arg(QFileInfo(source).fileName()));
        }
        result.outputs.append(path);
    }
    result.ok = true;
    if (callbacks.progress)
        callbacks.progress(100);
    result.durationMs = timer.elapsed();
    return result;
}

}  // namespace df
