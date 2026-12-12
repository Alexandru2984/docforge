#pragma once

#include <QString>
#include <QStringList>

#include "processing/ProcessRunner.h"

namespace df {

// Locates a Python runtime that provides the project-scoped document helpers
// (pikepdf + reportlab) and extracts the helper scripts from the resources.
class HelperRuntime
{
public:
    static const HelperRuntime &instance();

    bool available() const { return m_available; }
    QString pythonPath() const { return m_python; }
    QString pythonVersion() const { return m_version; }
    QString lastError() const { return m_error; }
    QString scriptPath(const QString &name, QString *error = nullptr) const;

    ProcessResult run(const QString &script, const QStringList &arguments,
                      const QString &workingDirectory, int timeoutMs = 180000,
                      const CancelCheck &cancel = {}) const;

private:
    HelperRuntime();
    HelperRuntime(const HelperRuntime &) = delete;
    HelperRuntime &operator=(const HelperRuntime &) = delete;

    bool probe(const QString &python);
    static QStringList candidateInterpreters();
    static QString helpersDirectory();

    bool m_available{false};
    QString m_python;
    QString m_version;
    QString m_error;
};

}  // namespace df
