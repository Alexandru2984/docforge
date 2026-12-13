#pragma once

#include <QList>
#include <QRectF>
#include <QString>

namespace df {

struct AnnotationInfo
{
    int page{0};
    int index{-1};
    QString subtype;
    QString contents;
    QString color;
    QRectF rect;
    qreal opacity{1.0};
    bool editable{false};
    QString reason;
};

class AnnotationService
{
public:
    static bool available();
    static bool listAnnotations(const QString &path,
                                QList<AnnotationInfo> *annotations,
                                QString *error = nullptr);
};

}  // namespace df
