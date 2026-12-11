#include "core/db.h"

#include <chrono>
#include <stdexcept>

#include "core/util.h"

namespace df {

Db::Db(std::string conninfo, int pool_size, std::string application_name)
    : conninfo_(std::move(conninfo)), application_name_(std::move(application_name)),
      pool_size_(pool_size)
{
    if (pool_size_ < 1)
        pool_size_ = 1;
    for (int i = 0; i < pool_size_; ++i)
        available_.push_back(create());
}

Db::~Db()
{
    std::lock_guard lock(mutex_);
    shutting_down_ = true;
    available_.clear();
    cv_.notify_all();
}

std::unique_ptr<pqxx::connection> Db::create()
{
    auto conn = std::make_unique<pqxx::connection>(conninfo_);
    configure(*conn);
    return conn;
}

void Db::configure(pqxx::connection &conn)
{
    pqxx::work tx(conn);
    tx.exec("SET TIME ZONE 'UTC'");
    tx.exec("SET statement_timeout = '30s'");
    tx.exec("SET idle_in_transaction_session_timeout = '60s'");
    tx.commit();
}

std::unique_ptr<pqxx::connection> Db::lease()
{
    std::unique_lock lock(mutex_);
    cv_.wait(lock, [&] { return !available_.empty() || shutting_down_; });
    if (available_.empty())
        throw std::runtime_error("database pool is shutting down");
    auto conn = std::move(available_.back());
    available_.pop_back();
    lock.unlock();
    if (!conn->is_open())
    {
        try
        {
            conn = create();
        }
        catch (...)
        {
            release(std::move(conn));
            throw;
        }
    }
    return conn;
}

void Db::release(std::unique_ptr<pqxx::connection> conn)
{
    if (!conn)
        return;
    std::lock_guard lock(mutex_);
    if (shutting_down_ || available_.size() >= static_cast<size_t>(pool_size_))
        return;
    available_.push_back(std::move(conn));
    cv_.notify_one();
}

std::vector<Row> Db::query(std::string_view sql, const pqxx::params &params)
{
    return run([&](pqxx::work &tx) {
        pqxx::result result = tx.exec(std::string(sql), params);
        std::vector<Row> rows;
        rows.reserve(result.size());
        for (const auto &source : result)
        {
            Row row;
            for (const auto &field : source)
            {
                std::string name = field.name();
                if (field.is_null())
                    row.nulls.insert(name);
                else
                    row.values[name] = field.c_str();
            }
            rows.push_back(std::move(row));
        }
        return rows;
    });
}

Row Db::query_one(std::string_view sql, const pqxx::params &params)
{
    auto rows = query(sql, params);
    return rows.empty() ? Row{} : std::move(rows.front());
}

long long Db::execute(std::string_view sql, const pqxx::params &params)
{
    return run([&](pqxx::work &tx) {
        auto result = tx.exec(std::string(sql), params);
        return static_cast<long long>(result.affected_rows());
    });
}

bool Db::healthy()
{
    try
    {
        auto rows = query("SELECT 1 AS ok");
        return !rows.empty() && rows[0]["ok"] == "1";
    }
    catch (const std::exception &e)
    {
        return false;
    }
}

}  // namespace df
