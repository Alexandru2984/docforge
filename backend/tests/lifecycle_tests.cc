#include <gtest/gtest.h>

#include <stdexcept>

#include "worker/exec.h"

using namespace df;

TEST(Subprocess, ReadsLargeInputAndTimesOutWithoutAReader)
{
    RunOptions options;
    options.stdin_data.assign(512 * 1024, 'x');
    auto read = run_process({"wc", "-c"}, options);
    ASSERT_EQ(read.exit_code, 0) << read.err;
    EXPECT_EQ(std::stoul(read.out), options.stdin_data.size());

    options.timeout_seconds = 1;
    auto timeout = run_process({"sleep", "2"}, options);
    EXPECT_TRUE(timeout.timed_out);
}

TEST(Subprocess, ReapsChildWhenCancellationCheckFails)
{
    RunOptions options;
    options.cancel = []() -> bool { throw std::runtime_error("database offline"); };
    EXPECT_THROW(run_process({"sleep", "2"}, options), std::runtime_error);
}
