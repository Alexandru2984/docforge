#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "processing/Operation.h"
#include "processing/Processor.h"
#include "workflow/Workflow.h"

namespace df {

struct BatchRequest
{
    WorkflowStep step;
    QStringList inputs;
    QString outputDir;
    QString namePattern;
    bool zipOutput{false};
};

class BatchExecutor
{
public:
    BatchExecutor(Capabilities capabilities, BatchRequest request);

    OperationResult run(const RunCallbacks &callbacks = {}) const;

    static QJsonObject sanitizedRequest(const BatchRequest &request);

private:
    Capabilities m_capabilities;
    BatchRequest m_request;
};

}  // namespace df
