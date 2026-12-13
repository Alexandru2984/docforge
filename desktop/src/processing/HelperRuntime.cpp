#include "processing/HelperRuntime.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QStandardPaths>

#include <mutex>

#include "core/AppPaths.h"
#include "processing/Capabilities.h"

namespace df {
namespace {

constexpr const char *kResourcePrefix = ":/helpers/";
constexpr const char *kHelpersVersion = "2";

QString trimmed(const QString &value)
{
    return value.trimmed();
}

}  // namespace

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

    candidates.append(QDir::current().filePath(QStringLiteral(".venv/bin/python")));
    const QString systemPython =
        QStandardPaths::findExecutable(QStringLiteral("python3"));
    if (!systemPython.isEmpty())
        candidates.append(systemPython);
    candidates.append(QStringLiteral("python3"));
    candidates.removeDuplicates();
    return candidates;
}

bool HelperRuntime::probe(const QString &python)
{
    ProcessSpec spec;
    spec.program = python;
    spec.arguments = {QStringLiteral("-c"),
                      QStringLiteral("import pikepdf, reportlab;"
                                     "print(pikepdf.__version__ + ' ' + "
                                     "reportlab.Version)")};
    spec.workingDirectory = QDir::tempPath();
    spec.timeoutMs = 8000;
    spec.maxOutputBytes = 4096;
    const ProcessResult result = runProcess(spec);
    if (!result.started || result.failedToStart || result.timedOut ||
        result.exitCode != 0)
        return false;
    const QString version = trimmed(result.standardOutput);
    if (version.isEmpty())
        return false;
    m_available = true;
    m_python = python;
    m_version = version;
    return true;
}

QString HelperRuntime::helpersDirectory()
{
    const QString root = AppPaths::cacheDir();
    return QDir(root).filePath(QStringLiteral("helpers/%1")
                                   .arg(QString::fromLatin1(kHelpersVersion)));
}

QString HelperRuntime::scriptPath(const QString &name, QString *error) const
{
    const QString directory = helpersDirectory();
    if (!QDir().mkpath(directory)) {
        if (error)
            *error = QCoreApplication::translate("HelperRuntime",
                                                 "Cannot create the helper folder");
        return {};
    }

    const QDir resources(QStringLiteral(":/helpers"));
    for (const QString &entry :
         resources.entryList(QDir::Files, QDir::Name)) {
        QFile resource(resources.filePath(entry));
        if (!resource.open(QIODevice::ReadOnly)) {
            if (error)
                *error = QCoreApplication::translate(
                             "HelperRuntime", "The helper script is missing: %1")
                             .arg(entry);
            return {};
        }
        const QByteArray content = resource.readAll();
        resource.close();
        const QString path = QDir(directory).filePath(entry);
        QFile existing(path);
        if (existing.exists() && existing.size() == content.size()) {
            if (existing.open(QIODevice::ReadOnly) &&
                existing.readAll() == content)
                continue;
        }
        QSaveFile destination(path);
        if (!destination.open(QIODevice::WriteOnly)) {
            if (error)
                *error = destination.errorString();
            return {};
        }
        destination.write(content);
        if (!destination.commit()) {
            if (error)
                *error = destination.errorString();
            return {};
        }
    }

    const QString path = QDir(directory).filePath(name);
    if (!QFileInfo::exists(path)) {
        if (error)
            *error = QCoreApplication::translate("HelperRuntime",
                                                 "The helper script is missing: %1")
                         .arg(name);
        return {};
    }
    return path;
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
    QString error;
    const QString path = scriptPath(script, &error);
    if (path.isEmpty()) {
        failed.failedToStart = true;
        failed.standardError = error;
        return failed;
    }
    ProcessSpec spec;
    spec.program = m_python;
    spec.arguments = QStringList{QStringLiteral("-B"), path} + arguments;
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
