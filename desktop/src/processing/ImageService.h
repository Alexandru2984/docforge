#pragma once

#include <QFuture>
#include <QJsonArray>
#include <QString>

namespace df {

struct ImageListResult
{
    bool ok{false};
    QJsonArray images;
    QString error;
};

class ImageService
{
public:
    static ImageListResult list(const QString &path);
    static QFuture<ImageListResult> listAsync(const QString &path);
};

}  // namespace df
