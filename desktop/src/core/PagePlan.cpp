#include "core/PagePlan.h"

#include <QJsonValue>

#include <cmath>

namespace df {
namespace {

double readMargin(const QJsonObject &value, const QString &name, double fallback)
{
    if (!value.contains(name))
        return fallback;
    const QJsonValue margin = value.value(name);
    if (!margin.isDouble())
        throw PagePlanError(QStringLiteral("Crop margins must be numbers"));
    const double result = margin.toDouble();
    if (!std::isfinite(result) || result < 0 || result > 200)
        throw PagePlanError(QStringLiteral("Crop margins must be between 0 and 200 mm"));
    return result;
}

int readRotation(const QJsonValue &value)
{
    if (!value.isDouble())
        throw PagePlanError(QStringLiteral("Rotation must be an integer"));
    const int angle = value.toInt();
    if (angle % 90 != 0)
        throw PagePlanError(QStringLiteral("Rotation must be a multiple of 90 degrees"));
    int normalized = angle % 360;
    if (normalized < 0)
        normalized += 360;
    return normalized;
}

}  // namespace

QList<PagePlanEntry> parsePagePlan(const QJsonArray &pages,
                                   const QList<int> &pageCounts, int maxPages)
{
    if (pages.isEmpty())
        throw PagePlanError(QStringLiteral("Provide at least one page in the plan"));
    if (pageCounts.isEmpty())
        throw PagePlanError(QStringLiteral("The PDF has no readable pages"));
    for (int count : pageCounts)
        if (count <= 0)
            throw PagePlanError(QStringLiteral("A PDF has no readable pages"));
    if (pages.size() > maxPages)
        throw PagePlanError(QStringLiteral("The page plan exceeds the page limit"));

    QList<PagePlanEntry> plan;
    plan.reserve(pages.size());
    for (const QJsonValue &value : pages) {
        if (!value.isObject())
            throw PagePlanError(QStringLiteral("Every page plan entry must be an object"));
        const QJsonObject object = value.toObject();
        PagePlanEntry entry;
        entry.blank = object.value(QStringLiteral("blank")).toBool(false);

        if (!object.value(QStringLiteral("input")).isUndefined() &&
            !object.value(QStringLiteral("input")).isNull()) {
            if (!object.value(QStringLiteral("input")).isDouble())
                throw PagePlanError(
                    QStringLiteral("Input document index must be an integer"));
            entry.input = object.value(QStringLiteral("input")).toInt();
        }
        if (entry.input < 1 || entry.input > pageCounts.size())
            throw PagePlanError(QStringLiteral("Input document index is out of range"));

        if (entry.blank) {
            if (!object.value(QStringLiteral("source")).isUndefined() &&
                !object.value(QStringLiteral("source")).isNull())
                throw PagePlanError(
                    QStringLiteral("A blank page cannot reference a source page"));
            if (object.contains(QStringLiteral("width_mm"))) {
                if (!object.value(QStringLiteral("width_mm")).isDouble())
                    throw PagePlanError(QStringLiteral("Blank page width must be a number"));
                entry.blankWidthMm = object.value(QStringLiteral("width_mm")).toDouble();
            }
            if (object.contains(QStringLiteral("height_mm"))) {
                if (!object.value(QStringLiteral("height_mm")).isDouble())
                    throw PagePlanError(QStringLiteral("Blank page height must be a number"));
                entry.blankHeightMm = object.value(QStringLiteral("height_mm")).toDouble();
            }
            for (double dimension : {entry.blankWidthMm, entry.blankHeightMm})
                if (!std::isfinite(dimension) || dimension < 0 || dimension > 2000)
                    throw PagePlanError(
                        QStringLiteral("Blank page dimensions are out of range"));
        } else {
            const QJsonValue source = object.value(QStringLiteral("source"));
            if (!source.isDouble())
                throw PagePlanError(
                    QStringLiteral("Every kept page needs a source page number"));
            entry.source = source.toInt();
            const int count = pageCounts.at(entry.input - 1);
            if (entry.source < 1 || entry.source > count)
                throw PagePlanError(
                    QStringLiteral("Source page is outside the document"));
        }

        if (object.contains(QStringLiteral("rotate")))
            entry.rotate = readRotation(object.value(QStringLiteral("rotate")));

        entry.cropLeftMm = readMargin(object, QStringLiteral("crop_left_mm"), 0);
        entry.cropBottomMm = readMargin(object, QStringLiteral("crop_bottom_mm"), 0);
        entry.cropRightMm = readMargin(object, QStringLiteral("crop_right_mm"), 0);
        entry.cropTopMm = readMargin(object, QStringLiteral("crop_top_mm"), 0);
        if (object.contains(QStringLiteral("crop_mm"))) {
            const double uniform = readMargin(object, QStringLiteral("crop_mm"), 0);
            entry.cropLeftMm = entry.cropBottomMm = uniform;
            entry.cropRightMm = entry.cropTopMm = uniform;
        }

        if (entry.blank &&
            (entry.rotate != 0 || entry.cropLeftMm > 0 || entry.cropBottomMm > 0 ||
             entry.cropRightMm > 0 || entry.cropTopMm > 0))
            throw PagePlanError(
                QStringLiteral("Blank pages cannot be rotated or cropped"));
        plan.append(entry);
    }
    return plan;
}

QJsonArray serializePagePlan(const QList<PagePlanEntry> &plan)
{
    QJsonArray array;
    for (const PagePlanEntry &entry : plan) {
        QJsonObject object;
        object.insert(QStringLiteral("input"), entry.input);
        if (entry.blank)
            object.insert(QStringLiteral("blank"), true);
        else
            object.insert(QStringLiteral("source"), entry.source);
        if (entry.rotate)
            object.insert(QStringLiteral("rotate"), entry.rotate);
        if (entry.cropLeftMm)
            object.insert(QStringLiteral("crop_left_mm"), entry.cropLeftMm);
        if (entry.cropBottomMm)
            object.insert(QStringLiteral("crop_bottom_mm"), entry.cropBottomMm);
        if (entry.cropRightMm)
            object.insert(QStringLiteral("crop_right_mm"), entry.cropRightMm);
        if (entry.cropTopMm)
            object.insert(QStringLiteral("crop_top_mm"), entry.cropTopMm);
        if (entry.blankWidthMm)
            object.insert(QStringLiteral("width_mm"), entry.blankWidthMm);
        if (entry.blankHeightMm)
            object.insert(QStringLiteral("height_mm"), entry.blankHeightMm);
        array.append(object);
    }
    return array;
}

}  // namespace df
