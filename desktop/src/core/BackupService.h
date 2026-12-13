#pragma once

#include <QJsonObject>
#include <QString>

#include "processing/ProcessRunner.h"

namespace df {

struct BackupResult
{
    bool ok{false};
    QString action;
    QString output;
    QString error;
    QJsonObject summary;
};

// Local, explicit backup operations for DocForge-managed data. Archive
// creation and restoration run through the project helper runtime; restoration
// always extracts into a new isolated folder.
class BackupService
{
public:
    static BackupResult create(const QString &destination,
                               const QString &notes = QString(),
                               const QString &databasePath = QString(),
                               const CancelCheck &cancel = {});
    static BackupResult verify(const QString &archive, const CancelCheck &cancel = {});
    static BackupResult restore(const QString &archive,
                                const QString &destination, const CancelCheck &cancel = {});
    static bool available();
};

}  // namespace df
