#include "processing/HelperRuntime.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "processing/Capabilities.h"

namespace df {
const HelperRuntime &HelperRuntime::instance()
{
    static HelperRuntime runtime;
    return runtime;
}

HelperRuntime::HelperRuntime()
{
    for (const QString &candidate : candidateInterpreters()) {
        if (probe(candidate))
            break;
    }
}

QStringList HelperRuntime::candidateInterpreters()
{
    QStringList candidates;
    const QString override = qEnvironmentVariable("DOCFORGE_HELPER_PYTHON").trimmed();
    if (!override.isEmpty())
        candidates.append(override);

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList relative = {
#ifdef Q_OS_WIN
        QStringLiteral("/../.venv/Scripts/python.exe"),
        QStringLiteral("/../../.venv/Scripts/python.exe"),
#else
        QStringLiteral("/../.venv/bin/python"),
        QStringLiteral("/../../.venv/bin/python"),
#endif
    };
    for (const QString &suffix : relative)
        candidates.append(QDir::cleanPath(appDir + suffix));

    const QString systemPython =
        QStandardPaths::findExecutable(QStringLiteral("python3"));
    if (!systemPython.isEmpty())
        candidates.append(systemPython);
    candidates.removeDuplicates();
    return candidates;
}

bool HelperRuntime::probe(const QString &python)
{
    ProcessSpec spec;
    spec.program = python;
    spec.arguments = {QStringLiteral("-I"), QStringLiteral("-B"), QStringLiteral("-c"),
                      QStringLiteral("import pikepdf, reportlab;"
                                     "print(pikepdf.__version__ + ' ' + "
                                     "reportlab.Version)")};
    spec.timeoutMs = 8000;
    spec.maxOutputBytes = 4096;
    const ProcessResult result = runProcess(spec);
    if (!result.started || result.failedToStart || result.timedOut ||
        result.exitCode != 0)
        return false;
    const QString version = result.standardOutput.trimmed();
    if (version.isEmpty())
        return false;
    m_available = true;
    m_python = python;
    m_version = version;
    return true;
}

ProcessResult HelperRuntime::run(const QString &script,
                                 const QStringList &arguments,
                                 const QString &workingDirectory,
                                 int timeoutMs, const CancelCheck &cancel) const
{
    ProcessResult failed;
    if (!m_available) {
        failed.failedToStart = true;
        failed.standardError =
            QCoreApplication::translate("HelperRuntime",
                                        "The document helper runtime is not available.");
        return failed;
    }
    const QDir resources(QStringLiteral(":/helpers"));
    const QStringList entries = resources.entryList(QDir::Files, QDir::Name);
    if (!entries.contains(script)) {
        failed.failedToStart = true;
        failed.standardError = QCoreApplication::translate(
            "HelperRuntime", "The helper script is missing: %1").arg(script);
        return failed;
    }
    const QDir parent(workingDirectory.isEmpty() ? QDir::tempPath() : workingDirectory);
    QTemporaryDir directory(parent.filePath(QStringLiteral(".docforge-helpers-XXXXXX")));
    if (!directory.isValid()) {
        failed.failedToStart = true;
        failed.standardError = QCoreApplication::translate(
            "HelperRuntime", "Cannot create the helper folder");
        return failed;
    }
    for (const QString &entry : entries) {
        QFile resource(resources.filePath(entry));
        if (!resource.copy(directory.filePath(entry))) {
            failed.failedToStart = true;
            failed.standardError = resource.errorString();
            return failed;
        }
    }

    ProcessSpec spec;
    spec.program = m_python;
    spec.arguments = QStringList{QStringLiteral("-B"), QStringLiteral("-s"),
                                 directory.filePath(script)} + arguments;
    spec.workingDirectory = workingDirectory;
    spec.timeoutMs = timeoutMs;
    spec.maxOutputBytes = 262144;
    spec.extraEnvironment.insert(QStringLiteral("PYTHONIOENCODING"),
                                 QStringLiteral("utf-8"));
    spec.extraEnvironment.insert(QStringLiteral("PYTHONDONTWRITEBYTECODE"),
                                 QStringLiteral("1"));
    spec.extraEnvironment.insert(QStringLiteral("PYTHONNOUSERSITE"),
                                 QStringLiteral("1"));
    const QString verapdf = Capabilities::findVeraPdf();
    if (!verapdf.isEmpty())
        spec.extraEnvironment.insert(QStringLiteral("DOCFORGE_VERAPDF"), verapdf);
    return runProcess(spec, cancel);
}

}  // namespace df
