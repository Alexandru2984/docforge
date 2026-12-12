#include <gtest/gtest.h>

#include <array>
#include <barrier>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <thread>
#include <unistd.h>

#include "core/config.h"
#include "core/documents.h"
#include "core/jobs.h"
#include "core/settings.h"
#include "core/storage.h"
#include "core/util.h"

using namespace df;
namespace fs = std::filesystem;

namespace {

struct TestStorage
{
    TestStorage()
    {
        char path[] = "/tmp/docforge-publication-test-XXXXXX";
        const auto *created = ::mkdtemp(path);
        if (!created)
            throw std::runtime_error("could not create isolated test storage");
        root = created;
    }

    ~TestStorage()
    {
        std::error_code error;
        fs::remove_all(root, error);
        EXPECT_FALSE(error);
    }

    std::string root;
};

class OutputPublication : public testing::Test
{
  protected:
    TestStorage temp;
    Db db{std::getenv("DOCFORGE_TEST_DATABASE"), 4, "docforge-publication-test"};
    Config config;
    Settings settings{db};
    Storage storage{temp.root, temp.root + "/tmp"};
    Jobs jobs{config, db, settings};
    Documents documents{db, storage, settings};
    std::string owner = uuid4();

    void SetUp() override
    {
        storage.initialize();
        db.execute("INSERT INTO users (id,email,password_hash,storage_quota_bytes) "
                   "VALUES ($1,$2,'test fixture',100)",
                   pqxx::params{owner, owner + "@example.test"});
    }

    void TearDown() override
    {
        db.execute("DELETE FROM job_output_publications WHERE job_id IN "
                   "(SELECT id FROM jobs WHERE owner_id=$1)", pqxx::params{owner});
        db.execute("DELETE FROM users WHERE id=$1", pqxx::params{owner});
    }

    Job claim(const std::string &kind = "compress")
    {
        const auto enqueued = jobs.enqueue(owner, kind, Json::Value(Json::objectValue), {uuid4()});
        const auto claimed = jobs.claim("publication-test");
        if (!claimed || claimed->id != enqueued.id)
            throw std::runtime_error("job was not claimed by isolated test");
        return *claimed;
    }

    PreparedOutput output(const std::string &name, const std::string &content)
    {
        PreparedOutput result;
        result.document.name = name;
        result.document.mime = "text/plain";
        result.document.version_operation = "test";
        result.path = storage.temp_root() + "/" + uuid4();
        std::ofstream(result.path) << content;
        return result;
    }

    std::vector<std::string> planned_keys(const Job &job)
    {
        const auto row = db.query_one("SELECT keys::text AS keys FROM job_output_publications "
                                      "WHERE lease_id=$1", pqxx::params{job.lease_id});
        std::vector<std::string> result;
        if (!row["keys"].empty())
            for (const auto &key : json_parse(row["keys"]))
                result.push_back(key.asString());
        return result;
    }

    void expire(const Job &job)
    {
        db.execute("UPDATE jobs SET heartbeat_at=now()-interval '10 minutes' WHERE id=$1",
                   pqxx::params{job.id});
        jobs.recover_stale(30);
    }

    std::string fault_dsn(const std::string &name)
    {
        return std::string(std::getenv("DOCFORGE_TEST_DATABASE")) + " host=" +
               std::getenv("DOCFORGE_TEST_FAULT_SOCKET") +
               " hostaddr='' port=5432 sslmode=disable gssencmode=disable "
               "connect_timeout=3 application_name=" + name;
    }
};

TEST_F(OutputPublication, RetainsCommittedDocumentsWhenAcknowledgmentIsLost)
{
    if (!std::getenv("DOCFORGE_TEST_FAULT_SOCKET"))
        GTEST_SKIP() << "requires the PostgreSQL connection fault fixture";
    const auto job = claim();
    Db disconnected(fault_dsn("df-lost-ack"), 1, "docforge-ack-test");
    Documents publisher(disconnected, storage, settings);
    auto first = output("first.txt", "first");
    first.thumbnail_path = output("thumb.png", "thumbnail bytes").path;
    EXPECT_THROW(publisher.publish_job_outputs(job, {first, output("second.txt", "second")},
                                               {}, false, {}), pqxx::in_doubt_error);

    const auto completed = jobs.get(owner, job.id);
    ASSERT_EQ(completed.status, "succeeded");
    const auto ids = json_parse(completed.output_ids_json);
    ASSERT_EQ(ids.size(), 2);
    EXPECT_EQ(documents.count(owner), 2);
    EXPECT_EQ(documents.usage(owner), 11);
    EXPECT_FALSE(jobs.fail(job.id, job.lease_id, "connection_lost", {}, true));
    EXPECT_FALSE(documents.publish_job_outputs(job, {output("retry.txt", "retry")}, {}, false, {}));
    EXPECT_TRUE(planned_keys(job).empty());

    documents.reconcile_job_outputs(20);
    for (const auto &id : ids)
    {
        const auto doc = documents.get(owner, id.asString());
        EXPECT_TRUE(storage.exists(doc.storage_key));
    }
    const auto published = documents.get(owner, ids[0].asString());
    EXPECT_EQ(published.sha256, sha256_hex("first"));
    EXPECT_TRUE(storage.exists(published.thumb_key));
    EXPECT_EQ(jobs.get(owner, job.id).status, "succeeded");
    EXPECT_EQ(documents.usage(owner), 11);
}

TEST_F(OutputPublication, DefersReconciliationUntilDatabaseConfirmsAbortedAttempt)
{
    if (!std::getenv("DOCFORGE_TEST_FAULT_SOCKET"))
        GTEST_SKIP() << "requires the PostgreSQL connection fault fixture";
    const auto job = claim();
    Db disconnected(fault_dsn("df-before-commit"), 1, "docforge-commit-test");
    Documents publisher(disconnected, storage, settings);
    EXPECT_THROW(publisher.publish_job_outputs(job, {output("first.txt", "first"),
                                                     output("second.txt", "second")},
                                               {}, false, {}), pqxx::failure);
    const auto abandoned = planned_keys(job);
    ASSERT_EQ(abandoned.size(), 2);
    EXPECT_EQ(documents.count(owner), 0);
    EXPECT_EQ(documents.usage(owner), 0);
    EXPECT_EQ(jobs.get(owner, job.id).status, "running");
    EXPECT_TRUE(storage.exists(abandoned[0]));
    EXPECT_TRUE(storage.exists(abandoned[1]));
    expire(job);
    auto retry = jobs.claim("publication-retry");
    ASSERT_TRUE(retry);
    ASSERT_EQ(retry->id, job.id);
    ASSERT_NE(retry->lease_id, job.lease_id);

    Db unavailable(fault_dsn("df-reconcile-offline"), 1, "docforge-outage-test");
    Documents reconciler(unavailable, storage, settings);
    EXPECT_THROW(reconciler.reconcile_job_outputs(20), pqxx::broken_connection);
    EXPECT_TRUE(storage.exists(abandoned[0]));
    EXPECT_TRUE(storage.exists(abandoned[1]));
    EXPECT_EQ(planned_keys(job), abandoned);
    EXPECT_FALSE(documents.publish_job_outputs(job, {output("stale.txt", "stale")}, {}, false, {}));
    ASSERT_TRUE(documents.publish_job_outputs(*retry, {output("retry.txt", "retry")},
                                              {}, false, {}));
    documents.reconcile_job_outputs(20);
    EXPECT_FALSE(storage.exists(abandoned[0]));
    EXPECT_FALSE(storage.exists(abandoned[1]));
    EXPECT_TRUE(planned_keys(job).empty());
    EXPECT_EQ(documents.count(owner), 1);
    EXPECT_EQ(documents.usage(owner), 5);
    const auto completed = jobs.get(owner, job.id);
    ASSERT_EQ(completed.status, "succeeded");
    const auto ids = json_parse(completed.output_ids_json);
    ASSERT_EQ(ids.size(), 1);
    EXPECT_TRUE(storage.exists(documents.get(owner, ids[0].asString()).storage_key));
}

TEST_F(OutputPublication, CommitsEveryFileAndPartialBatchSummaryTogether)
{
    const auto job = claim("batch");
    const auto folder = uuid4();
    db.execute("INSERT INTO folders (id,owner_id,name) VALUES ($1,$2,'output folder')",
               pqxx::params{folder, owner});
    auto first = output("first.txt", "first");
    first.thumbnail_path = output("thumbnail", "thumbnail bytes").path;
    auto second = output("second.txt", "second");
    Json::Value result(Json::objectValue);
    result["failed"] = 1;
    result["succeeded"] = 2;
    ASSERT_TRUE(documents.publish_job_outputs(job, {first, second}, folder, false, result));
    const auto completed = jobs.get(owner, job.id);
    ASSERT_EQ(completed.status, "succeeded");
    EXPECT_EQ(json_parse(completed.result_json), result);
    const auto ids = json_parse(completed.output_ids_json);
    ASSERT_EQ(ids.size(), 2);
    const auto saved_first = documents.get(owner, ids[0].asString());
    const auto saved_second = documents.get(owner, ids[1].asString());
    EXPECT_EQ(saved_first.folder_id, folder);
    EXPECT_EQ(saved_second.folder_id, folder);
    EXPECT_EQ(saved_first.source_job_id, job.id);
    EXPECT_EQ(saved_first.size_bytes, 5);
    EXPECT_EQ(saved_second.size_bytes, 6);
    EXPECT_EQ(saved_first.sha256, sha256_hex("first"));
    std::ifstream contents(storage.path_for_key(saved_first.storage_key));
    std::string first_text;
    std::getline(contents, first_text);
    EXPECT_EQ(first_text, "first");
    EXPECT_TRUE(storage.exists(saved_first.thumb_key));
    EXPECT_EQ(documents.usage(owner), 11);
    EXPECT_TRUE(planned_keys(job).empty());
    documents.reconcile_job_outputs(20);
    EXPECT_TRUE(storage.exists(saved_first.storage_key));
    EXPECT_TRUE(storage.exists(saved_second.storage_key));
}

TEST_F(OutputPublication, AccountDeletionRemovesActiveAndTrashedFiles)
{
    const auto job = claim();
    auto active = output("active.txt", "active");
    auto trashed = output("trashed.txt", "trashed");
    trashed.thumbnail_path = output("thumb.png", "thumbnail bytes").path;
    ASSERT_TRUE(documents.publish_job_outputs(job, {active, trashed}, {}, false, {}));
    const auto ids = json_parse(jobs.get(owner, job.id).output_ids_json);
    const auto first = documents.get(owner, ids[0].asString());
    const auto second = documents.get(owner, ids[1].asString());
    documents.trash(owner, second.id);
    EXPECT_THROW(documents.purge(owner, first.id), ApiError);
    ASSERT_TRUE(storage.exists(first.storage_key));
    ASSERT_TRUE(storage.exists(second.storage_key));
    ASSERT_TRUE(storage.exists(second.thumb_key));
    documents.delete_account(owner);
    EXPECT_FALSE(storage.exists(first.storage_key));
    EXPECT_FALSE(storage.exists(second.storage_key));
    EXPECT_FALSE(storage.exists(second.thumb_key));
    EXPECT_EQ(documents.count(owner), 0);
    EXPECT_THROW(jobs.get(owner, job.id), ApiError);
}

TEST_F(OutputPublication, CannotPublishAfterSourceIsPermanentlyDeleted)
{
    const auto source = documents.create_from_upload(
        owner, output("source", "%PDF-1.4\n% synthetic").path, "source.pdf", false);
    const auto job = claim();
    auto prepared = output("result.txt", "prepared bytes");
    prepared.document.parent_id = source.id;
    documents.trash(owner, source.id);
    documents.purge(owner, source.id);
    EXPECT_FALSE(storage.exists(source.storage_key));
    EXPECT_THROW(documents.publish_job_outputs(job, {prepared}, {}, false, {}), ApiError);
    const auto keys = planned_keys(job);
    ASSERT_EQ(keys.size(), 1);
    EXPECT_TRUE(storage.exists(keys[0]));
    EXPECT_EQ(documents.usage(owner), 0);
    ASSERT_TRUE(jobs.fail(job.id, job.lease_id, "parent_missing", {}, false));
    documents.reconcile_job_outputs(20);
    EXPECT_TRUE(planned_keys(job).empty());
    EXPECT_FALSE(storage.exists(keys[0]));
}

TEST_F(OutputPublication, RecoversPartialPreparationWithoutTouchingNewAttempt)
{
    const auto job = claim("workflow");
    auto missing = output("missing.txt", "sample");
    missing.path += "-missing";
    EXPECT_THROW(documents.publish_job_outputs(job, {output("first.txt", "first"), missing},
                                              {}, false, {}), std::exception);
    const auto keys = planned_keys(job);
    ASSERT_EQ(keys.size(), 2);
    EXPECT_TRUE(storage.exists(keys[0]));
    EXPECT_FALSE(storage.exists(keys[1]));
    EXPECT_EQ(documents.usage(owner), 0);
    documents.reconcile_job_outputs(20);
    EXPECT_TRUE(storage.exists(keys[0]));
    EXPECT_EQ(planned_keys(job), keys);

    expire(job);
    const auto retry = jobs.claim("retry");
    ASSERT_TRUE(retry);
    ASSERT_EQ(retry->id, job.id);
    ASSERT_NE(retry->lease_id, job.lease_id);
    EXPECT_FALSE(documents.publish_job_outputs(job, {output("stale.txt", "stale")},
                                               {}, false, {}));
    ASSERT_TRUE(documents.publish_job_outputs(*retry, {output("retry.txt", "retry")},
                                              {}, false, {}));
    documents.reconcile_job_outputs(20);
    EXPECT_TRUE(planned_keys(job).empty());
    EXPECT_FALSE(storage.exists(keys[0]));
    EXPECT_EQ(documents.usage(owner), 5);
}

TEST_F(OutputPublication, RollsBackEarlierRowsAndCleansOnlyTheFailedManifest)
{
    const auto job = claim();
    auto second = output("second.txt", "second");
    second.document.parent_id = uuid4();
    const auto unrelated_key = storage.new_key(".txt");
    storage.write_bytes(unrelated_key, "unrelated");
    EXPECT_THROW(documents.publish_job_outputs(job, {output("first.txt", "first"), second},
                                              {}, false, {}), ApiError);
    const auto keys = planned_keys(job);
    ASSERT_EQ(keys.size(), 2);
    EXPECT_TRUE(storage.exists(keys[0]));
    EXPECT_TRUE(storage.exists(keys[1]));
    EXPECT_EQ(documents.count(owner), 0);
    EXPECT_EQ(json_parse(jobs.get(owner, job.id).output_ids_json).size(), 0);
    ASSERT_TRUE(jobs.cancel(owner, job.id, nullptr));
    EXPECT_FALSE(documents.publish_job_outputs(job, {output("canceled.txt", "canceled")},
                                               {}, false, {}));
    ASSERT_TRUE(jobs.mark_canceled(job.id, job.lease_id));
    documents.reconcile_job_outputs(20);
    EXPECT_TRUE(planned_keys(job).empty());
    EXPECT_FALSE(storage.exists(keys[0]));
    EXPECT_FALSE(storage.exists(keys[1]));
    EXPECT_TRUE(storage.exists(unrelated_key));
    EXPECT_EQ(documents.usage(owner), 0);
}

TEST_F(OutputPublication, SerializesAggregateQuotaDuringConcurrentFinalization)
{
    const auto first = claim();
    const auto second = claim();
    std::barrier start(2);
    auto publish = [&](const Job &job) {
        auto a = output("a.txt", std::string(30, 'a'));
        auto b = output("b.txt", std::string(30, 'b'));
        start.arrive_and_wait();
        try
        {
            return documents.publish_job_outputs(job, {a, b}, {}, false, {});
        }
        catch (const ApiError &error)
        {
            EXPECT_EQ(error.code, "quota_exceeded");
            EXPECT_TRUE(jobs.fail(job.id, job.lease_id, error.code, error.what(), false));
            return false;
        }
    };
    auto a = std::async(std::launch::async, publish, first);
    auto b = std::async(std::launch::async, publish, second);
    const auto first_won = a.get();
    const auto second_won = b.get();
    ASSERT_NE(first_won, second_won);
    EXPECT_EQ(documents.count(owner), 2);
    EXPECT_EQ(documents.usage(owner), 60);
    documents.reconcile_job_outputs(20);
    EXPECT_TRUE(planned_keys(first).empty());
    EXPECT_TRUE(planned_keys(second).empty());
}

TEST_F(OutputPublication, CancellationAfterFilesAreStagedPreventsVisibility)
{
    const auto job = claim();
    const auto source = output("canceled.txt", "synthetic");
    pqxx::connection control{std::getenv("DOCFORGE_TEST_DATABASE")};
    pqxx::work owner_lock(control);
    owner_lock.exec("SELECT id FROM users WHERE id=$1 FOR UPDATE", pqxx::params{owner});
    auto publish = std::async(std::launch::async, [&] {
        return documents.publish_job_outputs(job, {source}, {}, false, {});
    });
    std::vector<std::string> keys;
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        keys = planned_keys(job);
        if (!keys.empty() && storage.exists(keys.front()))
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    EXPECT_EQ(keys.size(), 1);
    if (!keys.empty())
    {
        EXPECT_TRUE(storage.exists(keys.front()));
    }
    EXPECT_EQ(documents.count(owner), 0);
    EXPECT_TRUE(jobs.cancel(owner, job.id, nullptr));
    owner_lock.commit();
    EXPECT_FALSE(publish.get());
    EXPECT_TRUE(jobs.mark_canceled(job.id, job.lease_id));
    documents.reconcile_job_outputs(20);
    EXPECT_TRUE(planned_keys(job).empty());
    EXPECT_EQ(documents.count(owner), 0);
}

TEST_F(OutputPublication, RetainsStagedFilesAfterConnectionLossUntilRetry)
{
    const auto job = claim();
    Db publisher{std::getenv("DOCFORGE_TEST_DATABASE"), 1, "docforge-publication-interruption"};
    Documents isolated_publisher{publisher, storage, settings};
    const auto pid = publisher.query_one("SELECT pg_backend_pid() AS pid").as_i64("pid");
    const auto source = output("staged.txt", "synthetic");
    pqxx::connection control{std::getenv("DOCFORGE_TEST_DATABASE")};
    pqxx::work owner_lock(control);
    owner_lock.exec("SELECT id FROM users WHERE id=$1 FOR UPDATE", pqxx::params{owner});
    auto publish = std::async(std::launch::async, [&] {
        return isolated_publisher.publish_job_outputs(job, {source}, {}, false, {});
    });
    std::vector<std::string> keys;
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        keys = planned_keys(job);
        if (!keys.empty() && storage.exists(keys.front()))
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    EXPECT_EQ(keys.size(), 1);
    EXPECT_TRUE(db.query_one("SELECT pg_terminate_backend($1) AS stopped",
                             pqxx::params{pid}).as_bool("stopped"));
    owner_lock.commit();
    EXPECT_THROW(publish.get(), pqxx::broken_connection);
    ASSERT_EQ(keys.size(), 1);
    EXPECT_TRUE(storage.exists(keys.front()));
    EXPECT_EQ(documents.count(owner), 0);
    documents.reconcile_job_outputs(20);
    EXPECT_TRUE(storage.exists(keys.front()));
    expire(job);
    documents.reconcile_job_outputs(20);
    EXPECT_FALSE(storage.exists(keys.front()));
    EXPECT_TRUE(planned_keys(job).empty());
    EXPECT_TRUE(publisher.healthy());
}

TEST(DatabasePool, ReplacesRepeatedlyInterruptedSingleConnection)
{
    const auto *dsn = std::getenv("DOCFORGE_TEST_DATABASE");
    Db pool(dsn, 1, "docforge-pool-test");
    Db control(dsn, 1, "docforge-pool-control");
    for (int cycle = 0; cycle < 3; ++cycle)
    {
        const auto pid = pool.query_one("SELECT pg_backend_pid() AS pid").as_i64("pid");
        ASSERT_GT(pid, 0);
        ASSERT_TRUE(control.query_one("SELECT pg_terminate_backend($1) AS stopped",
                                      pqxx::params{pid}).as_bool("stopped"));
        // The disconnect may already be visible when libpq checks the socket.
        if (!pool.healthy())
        {
            EXPECT_TRUE(pool.healthy());
        }
        EXPECT_NE(pool.query_one("SELECT pg_backend_pid() AS pid").as_i64("pid"), pid);
    }
}

TEST_F(OutputPublication, ConcurrentVersionRestoresCreateIndependentRevisions)
{
    db.execute("UPDATE users SET storage_quota_bytes=1024 WHERE id=$1", pqxx::params{owner});
    const auto source = documents.create_from_upload(
        owner, output("fixture", "%PDF-1.4\n% synthetic fixture bytes\n").path,
        "revision.pdf", false);
    std::barrier start(2);
    auto restore = [&] {
        start.arrive_and_wait();
        return documents.restore_version(owner, source.id, source.id);
    };
    auto first = std::async(std::launch::async, restore);
    auto second = std::async(std::launch::async, restore);
    const auto a = first.get();
    const auto b = second.get();
    EXPECT_NE(a.id, b.id);
    EXPECT_NE(a.name, b.name);
    EXPECT_EQ(a.sha256, source.sha256);
    EXPECT_EQ(b.sha256, source.sha256);
    EXPECT_EQ(a.version_name, "Restored from v1");
    EXPECT_EQ(b.version_name, "Restored from v1");
    const auto lineage = documents.lineage(owner, source.id);
    ASSERT_EQ(lineage.size(), 3);
    EXPECT_EQ(lineage[0].id, source.id);
    EXPECT_EQ(lineage[0].version_number, 1);
    EXPECT_EQ(lineage[1].version_number, 2);
    EXPECT_EQ(lineage[2].version_number, 3);
    EXPECT_EQ(documents.usage(owner), 3 * source.size_bytes);
}

}  // namespace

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
