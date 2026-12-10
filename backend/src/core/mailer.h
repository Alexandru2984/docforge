#pragma once

#include <string>

#include <json/json.h>

#include "core/config.h"
#include "core/db.h"

namespace df {

class Mailer
{
  public:
    Mailer(const Config &config, Db &db);

    bool configured() const { return !config_.resend_api_key.empty(); }
    void enqueue(const std::string &recipient, const std::string &subject,
                 const std::string &body);
    void process_pending(int max_emails = 10);
    Json::Value status() const;

  private:
    void send_async(long long id, const std::string &recipient,
                    const std::string &subject, const std::string &body);

    const Config &config_;
    Db &db_;
};

}  // namespace df
