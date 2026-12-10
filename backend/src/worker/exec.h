#pragma once

#include <functional>
#include <string>
#include <vector>

namespace df {

struct RunOptions
{
    std::string working_dir;
    int timeout_seconds{60};
    size_t max_output_bytes{65536};
    std::vector<std::pair<std::string, std::string>> environment;
    std::string stdin_data;
    std::function<bool()> cancel;
};

struct RunResult
{
    int exit_code{-1};
    bool timed_out{false};
    bool canceled{false};
    bool spawn_failed{false};
    std::string out;
    std::string err;
};

RunResult run_process(const std::vector<std::string> &argv,
                      const RunOptions &options);

}  // namespace df
