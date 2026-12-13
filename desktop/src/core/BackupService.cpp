#include "core/BackupService.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>

#include "core/AppPaths.h"
#include "core/Settings.h"
#include "processing/HelperRuntime.h"
#include "processing/Processor.h"

namespace df {
namespace {

BackupResult runHelper(const QJsonObject &plan, const QString &action, const CancelCheck &cancel)
{
    BackupResult result;
    result.action = action;
    if (!HelperRuntime::instance().available()) {
        result.error = QCoreApplication::translate(
            "BackupService", "The document helper runtime is not available.");
        return result;
    }
    QTemporaryDir work;
    if (!work.isValid()) {
        result.error = QCoreApplication::translate("BackupService",
                                                   "Cannot create a temporary folder.");
        return result;
    }
    const QString planPath = QDir(work.path()).filePath(QStringLiteral("backup.json"));
    QFile file(planPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        result.error = QCoreApplication::translate("BackupService",
                                                   "Cannot write the backup plan.");
        return result;
    }
    const QByteArray json = QJsonDocument(plan).toJson(QJsonDocument::Compact);
    if (file.write(json) != json.size() || !file.flush()) {
        result.error = file.errorString();
        return result;
    }
    file.close();
    const ProcessResult process = HelperRuntime::instance().run(
        QStringLiteral("backup.py"), {planPath}, work.path(), 1200000, cancel);
    if (process.canceled || process.timedOut || process.failedToStart) {
        result.error = QCoreApplication::translate(
            "BackupService", "The backup operation was interrupted.");
        return result;
    }
    const QJsonDocument document =
        QJsonDocument::fromJson(process.standardOutput.trimmed().toUtf8());
    if (!document.isObject()) {
        result.error = process.standardError.trimmed().isEmpty()
                           ? QCoreApplication::translate("BackupService",
                                                         "The backup helper returned no result.")
                           : process.standardError.trimmed().left(500);
        return result;
    }
    const QJsonObject object = document.object();
    if (process.exitCode != 0 || !object.value(QStringLiteral("ok")).toBool()) {
        result.error = object.value(QStringLiteral("detail")).toString(
            QCoreApplication::translate("BackupService", "The backup operation failed."));
        return result;
    }
    result.ok = true;
    result.output = object.value(QStringLiteral("output")).toString(
        object.value(QStringLiteral("destination")).toString());
    result.summary = object;
    return result;
}

QJsonObject preferences()
{
    QJsonObject object;
    object.insert(QStringLiteral("theme"), Settings::themeKey());
    object.insert(QStringLiteral("language"), Settings::language());
    object.insert(QStringLiteral("processing_concurrency"),
                  Settings::processingConcurrency());
    object.insert(QStringLiteral("show_thumbnails"), Settings::showThumbnails());
    object.insert(QStringLiteral("show_outline"), Settings::showOutline());
    return object;
}

}  // namespace

bool BackupService::available()
{
    return HelperRuntime::instance().available();
}

BackupResult BackupService::create(const QString &destination,
                                   const QString &notes,
                                   const QString &databasePath, const CancelCheck &cancel)
{
    BackupResult result;
    result.action = QStringLiteral("create");
    if (destination.trimmed().isEmpty()) {
        result.error = QCoreApplication::translate("BackupService",
                                                   "Choose a backup destination.");
        return result;
    }
    if (!destination.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive)) {
        result.error = QCoreApplication::translate(
            "BackupService", "The backup destination must be a .zip file.");
        return result;
    }
    const QFileInfo target(destination);
    if (target.exists() || target.isSymLink()) {
        result.error = QCoreApplication::translate(
            "BackupService", "DocForge does not overwrite an existing backup.");
        return result;
    }
    QTemporaryDir stage(QDir(target.absolutePath()).filePath(QStringLiteral(".docforge-backup-XXXXXX")));
    if (!stage.isValid()) {
        result.error = stage.errorString();
        return result;
    }
    const QString staged = stage.filePath(QStringLiteral("backup.zip"));
    QJsonObject plan;
    plan.insert(QStringLiteral("action"), QStringLiteral("create"));
    plan.insert(QStringLiteral("data_dir"), AppPaths::dataDir());
    plan.insert(QStringLiteral("database_path"),
                QFileInfo(databasePath.isEmpty() ? AppPaths::databasePath()
                                                 : databasePath).absoluteFilePath());
    plan.insert(QStringLiteral("output"), staged);
    plan.insert(QStringLiteral("preferences"), preferences());
    plan.insert(QStringLiteral("app_version"), QCoreApplication::applicationVersion());
    plan.insert(QStringLiteral("notes"), notes);
    result = runHelper(plan, QStringLiteral("create"), cancel);
    if (!result.ok)
        return result;
    const QString published = Processor::publishStagedOutput(
        staged, target.absolutePath(), target.fileName(), {}, false);
    if (published.isEmpty()) {
        result.ok = false;
        result.output.clear();
        result.error = QCoreApplication::translate(
            "Processor", "Cannot publish the output file: %1").arg(target.fileName());
        return result;
    }
    result.output = published;
    result.summary.insert(QStringLiteral("output"), published);
    return result;
}

BackupResult BackupService::verify(const QString &archive, const CancelCheck &cancel)
{
    BackupResult result;
    result.action = QStringLiteral("verify");
    if (!QFileInfo::exists(archive)) {
        result.error = QCoreApplication::translate("BackupService",
                                                   "The backup archive does not exist.");
        return result;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("action"), QStringLiteral("verify"));
    plan.insert(QStringLiteral("archive"), QFileInfo(archive).absoluteFilePath());
    return runHelper(plan, QStringLiteral("verify"), cancel);
}

BackupResult BackupService::restore(const QString &archive,
                                    const QString &destination, const CancelCheck &cancel)
{
    BackupResult result;
    result.action = QStringLiteral("restore");
    if (!QFileInfo::exists(archive)) {
        result.error = QCoreApplication::translate("BackupService",
                                                   "The backup archive does not exist.");
        return result;
    }
    if (destination.trimmed().isEmpty() || !QDir().mkpath(destination)) {
        result.error = QCoreApplication::translate("BackupService",
                                                   "Choose a writable restore folder.");
        return result;
    }
    const QString directory = QFileInfo(destination).canonicalFilePath();
    QTemporaryDir stage(QDir(directory).filePath(QStringLiteral(".docforge-restore-XXXXXX")));
    if (directory.isEmpty() || !stage.isValid()) {
        result.error = QCoreApplication::translate("BackupService",
                                                   "Choose a writable restore folder.");
        return result;
    }
    QJsonObject plan;
    plan.insert(QStringLiteral("action"), QStringLiteral("restore"));
    plan.insert(QStringLiteral("archive"), QFileInfo(archive).absoluteFilePath());
    plan.insert(QStringLiteral("destination"), directory);
    plan.insert(QStringLiteral("stage"), stage.path());
    return runHelper(plan, QStringLiteral("restore"), cancel);
}

}  // namespace df
