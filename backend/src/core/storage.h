#pragma once

#include <string>

namespace df {

class Storage
{
  public:
    class PublicationLock
    {
      public:
        PublicationLock(const std::string &path, bool reconcile);
        ~PublicationLock();
        PublicationLock(const PublicationLock &) = delete;
        PublicationLock &operator=(const PublicationLock &) = delete;
        explicit operator bool() const { return fd_ >= 0; }

      private:
        int fd_;
    };

    Storage(std::string root, std::string temp_root);

    void initialize();
    std::string path_for_key(const std::string &key) const;
    std::string import_file(const std::string &source_path, std::string *sha256,
                            long long *size_bytes,
                            const std::string &extension = {});
    void write_bytes(const std::string &key, const std::string &data);
    void remove_key(const std::string &key);
    bool exists(const std::string &key) const;
    PublicationLock lock_publications(bool reconcile = false) const;
    void store_publication_file(const std::string &source, const std::string &key,
                                std::string *digest, long long *size) const;
    void remove_publication_file(const std::string &key) const;

    std::string new_key(const std::string &extension) const;
    std::string thumb_key(const std::string &document_id) const;
    std::string create_job_dir() const;
    void remove_tree(const std::string &path) const;
    void cleanup_job_dirs(int older_than_hours) const;

    const std::string &root() const { return root_; }
    const std::string &temp_root() const { return temp_root_; }

  private:
    void ensure_parent(const std::string &path) const;
    std::string root_;
    std::string temp_root_;
};

}  // namespace df
