#include "core/page_plan.h"

#include <algorithm>
#include <cmath>

#include "core/util.h"

namespace df {
namespace {

int normalize_rotation(int angle)
{
    static const int allowed[] = {-270, -180, -90, 0, 90, 180, 270};
    if (std::find(std::begin(allowed), std::end(allowed), angle) ==
        std::end(allowed))
        throw ApiError(400, "invalid_rotation",
                       "Rotation must be a multiple of 90 degrees");
    return ((angle % 360) + 360) % 360;
}

}  // namespace

std::vector<PagePlanEntry> parse_page_plan(
    const Json::Value &pages, const std::vector<int> &page_counts, int max_pages)
{
    if (!pages.isArray() || pages.empty())
        throw ApiError(400, "invalid_page_plan",
                       "Provide at least one page in the organizer plan");
    if (page_counts.empty())
        throw ApiError(422, "invalid_pdf", "The PDF has no readable pages");
    for (int count : page_counts)
        if (count <= 0)
            throw ApiError(422, "invalid_pdf", "A PDF has no readable pages");
    if (static_cast<int>(pages.size()) > max_pages)
        throw ApiError(400, "too_many_pages",
                       "The organizer plan exceeds the page limit");

    auto read_margin = [&](const Json::Value &value, const char *name,
                           double &target) {
        if (!value.isMember(name))
            return;
        if (!value[name].isNumeric())
            throw ApiError(400, "invalid_crop", "Crop margins must be numbers");
        target = value[name].asDouble();
        if (!std::isfinite(target) || target < 0 || target > 200)
            throw ApiError(400, "invalid_crop",
                           "Crop margins must be between 0 and 200 mm");
    };

    std::vector<PagePlanEntry> plan;
    plan.reserve(pages.size());
    for (const auto &value : pages)
    {
        if (!value.isObject())
            throw ApiError(400, "invalid_page_plan",
                           "Every page plan entry must be an object");
        PagePlanEntry entry;
        entry.blank = json_bool(value, "blank", false);
        if (value.isMember("input") && !value["input"].isNull())
        {
            if (!value["input"].isInt())
                throw ApiError(400, "invalid_page_plan",
                               "Input document index must be an integer");
            entry.input = value["input"].asInt();
        }
        if (entry.input < 1 ||
            entry.input > static_cast<int>(page_counts.size()))
            throw ApiError(400, "invalid_page_plan",
                           "Input document index is out of range");

        if (entry.blank)
        {
            if (value.isMember("source") && !value["source"].isNull())
                throw ApiError(400, "invalid_page_plan",
                               "A blank page cannot reference a source page");
            if (value.isMember("width_mm"))
            {
                if (!value["width_mm"].isNumeric())
                    throw ApiError(400, "invalid_page_plan",
                                   "Blank page width must be a number");
                entry.blank_width_mm = value["width_mm"].asDouble();
            }
            if (value.isMember("height_mm"))
            {
                if (!value["height_mm"].isNumeric())
                    throw ApiError(400, "invalid_page_plan",
                                   "Blank page height must be a number");
                entry.blank_height_mm = value["height_mm"].asDouble();
            }
            for (double dimension : {entry.blank_width_mm, entry.blank_height_mm})
                if (!std::isfinite(dimension) || dimension < 0 ||
                    dimension > 2000)
                    throw ApiError(400, "invalid_page_plan",
                                   "Blank page dimensions are out of range");
        }
        else
        {
            if (!value.isMember("source") ||
                (!value["source"].isInt() && !value["source"].isUInt()))
                throw ApiError(400, "invalid_page_plan",
                               "Every kept page needs a source page number");
            entry.source = value["source"].isInt()
                               ? value["source"].asInt()
                               : static_cast<int>(value["source"].asUInt());
            int count = page_counts[static_cast<size_t>(entry.input - 1)];
            if (entry.source < 1 || entry.source > count)
                throw ApiError(400, "invalid_page_plan",
                               "Source page is outside the document");
        }

        if (value.isMember("rotate"))
        {
            if (!value["rotate"].isInt())
                throw ApiError(400, "invalid_rotation",
                               "Rotation must be an integer");
            entry.rotate = normalize_rotation(value["rotate"].asInt());
        }

        if (value.isMember("crop_mm"))
        {
            double uniform = 0;
            if (!value["crop_mm"].isNumeric())
                throw ApiError(400, "invalid_crop",
                               "Crop margin must be a number");
            uniform = value["crop_mm"].asDouble();
            if (!std::isfinite(uniform) || uniform < 0 || uniform > 200)
                throw ApiError(400, "invalid_crop",
                               "Crop margin must be between 0 and 200 mm");
            entry.crop_left_mm = entry.crop_bottom_mm = uniform;
            entry.crop_right_mm = entry.crop_top_mm = uniform;
        }
        read_margin(value, "crop_left_mm", entry.crop_left_mm);
        read_margin(value, "crop_bottom_mm", entry.crop_bottom_mm);
        read_margin(value, "crop_right_mm", entry.crop_right_mm);
        read_margin(value, "crop_top_mm", entry.crop_top_mm);

        if (entry.blank &&
            (entry.rotate != 0 || entry.crop_left_mm > 0 ||
             entry.crop_bottom_mm > 0 || entry.crop_right_mm > 0 ||
             entry.crop_top_mm > 0))
            throw ApiError(400, "invalid_page_plan",
                           "Blank pages cannot be rotated or cropped");
        plan.push_back(entry);
    }
    return plan;
}

}  // namespace df
