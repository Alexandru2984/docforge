#include "core/AppPaths.h"

#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace df {
namespace {

QString overrideRoot()
{
    return qEnvironmentVariable("DOCFORGE_DESKTOP_HOME").trimmed();
}

QString baseLocation(QStandardPaths::StandardLocation location)
{
    const QString root = overrideRoot();
    if (!root.isEmpty())
        return root;
    return QStandardPaths::writableLocation(location);
}

}  // namespace

QString AppPaths::dataDir()
{
    const QString root = overrideRoot();
    if (!root.isEmpty())
        return QDir(root).filePath(QStringLiteral("data"));
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
}

QString AppPaths::cacheDir()
{
    const QString root = overrideRoot();
    if (!root.isEmpty())
        return QDir(root).filePath(QStringLiteral("cache"));
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
}

QString AppPaths::tempDir()
{
    const QString root = overrideRoot();
    if (!root.isEmpty())
        return QDir(root).filePath(QStringLiteral("tmp"));
    return QDir(QDir::tempPath()).filePath(QStringLiteral("docforge-desktop"));
}

QString AppPaths::databasePath()
{
    return QDir(dataDir()).filePath(QStringLiteral("docforge.db"));
}

QString AppPaths::logsDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("logs"));
}

QString AppPaths::libraryDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("library"));
}

QString AppPaths::draftsDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("drafts"));
}

QString AppPaths::versionsDir()
{
    return QDir(dataDir()).filePath(QStringLiteral("versions"));
}

bool AppPaths::ensureDirs(QString *error)
{
    const QStringList dirs{dataDir(), cacheDir(), tempDir(), logsDir(),
                           libraryDir(), draftsDir(), versionsDir()};
    for (const QString &dir : dirs) {
        if (!QDir().mkpath(dir)) {
            if (error)
                *error = QStringLiteral("Cannot create application directory: %1").arg(dir);
            return false;
        }
    }
    return true;
}

}  // namespace df
