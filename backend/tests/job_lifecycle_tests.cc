#include <gtest/gtest.h>

#include <array>
#include <barrier>
#include <cstdlib>
#include <future>
#include <iostream>
#include <unistd.h>

#include "core/config.h"
#include "core/jobs.h"
#include "core/settings.h"
#include "core/util.h"

using namespace df;

TEST(JobLifecycle, EnforcesLimitsAndRejectsStaleOrCanceledAttempts)
{
    const auto *dsn = std::getenv("DOCFORGE_TEST_DATABASE");

    Db db(dsn, 4, "docforge-queue-test");
    Config config;
    config.encryption_key = std::string(32, 't');
    Settings settings(db);
    Jobs jobs(config, db, settings);
    const auto owner = uuid4();
    db.execute("INSERT INTO users (id,email,password_hash) VALUES ($1,$2,'test fixture')",
               pqxx::params{owner, owner + "@example.test"});
    struct Fixture
    {
        Db &db;
        const std::string &owner;
        ~Fixture()
        {
            try { db.execute("DELETE FROM users WHERE id=$1", pqxx::params{owner}); }
            catch (const std::exception &error) { ADD_FAILURE() << error.what(); }
        }
    } fixture{db, owner};
    const auto input = uuid4();
    const auto limit = settings.get_int("max_active_jobs_per_user", 3);
    ASSERT_EQ(limit, 3);
    std::array<std::future<bool>, 6> requests;
    std::barrier start(static_cast<std::ptrdiff_t>(requests.size()));
    for (auto &request : requests)
        request = std::async(std::launch::async, [&] {
            start.arrive_and_wait();
            try
            {
                jobs.enqueue(owner, "compress", Json::Value(Json::objectValue),
                             {input}, false, "synthetic job secret");
                return true;
            }
            catch (const ApiError &error)
            {
                EXPECT_EQ(error.code, "too_many_jobs");
                return false;
            }
        });
    int accepted = 0;
    for (auto &request : requests)
        accepted += request.get();
    ASSERT_EQ(accepted, limit);

    auto first = jobs.claim("first");
    ASSERT_TRUE(first);
    ASSERT_EQ(first->owner_id, owner);
    EXPECT_EQ(jobs.read_secret(first->id, first->lease_id), "synthetic job secret");
    db.execute("UPDATE jobs SET heartbeat_at=now()-interval '10 minutes' WHERE id=$1",
               pqxx::params{first->id});
    jobs.recover_stale(30);
    auto second = jobs.claim("second");
    ASSERT_TRUE(second);
    ASSERT_EQ(second->id, first->id);
    ASSERT_NE(second->lease_id, first->lease_id);
    EXPECT_TRUE(jobs.should_stop(first->id, first->lease_id));
    EXPECT_FALSE(jobs.read_secret(first->id, first->lease_id));
    EXPECT_EQ(jobs.read_secret(second->id, second->lease_id), "synthetic job secret");
    EXPECT_FALSE(jobs.succeed(first->id, first->lease_id, {}, Json::Value{}));
    std::string status;
    ASSERT_TRUE(jobs.cancel(owner, second->id, &status));
    EXPECT_EQ(status, "canceling");
    EXPECT_FALSE(jobs.succeed(second->id, second->lease_id, {}, Json::Value{}));
    db.execute("UPDATE jobs SET heartbeat_at=now()-interval '10 minutes' WHERE id=$1",
               pqxx::params{second->id});
    jobs.recover_stale(30);
    EXPECT_EQ(jobs.get(owner, second->id).status, "canceled");
}

int main(int argc, char **argv)
{
    const auto *dsn = std::getenv("DOCFORGE_TEST_DATABASE");
    if (!dsn || !*dsn)
    {
        std::cout << "Requires a migrated, isolated PostgreSQL database" << std::endl;
        ::_exit(77);
    }
    testing::InitGoogleTest(&argc, argv);
    int code = RUN_ALL_TESTS();

    // Test fixtures are destroyed by this point. Match the application's
    // libpqxx 7.10 shutdown workaround after collecting the test result.
    std::cout.flush();
    std::cerr.flush();
    ::_exit(code);
}
