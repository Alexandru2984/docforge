#pragma once

#include <vector>

#include <json/json.h>

namespace df {

struct PagePlanEntry
{
    // 1-based source page. Zero for a blank page.
    int source{0};
    bool blank{false};
    // Normalized to 0, 90, 180 or 270 degrees.
    int rotate{0};
    double crop_mm{0.0};
};

// Parses and validates a declarative organizer page plan. The plan is an
// ordered list: repeating a source page duplicates it, omitting pages deletes
// them, and `blank: true` inserts a blank page.
std::vector<PagePlanEntry> parse_page_plan(const Json::Value &pages,
                                           int page_count,
                                           int max_pages = 500);

}  // namespace df
