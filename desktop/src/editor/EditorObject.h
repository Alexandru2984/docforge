#pragma once

#include <QColor>
#include <QJsonObject>
#include <QPolygonF>
#include <QRectF>
#include <QString>
#include <QTransform>

namespace df {

enum class EditorObjectType {
    Text,
    Image,
    Rectangle,
    Ellipse,
    Line,
    Ink,
    Highlight,
    Signature,
    Stamp,
};

enum class EditorTextAlign {
    Left,
    Center,
    Right,
    Justify,
};

QString editorTypeName(EditorObjectType type);
EditorObjectType editorTypeFromName(const QString &name);
QString editorAlignName(EditorTextAlign align);
EditorTextAlign editorAlignFromName(const QString &name);

struct EditorObject
{
    QString id;
    int page{0};
    EditorObjectType type{EditorObjectType::Text};
    QRectF rect;  // oriented page coordinates in points, top-left origin
    qreal rotation{0};  // degrees clockwise around the rect center
    qreal opacity{1.0};
    bool locked{false};
    bool visible{true};
    int group{0};

    QString text;
    QString fontFamily;
    qreal pointSize{14.0};
    bool bold{false};
    bool italic{false};
    bool underline{false};
    bool strikeout{false};
    EditorTextAlign align{EditorTextAlign::Left};
    bool wrap{true};
    qreal lineSpacing{1.2};
    qreal paragraphSpacing{0.0};
    qreal indent{0.0};
    QColor color{QColor(0x1f, 0x23, 0x29)};

    QColor fill{Qt::transparent};
    QColor border{Qt::transparent};
    qreal borderWidth{0.0};
    bool aspectLocked{false};
    bool autoHeight{false};

    QPolygonF points;  // absolute page coordinates for line/ink
    QString imagePath;

    bool isTextual() const;
    bool isShape() const;
    bool isPath() const;
    QTransform rotationTransform() const;
    QRectF bounds() const;
    QPolygonF outline() const;
    bool hitTest(const QPointF &point) const;
    void translate(const QPointF &delta);

    QJsonObject toJson() const;
    static EditorObject fromJson(const QJsonObject &object);
};

}  // namespace df
