#pragma once

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <pqxx/pqxx>

namespace df {

struct Row
{
    std::unordered_map<std::string, std::string> values;
    std::unordered_set<std::string> nulls;

    std::string get(const std::string &key) const
    {
        auto it = values.find(key);
        return it == values.end() ? std::string{} : it->second;
    }
    std::string operator[](const std::string &key) const { return get(key); }
    bool is_null(const std::string &key) const
    {
        return nulls.find(key) != nulls.end();
    }
    long long as_i64(const std::string &key, long long fallback = 0) const
    {
        auto text = get(key);
        if (text.empty())
            return fallback;
        try
        {
            return std::stoll(text);
        }
        catch (...)
        {
            return fallback;
        }
    }
    bool as_bool(const std::string &key, bool fallback = false) const
    {
        auto text = get(key);
        if (text.empty())
            return fallback;
        return text == "t" || text == "true" || text == "1";
    }
};

class Db
{
  public:
    Db(std::string conninfo, int pool_size, std::string application_name);
    ~Db();

    Db(const Db &) = delete;
    Db &operator=(const Db &) = delete;

    template <typename F>
    auto run(F &&fn) -> std::invoke_result_t<F, pqxx::work &>
    {
        using R = std::invoke_result_t<F, pqxx::work &>;
        auto conn = lease();
        std::unique_ptr<pqxx::connection> owned;
        pqxx::connection *raw = conn.get();
        try
        {
            pqxx::work tx(*raw);
            if constexpr (std::is_void_v<R>)
            {
                fn(tx);
                tx.commit();
                release(std::move(conn));
            }
            else
            {
                auto result = fn(tx);
                tx.commit();
                release(std::move(conn));
                return result;
            }
        }
        catch (...)
        {
            if (raw && !raw->is_open())
            {
                try
                {
                    conn = std::make_unique<pqxx::connection>(conninfo_);
                    configure(*conn);
                }
                catch (...)
                {
                }
            }
            release(std::move(conn));
            throw;
        }
    }

    std::vector<Row> query(std::string_view sql, const pqxx::params &params = {});
    Row query_one(std::string_view sql, const pqxx::params &params = {});
    long long execute(std::string_view sql, const pqxx::params &params = {});
    bool healthy();
    int pool_size() const { return pool_size_; }

  private:
    std::unique_ptr<pqxx::connection> lease();
    void release(std::unique_ptr<pqxx::connection> conn);
    void configure(pqxx::connection &conn);
    std::unique_ptr<pqxx::connection> create();

    std::string conninfo_;
    std::string application_name_;
    int pool_size_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::vector<std::unique_ptr<pqxx::connection>> available_;
    bool shutting_down_{false};
};

}  // namespace df
