#pragma once

#include <QList>
#include <QRectF>
#include <QString>

namespace df {

struct NativeTextRun
{
    int page{0};
    int instruction{-1};
    QString text;
    QRectF rect;  // oriented page coordinates
    QString font;
    QString encoding;
    qreal size{0};
    bool editable{false};
    QString reason;
};

// Reads the supported native text runs of a PDF through the project helper.
// The call is synchronous and intended for UI-thread use on one document at a
// time; detection is fast for ordinary documents.
class NativeTextService
{
public:
    static bool available();
    static bool listRuns(const QString &path, QList<NativeTextRun> *runs,
                         QString *error = nullptr);
};

}  // namespace df
