#include "api/state.h"

namespace df {

AppState::AppState()
    : config(Config::load()),
      storage(config.storage_root, config.temp_root),
      db(config.db_conninfo("docforge-api"), config.api_db_connections,
         "docforge-api"),
      settings(db),
      auth(config, db, settings),
      mailer(config, db),
      documents(db, storage, settings),
      drafts(db),
      workflows(db),
      jobs(config, db, settings)
{
    config.validate(false);
    storage.initialize();
}

}  // namespace df
