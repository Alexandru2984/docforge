#pragma once

#include <vector>

#include <json/json.h>

namespace df {

struct PagePlanEntry
{
    // 1-based source document and page. Zero for a blank page.
    int input{1};
    int source{0};
    bool blank{false};
    // Normalized to 0, 90, 180 or 270 degrees.
    int rotate{0};
    double crop_left_mm{0.0};
    double crop_bottom_mm{0.0};
    double crop_right_mm{0.0};
    double crop_top_mm{0.0};
    double blank_width_mm{0.0};
    double blank_height_mm{0.0};
};

// Parses and validates a declarative organizer page plan. The plan is an
// ordered list: repeating a source page duplicates it, omitting pages deletes
// them, and `blank: true` inserts a blank page.
std::vector<PagePlanEntry> parse_page_plan(
    const Json::Value &pages, const std::vector<int> &page_counts,
    int max_pages = 500);

}  // namespace df
