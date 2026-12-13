#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>

#include "processing/Operation.h"

namespace df {

enum class WorkflowStepMode {
    Each,
    Combined,
};

struct WorkflowStep
{
    QString kind;
    WorkflowStepMode mode{WorkflowStepMode::Each};
    QJsonObject params;
};

struct WorkflowDefinition
{
    qint64 id{0};
    QString name;
    QString description;
    QList<WorkflowStep> steps;
    qint64 createdAt{0};
    qint64 updatedAt{0};
};

struct WorkflowKindInfo
{
    QString id;
    QString label;
    QString description;
    bool each{true};
    bool combined{false};
    QString inputType{QStringLiteral("pdf")};
    QString outputType{QStringLiteral("pdf")};
    bool multiOutput{false};
    bool firstOnly{false};
    bool persistedStep{true};  // false for steps that must not store secrets
    QJsonObject defaults;
};

const QList<WorkflowKindInfo> &workflowKinds();
void reloadWorkflowTranslations();
const WorkflowKindInfo *workflowKind(const QString &id);
QString workflowModeId(WorkflowStepMode mode);
WorkflowStepMode workflowModeFromId(const QString &id);

bool validateWorkflow(const WorkflowDefinition &workflow, QString *error);
QJsonArray workflowStepsToJson(const QList<WorkflowStep> &steps);
QList<WorkflowStep> workflowStepsFromJson(const QJsonArray &array);

// Builds the concrete processor operation for one workflow step. The caller
// supplies the actual input path and a safe base name. Parameters are copied
// so the workflow definition remains immutable at submission time.
Operation workflowOperation(const WorkflowStep &step, const QString &input,
                            const QString &baseName);

QList<WorkflowDefinition> builtInWorkflowTemplates();

}  // namespace df
