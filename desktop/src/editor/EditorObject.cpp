#include "editor/EditorObject.h"

#include <QJsonArray>
#include <QUuid>

#include <cmath>

namespace df {

QString editorTypeName(EditorObjectType type)
{
    switch (type) {
    case EditorObjectType::Text:
        return QStringLiteral("text");
    case EditorObjectType::Image:
        return QStringLiteral("image");
    case EditorObjectType::Rectangle:
        return QStringLiteral("rect");
    case EditorObjectType::Ellipse:
        return QStringLiteral("ellipse");
    case EditorObjectType::Line:
        return QStringLiteral("line");
    case EditorObjectType::Ink:
        return QStringLiteral("ink");
    case EditorObjectType::Highlight:
        return QStringLiteral("highlight");
    case EditorObjectType::Signature:
        return QStringLiteral("signature");
    case EditorObjectType::Stamp:
        return QStringLiteral("stamp");
    }
    return QStringLiteral("text");
}

EditorObjectType editorTypeFromName(const QString &name)
{
    if (name == QLatin1String("image"))
        return EditorObjectType::Image;
    if (name == QLatin1String("rect"))
        return EditorObjectType::Rectangle;
    if (name == QLatin1String("ellipse"))
        return EditorObjectType::Ellipse;
    if (name == QLatin1String("line"))
        return EditorObjectType::Line;
    if (name == QLatin1String("ink"))
        return EditorObjectType::Ink;
    if (name == QLatin1String("highlight"))
        return EditorObjectType::Highlight;
    if (name == QLatin1String("signature"))
        return EditorObjectType::Signature;
    if (name == QLatin1String("stamp"))
        return EditorObjectType::Stamp;
    return EditorObjectType::Text;
}

QString editorAlignName(EditorTextAlign align)
{
    switch (align) {
    case EditorTextAlign::Center:
        return QStringLiteral("center");
    case EditorTextAlign::Right:
        return QStringLiteral("right");
    case EditorTextAlign::Justify:
        return QStringLiteral("justify");
    case EditorTextAlign::Left:
    default:
        return QStringLiteral("left");
    }
}

EditorTextAlign editorAlignFromName(const QString &name)
{
    if (name == QLatin1String("center"))
        return EditorTextAlign::Center;
    if (name == QLatin1String("right"))
        return EditorTextAlign::Right;
    if (name == QLatin1String("justify"))
        return EditorTextAlign::Justify;
    return EditorTextAlign::Left;
}

namespace {

QJsonArray pointArray(const QPolygonF &points)
{
    QJsonArray array;
    for (const QPointF &point : points) {
        array.append(QJsonArray{point.x(), point.y()});
    }
    return array;
}

QPolygonF pointsFromArray(const QJsonArray &array)
{
    QPolygonF points;
    for (const QJsonValue &value : array) {
        const QJsonArray point = value.toArray();
        if (point.size() == 2)
            points.append(QPointF(point.at(0).toDouble(), point.at(1).toDouble()));
    }
    return points;
}

QString colorName(const QColor &color)
{
    return color.alpha() == 255 ? color.name(QColor::HexRgb)
                                : color.name(QColor::HexArgb);
}

QColor colorFromName(const QJsonValue &value, const QColor &fallback)
{
    if (!value.isString())
        return fallback;
    const QColor color(value.toString());
    return color.isValid() ? color : fallback;
}

}  // namespace

bool EditorObject::isTextual() const
{
    return type == EditorObjectType::Text || type == EditorObjectType::Stamp ||
           type == EditorObjectType::Signature;
}

bool EditorObject::isShape() const
{
    return type == EditorObjectType::Rectangle ||
           type == EditorObjectType::Ellipse || type == EditorObjectType::Line ||
           type == EditorObjectType::Ink ||
           type == EditorObjectType::Highlight;
}

bool EditorObject::isPath() const
{
    return type == EditorObjectType::Line || type == EditorObjectType::Ink ||
           type == EditorObjectType::Signature;
}

QTransform EditorObject::rotationTransform() const
{
    if (qFuzzyIsNull(rotation))
        return QTransform();
    const QPointF center = rect.center();
    QTransform transform;
    transform.translate(center.x(), center.y());
    transform.rotate(rotation);
    transform.translate(-center.x(), -center.y());
    return transform;
}

QRectF EditorObject::bounds() const
{
    if (qFuzzyIsNull(rotation))
        return rect.normalized();
    return rotationTransform().mapRect(rect).normalized();
}

QPolygonF EditorObject::outline() const
{
    QPolygonF polygon(rect);
    if (!qFuzzyIsNull(rotation))
        polygon = rotationTransform().map(polygon);
    return polygon;
}

bool EditorObject::hitTest(const QPointF &point) const
{
    if (!visible)
        return false;
    if (qFuzzyIsNull(rotation))
        return rect.adjusted(-2, -2, 2, 2).contains(point);
    bool invertible = false;
    const QTransform inverse = rotationTransform().inverted(&invertible);
    const QPointF local = invertible ? inverse.map(point) : point;
    return rect.adjusted(-2, -2, 2, 2).contains(local);
}

void EditorObject::translate(const QPointF &delta)
{
    rect.translate(delta);
    for (QPointF &point : points)
        point += delta;
}

QJsonObject EditorObject::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), id);
    object.insert(QStringLiteral("page"), page);
    object.insert(QStringLiteral("type"), editorTypeName(type));
    object.insert(QStringLiteral("rect"),
                  QJsonArray{rect.x(), rect.y(), rect.width(), rect.height()});
    object.insert(QStringLiteral("rotation"), rotation);
    object.insert(QStringLiteral("opacity"), opacity);
    object.insert(QStringLiteral("locked"), locked);
    object.insert(QStringLiteral("visible"), visible);
    object.insert(QStringLiteral("group"), group);
    if (isTextual())
        object.insert(QStringLiteral("text"), text);
    if (isTextual() || type == EditorObjectType::Image) {
        object.insert(QStringLiteral("fontFamily"), fontFamily);
        object.insert(QStringLiteral("pointSize"), pointSize);
        object.insert(QStringLiteral("bold"), bold);
        object.insert(QStringLiteral("italic"), italic);
        object.insert(QStringLiteral("underline"), underline);
        object.insert(QStringLiteral("strikeout"), strikeout);
        object.insert(QStringLiteral("align"), editorAlignName(align));
        object.insert(QStringLiteral("wrap"), wrap);
        object.insert(QStringLiteral("lineSpacing"), lineSpacing);
        object.insert(QStringLiteral("paragraphSpacing"), paragraphSpacing);
        object.insert(QStringLiteral("indent"), indent);
        object.insert(QStringLiteral("color"), colorName(color));
    }
    if (type == EditorObjectType::Image)
        object.insert(QStringLiteral("imagePath"), imagePath);
    if (fill.alpha() > 0)
        object.insert(QStringLiteral("fill"), colorName(fill));
    if (border.alpha() > 0 && borderWidth > 0) {
        object.insert(QStringLiteral("border"), colorName(border));
        object.insert(QStringLiteral("borderWidth"), borderWidth);
    }
    if (!points.isEmpty())
        object.insert(QStringLiteral("points"), pointArray(points));
    if (aspectLocked)
        object.insert(QStringLiteral("aspectLocked"), true);
    if (autoHeight)
        object.insert(QStringLiteral("autoHeight"), true);
    return object;
}

EditorObject EditorObject::fromJson(const QJsonObject &object)
{
    EditorObject result;
    result.id = object.value(QStringLiteral("id")).toString();
    result.page = object.value(QStringLiteral("page")).toInt();
    result.type = editorTypeFromName(
        object.value(QStringLiteral("type")).toString());
    const QJsonArray rect = object.value(QStringLiteral("rect")).toArray();
    if (rect.size() == 4) {
        result.rect = QRectF(rect.at(0).toDouble(), rect.at(1).toDouble(),
                             rect.at(2).toDouble(), rect.at(3).toDouble());
    }
    result.rotation = object.value(QStringLiteral("rotation")).toDouble();
    result.opacity = object.value(QStringLiteral("opacity")).toDouble(1.0);
    result.locked = object.value(QStringLiteral("locked")).toBool();
    result.visible = object.value(QStringLiteral("visible")).toBool(true);
    result.group = object.value(QStringLiteral("group")).toInt();
    result.text = object.value(QStringLiteral("text")).toString();
    result.fontFamily = object.value(QStringLiteral("fontFamily")).toString();
    result.pointSize = object.value(QStringLiteral("pointSize")).toDouble(14.0);
    result.bold = object.value(QStringLiteral("bold")).toBool();
    result.italic = object.value(QStringLiteral("italic")).toBool();
    result.underline = object.value(QStringLiteral("underline")).toBool();
    result.strikeout = object.value(QStringLiteral("strikeout")).toBool();
    result.align =
        editorAlignFromName(object.value(QStringLiteral("align")).toString());
    result.wrap = object.value(QStringLiteral("wrap")).toBool(true);
    result.lineSpacing =
        object.value(QStringLiteral("lineSpacing")).toDouble(1.2);
    result.paragraphSpacing =
        object.value(QStringLiteral("paragraphSpacing")).toDouble(0.0);
    result.indent = object.value(QStringLiteral("indent")).toDouble(0.0);
    result.color = colorFromName(object.value(QStringLiteral("color")),
                                 QColor(0x1f, 0x23, 0x29));
    result.fill = colorFromName(object.value(QStringLiteral("fill")),
                                QColor(Qt::transparent));
    result.border = colorFromName(object.value(QStringLiteral("border")),
                                  QColor(Qt::transparent));
    result.borderWidth =
        object.value(QStringLiteral("borderWidth")).toDouble();
    result.imagePath = object.value(QStringLiteral("imagePath")).toString();
    result.points =
        pointsFromArray(object.value(QStringLiteral("points")).toArray());
    result.aspectLocked = object.value(QStringLiteral("aspectLocked")).toBool();
    result.autoHeight = object.value(QStringLiteral("autoHeight")).toBool();
    if (result.id.isEmpty())
        result.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return result;
}

}  // namespace df
