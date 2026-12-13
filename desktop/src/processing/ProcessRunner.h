#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include <functional>

namespace df {

struct ProcessSpec
{
    QString program;
    QStringList arguments;
    QString workingDirectory;
    QProcessEnvironment extraEnvironment;
    QByteArray standardInput;
    int timeoutMs{120000};
    int maxOutputBytes{65536};
};

struct ProcessResult
{
    int exitCode{-1};
    bool started{false};
    bool timedOut{false};
    bool canceled{false};
    bool failedToStart{false};
    bool crashed{false};
    QString standardOutput;
    QString standardError;
    qint64 durationMs{0};
};

using CancelCheck = std::function<bool()>;

// Synchronous, bounded subprocess execution designed for worker threads.
// The environment is constructed explicitly rather than inherited wholesale.
ProcessResult runProcess(const ProcessSpec &spec, const CancelCheck &cancel = {});

QProcessEnvironment controlledEnvironment(const QString &workingDirectory,
                                          const QProcessEnvironment &extra = {});

}  // namespace df
