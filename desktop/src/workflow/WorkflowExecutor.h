#pragma once

#include <QString>
#include <QStringList>

#include "processing/Operation.h"
#include "processing/Processor.h"
#include "workflow/Workflow.h"

namespace df {

// Executes an immutable workflow definition against local inputs. Every step
// runs through the normal Processor staging/validation path. Intermediate
// outputs live in a task-owned temporary directory and are never published.
class WorkflowExecutor
{
public:
    WorkflowExecutor(Capabilities capabilities, WorkflowDefinition workflow,
                     QStringList inputs, QString outputDir, QString baseName);

    OperationResult run(const RunCallbacks &callbacks = {}) const;

private:
    Capabilities m_capabilities;
    WorkflowDefinition m_workflow;
    QStringList m_inputs;
    QString m_outputDir;
    QString m_baseName;
};

}  // namespace df
