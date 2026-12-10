#pragma once

#include <string>
#include <vector>

namespace df {

struct ZipEntry
{
    std::string name;
    std::string path;
};

// Creates a ZIP archive using stored (uncompressed) entries. This is used for
// bundling already-compressed outputs; it intentionally avoids ZIP64, so
// archives must stay below 4 GiB.
void create_zip(const std::string &output,
                const std::vector<ZipEntry> &entries);

}  // namespace df
