#pragma once

#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <functional>

#include "processing/Capabilities.h"
#include "processing/Operation.h"
#include "processing/ProcessRunner.h"

namespace df {

struct RunCallbacks
{
    // -1 means indeterminate. Values are advisory and never fabricated.
    std::function<void(int)> progress;
    CancelCheck cancel;
};

struct OperationResult
{
    bool ok{false};
    QString errorCode;
    QString errorMessage;
    QStringList outputs;
    QVariantMap details;
    qint64 durationMs{0};
};

class Processor
{
public:
    explicit Processor(const Capabilities &capabilities);

    OperationResult run(const Operation &operation, const QStringList &inputs,
                        const QString &outputDir, const QString &baseName,
                        const RunCallbacks &callbacks = {}) const;

    static QString suggestedBaseName(const QStringList &inputs);
    static QString publishStagedOutput(const QString &source, const QString &directory,
                                       const QString &name, const QStringList &inputs = {},
                                       bool allowSuffix = true);

private:
    const Capabilities &m_capabilities;
};

}  // namespace df
