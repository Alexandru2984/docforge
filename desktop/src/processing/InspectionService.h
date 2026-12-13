#pragma once

#include <QFuture>
#include <QJsonObject>
#include <QString>

namespace df {

struct InspectionResult
{
    bool ok{false};
    QJsonObject data;
    QString error;
};

// Read-only PDF inspection through the bundled helper. Blocking inspection is
// available for tests and non-UI callers; dialogs use inspectAsync so a slow
// document never blocks the GUI thread.
class InspectionService
{
public:
    static bool available();
    static InspectionResult inspectBlocking(const QString &path);
    static QFuture<InspectionResult> inspectAsync(const QString &path);
    static bool inspect(const QString &path, QJsonObject *result,
                        QString *error = nullptr);
};

}  // namespace df
