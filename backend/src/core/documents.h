#pragma once

#include <optional>
#include <string>
#include <vector>

#include <json/json.h>

#include "core/db.h"
#include "core/settings.h"
#include "core/storage.h"

namespace df {

struct Document
{
    std::string id;
    std::string owner_id;
    std::string folder_id;
    std::string name;
    std::string mime;
    long long size_bytes{0};
    std::string sha256;
    std::string storage_key;
    std::string kind{"original"};
    std::string parent_id;
    std::string source_job_id;
    std::string version_group_id;
    int version_number{1};
    std::string version_name;
    std::string version_note;
    std::string version_operation;
    std::string trashed_at;
    int page_count{0};
    std::string status{"processing"};
    std::string error;
    std::string analysis_json{"{}"};
    std::string thumb_key;
    bool is_favorite{false};
    std::string tags_json{"[]"};
    bool temporary{false};
    std::string expires_at;
    std::string created_at;
    std::string updated_at;
};

struct DocumentList
{
    std::vector<Document> items;
    long long total{0};
};

class Documents
{
  public:
    Documents(Db &db, Storage &storage, Settings &settings);

    Document create_from_upload(const std::string &owner_id,
                                const std::string &temp_path,
                                const std::string &original_name,
                                bool temporary,
                                const std::string &parent_id = {},
                                const std::string &kind = "original");

    Document create_output(const std::string &owner_id,
                           const std::string &temp_path,
                           const std::string &name, const std::string &mime,
                           const std::string &parent_id, bool temporary,
                           const std::string &source_job_id = {},
                           const std::string &version_operation = {},
                           const std::string &source_job_lease = {},
                           const std::string &folder_id = {});

    Document get(const std::string &owner_id, const std::string &id) const;
    Document get_any(const std::string &id) const;
    std::vector<Document> lineage(const std::string &owner_id,
                                  const std::string &id,
                                  int limit = 200) const;
    DocumentList list(const std::string &owner_id, const std::string &query,
                      const std::string &folder, const std::string &tag,
                      bool favorite, const std::string &sort, int limit,
                      int offset,
                      const std::string &status = {},
                      bool trash = false) const;

    void update_metadata(const std::string &owner_id, const std::string &id,
                         const std::optional<std::string> &name,
                         const std::optional<std::string> &folder_id,
                         std::optional<bool> favorite,
                         const std::optional<Json::Value> &tags,
                         const std::optional<std::string> &version_name =
                             std::nullopt,
                         const std::optional<std::string> &version_note =
                             std::nullopt);

    void set_analysis(const std::string &id, const std::string &analysis_json,
                      int page_count, const std::string &thumb_key,
                      const std::string &status, const std::string &error);
    void mark_error(const std::string &id, const std::string &message);

    Document restore_version(const std::string &owner_id,
                             const std::string &current_id,
                             const std::string &version_id);
    Document duplicate_version(const std::string &owner_id,
                               const std::string &version_id);
    void remove(const std::string &owner_id, const std::string &id);
    void trash(const std::string &owner_id, const std::string &id);
    void restore(const std::string &owner_id, const std::string &id);
    void purge(const std::string &owner_id, const std::string &id);
    void empty_trash(const std::string &owner_id, int limit = 500);
    void purge_by_source_job(const std::string &owner_id,
                             const std::string &job_id, const std::string &lease_id);
    void cleanup_expired(int limit = 200);

    long long usage(const std::string &owner_id) const;
    long long count(const std::string &owner_id) const;

    Json::Value to_json(const Document &doc, bool include_analysis = true) const;
    static std::vector<std::string> normalize_tags(const Json::Value &tags);

  private:
    Document insert_checked(const std::string &owner_id,
                            const std::string &temp_path,
                            const std::string &name, const std::string &mime,
                            const std::string &parent_id, bool temporary,
                            const std::string &kind, bool validate_upload,
                            const std::string &source_job_id = {},
                            const std::string &version_operation = {},
                            const std::string &source_job_lease = {},
                            const std::string &folder_id = {});
    void remove_row_and_files(const Document &doc);
    std::string unique_name(const std::string &owner_id,
                            const std::string &name) const;

    Db &db_;
    Storage &storage_;
    Settings &settings_;
};

}  // namespace df
