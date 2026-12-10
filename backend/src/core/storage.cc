#include "core/storage.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>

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
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
    std::string buffer(64 * 1024, '\0');
    while (in)
    {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        auto count = in.gcount();
        if (count > 0)
            EVP_DigestUpdate(ctx, buffer.data(), static_cast<size_t>(count));
    }
    unsigned char digest[32];
    unsigned int len = 0;
    EVP_DigestFinal_ex(ctx, digest, &len);
    EVP_MD_CTX_free(ctx);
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

}  // namespace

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
    fs::remove(path_for_key(key), ec);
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
