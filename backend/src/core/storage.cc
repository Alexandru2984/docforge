#include "core/storage.h"

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <system_error>

#include <openssl/evp.h>

#include "core/util.h"

namespace fs = std::filesystem;

namespace df {
namespace {

void set_mode(const std::string &path, mode_t mode)
{
    ::chmod(path.c_str(), mode);
}

std::string sha256_of_file(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("cannot read uploaded file");
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(),
                                                              EVP_MD_CTX_free);
    if (!ctx || EVP_DigestInit_ex(ctx.get(), EVP_sha256(), nullptr) != 1)
        throw std::runtime_error("cannot initialize file hash");
    std::string buffer(64 * 1024, '\0');
    while (in)
    {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        auto count = in.gcount();
        if (count > 0 && EVP_DigestUpdate(ctx.get(), buffer.data(),
                                         static_cast<size_t>(count)) != 1)
            throw std::runtime_error("cannot hash file");
    }
    unsigned char digest[32];
    unsigned int len = 0;
    if (in.bad() || !in.eof() || EVP_DigestFinal_ex(ctx.get(), digest, &len) != 1)
        throw std::runtime_error("cannot finish file hash");
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    for (unsigned int i = 0; i < len; ++i)
    {
        out.push_back(hex[digest[i] >> 4]);
        out.push_back(hex[digest[i] & 0xF]);
    }
    return out;
}

void fsync_file(const std::string &path)
{
    int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd >= 0)
    {
        ::fsync(fd);
        ::close(fd);
    }
}

void sync_publication_path(const fs::path &path)
{
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
        throw std::system_error(errno, std::generic_category(), "open publication path");
    const int result = ::fsync(fd);
    const int error = errno;
    ::close(fd);
    if (result != 0)
        throw std::system_error(error, std::generic_category(), "sync publication path");
}

}  // namespace

Storage::PublicationLock::PublicationLock(const std::string &path, bool reconcile)
    : fd_(::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW))
{
    if (fd_ < 0)
        throw std::system_error(errno, std::generic_category(), "open publication lock");
    const int mode = reconcile ? LOCK_EX | LOCK_NB : LOCK_SH;
    int result;
    do { result = ::flock(fd_, mode); } while (result != 0 && errno == EINTR);
    if (result != 0)
    {
        const int error = errno;
        ::close(fd_);
        fd_ = -1;
        if (!reconcile || error != EWOULDBLOCK)
            throw std::system_error(error, std::generic_category(), "lock publication storage");
    }
}

Storage::PublicationLock::~PublicationLock()
{
    if (fd_ >= 0)
        ::close(fd_);
}

Storage::PublicationLock Storage::lock_publications(bool reconcile) const
{
    return PublicationLock(path_for_key("objects"), reconcile);
}

void Storage::store_publication_file(const std::string &source, const std::string &key,
                                     std::string *digest, long long *size) const
{
    if (!fs::is_regular_file(fs::symlink_status(source)))
        throw std::runtime_error("publication source is not a regular file");
    const auto bytes = fs::file_size(source);
    if (bytes > static_cast<uintmax_t>(std::numeric_limits<long long>::max()))
        throw std::runtime_error("invalid publication file size");
    const fs::path destination = path_for_key(key);
    ensure_parent(destination.string());
    // The destination is assigned once in the durable manifest. Keep any
    // incomplete cross-filesystem copy under that exact key for reconciliation.
    if (::renameat2(AT_FDCWD, source.c_str(), AT_FDCWD, destination.c_str(),
                    RENAME_NOREPLACE) != 0)
    {
        if (errno != EXDEV)
            throw std::system_error(errno, std::generic_category(), "store publication file");
        fs::copy_file(source, destination, fs::copy_options::none);
    }
    if (::chmod(destination.c_str(), 0640) != 0)
        throw std::system_error(errno, std::generic_category(), "set publication permissions");
    if (digest)
        *digest = sha256_of_file(destination.string());
    if (size)
        *size = static_cast<long long>(bytes);
    sync_publication_path(destination);
    for (auto directory = fs::path(key).parent_path(); !directory.empty();
         directory = directory.parent_path())
        sync_publication_path(path_for_key(directory.string()));
    sync_publication_path(root_);
}

void Storage::remove_publication_file(const std::string &key) const
{
    const fs::path path = path_for_key(key);
    const auto status = fs::symlink_status(path);
    if (!fs::exists(status))
        return;
    if (!fs::is_regular_file(status))
        throw std::runtime_error("refusing to reconcile a non-regular file");
    fs::remove(path);
    sync_publication_path(path.parent_path());
}

Storage::Storage(std::string root, std::string temp_root)
    : root_(std::move(root)), temp_root_(std::move(temp_root))
{
}

void Storage::initialize()
{
    std::error_code ec;
    fs::create_directories(root_ + "/objects", ec);
    fs::create_directories(root_ + "/thumbs", ec);
    fs::create_directories(temp_root_, ec);
    if (!fs::exists(root_) || !fs::exists(temp_root_))
        throw std::runtime_error("cannot create DocForge storage directories");
    set_mode(root_, 0750);
    set_mode(root_ + "/objects", 0750);
    set_mode(root_ + "/thumbs", 0750);
    set_mode(temp_root_, 0700);
}

std::string Storage::path_for_key(const std::string &key) const
{
    if (key.empty() || key.front() == '/' || key.find("..") != std::string::npos ||
        key.find('\\') != std::string::npos || key.find('\0') != std::string::npos)
        throw std::runtime_error("invalid storage key");
    for (char c : key)
    {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '/' ||
              c == '-' || c == '_' || c == '.'))
            throw std::runtime_error("invalid storage key");
    }
    return root_ + "/" + key;
}

std::string Storage::new_key(const std::string &extension) const
{
    auto id = uuid4();
    std::string ext = extension;
    if (!ext.empty() && ext.front() != '.')
        ext = "." + ext;
    return "objects/" + id.substr(0, 2) + "/" + id.substr(2, 2) + "/" + id + ext;
}

void Storage::ensure_parent(const std::string &path) const
{
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    if (ec)
        throw std::runtime_error("cannot create storage directory");
}

std::string Storage::import_file(const std::string &source_path,
                                 std::string *sha256, long long *size_bytes,
                                 const std::string &extension)
{
    std::string ext = extension;
    if (ext.empty())
        ext = fs::path(source_path).extension().string();
    auto key = new_key(ext);
    auto destination = path_for_key(key);
    ensure_parent(destination);

    auto digest = sha256_of_file(source_path);
    std::error_code ec;
    auto size = fs::file_size(source_path, ec);
    if (ec)
        throw std::runtime_error("cannot stat uploaded file");

    fs::rename(source_path, destination, ec);
    if (ec)
    {
        ec.clear();
        fs::copy_file(source_path, destination,
                      fs::copy_options::overwrite_existing, ec);
        if (ec)
            throw std::runtime_error("cannot store uploaded file");
        fs::remove(source_path, ec);
    }
    set_mode(destination, 0640);
    fsync_file(destination);
    if (sha256)
        *sha256 = digest;
    if (size_bytes)
        *size_bytes = static_cast<long long>(size);
    return key;
}

void Storage::write_bytes(const std::string &key, const std::string &data)
{
    auto path = path_for_key(key);
    ensure_parent(path);
    auto temp = path + ".tmp-" + uuid4().substr(0, 8);
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out)
            throw std::runtime_error("cannot write storage file");
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out.flush();
    }
    set_mode(temp, 0640);
    fsync_file(temp);
    std::error_code ec;
    fs::rename(temp, path, ec);
    if (ec)
    {
        fs::remove(temp, ec);
        throw std::runtime_error("cannot commit storage file");
    }
}

void Storage::remove_key(const std::string &key)
{
    if (key.empty())
        return;
    std::error_code ec;
    const fs::path path = path_for_key(key);
    fs::remove(path, ec);
    if (!ec && key.starts_with("objects/job-output/"))
        fs::remove(path.parent_path(), ec);
}

bool Storage::exists(const std::string &key) const
{
    if (key.empty())
        return false;
    std::error_code ec;
    return fs::exists(path_for_key(key), ec);
}

std::string Storage::thumb_key(const std::string &document_id) const
{
    return "thumbs/" + document_id + ".png";
}

std::string Storage::create_job_dir() const
{
    auto dir = temp_root_ + "/jobs/" + uuid4();
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec)
        throw std::runtime_error("cannot create job directory");
    set_mode(dir, 0700);
    return dir;
}

void Storage::remove_tree(const std::string &path) const
{
    if (path.find(temp_root_) != 0)
        return;
    std::error_code ec;
    fs::remove_all(path, ec);
}

void Storage::cleanup_job_dirs(int older_than_hours) const
{
    auto jobs = temp_root_ + "/jobs";
    std::error_code ec;
    if (!fs::exists(jobs, ec))
        return;
    for (const auto &entry : fs::directory_iterator(jobs, ec))
    {
        if (ec)
            break;
        std::error_code time_ec;
        auto modified = fs::last_write_time(entry.path(), time_ec);
        if (time_ec)
            continue;
        auto age = fs::file_time_type::clock::now() - modified;
        if (age > std::chrono::hours(std::max(1, older_than_hours)))
            fs::remove_all(entry.path(), time_ec);
    }
}

}  // namespace df
