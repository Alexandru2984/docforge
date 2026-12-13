#pragma once

#include <QString>

namespace df {

// Platform-native application locations. DOCFORGE_DESKTOP_HOME overrides the
// data root for isolated automated tests and task-owned profiles.
class AppPaths
{
public:
    static QString dataDir();
    static QString cacheDir();
    static QString tempDir();
    static QString databasePath();
    static QString logsDir();
    static QString libraryDir();
    static QString draftsDir();
    static QString versionsDir();

    static bool ensureDirs(QString *error = nullptr);
};

}  // namespace df
