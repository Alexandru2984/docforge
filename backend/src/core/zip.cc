#include "core/zip.h"
#include "core/util.h"

#include <sys/stat.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace df {
namespace {

uint32_t crc32_update(uint32_t crc, const unsigned char *data, size_t size)
{
    static const auto table = [] {
        std::array<uint32_t, 256> values{};
        for (uint32_t i = 0; i < 256; ++i)
        {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            values[i] = c;
        }
        return values;
    }();
    crc = crc ^ 0xFFFFFFFFu;
    for (size_t i = 0; i < size; ++i)
        crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

void write16(std::ofstream &out, uint16_t value)
{
    char bytes[2] = {static_cast<char>(value & 0xFF),
                     static_cast<char>((value >> 8) & 0xFF)};
    out.write(bytes, 2);
}

void write32(std::ofstream &out, uint32_t value)
{
    char bytes[4] = {static_cast<char>(value & 0xFF),
                     static_cast<char>((value >> 8) & 0xFF),
                     static_cast<char>((value >> 16) & 0xFF),
                     static_cast<char>((value >> 24) & 0xFF)};
    out.write(bytes, 4);
}

}  // namespace

void create_zip(const std::string &output,
                const std::vector<ZipEntry> &entries)
{
    if (entries.size() > 65000)
        throw std::runtime_error("too many zip entries");
    std::ofstream out(output, std::ios::binary | std::ios::trunc);
    if (!out)
        throw std::runtime_error("cannot create zip archive");

    struct Central
    {
        std::string name;
        uint32_t crc;
        uint32_t size;
        uint32_t offset;
    };
    std::vector<Central> central;

    for (const auto &entry : entries)
    {
        std::error_code ec;
        auto size = std::filesystem::file_size(entry.path, ec);
        if (ec || size > 0xFFFFFFFFull)
            throw std::runtime_error("zip entry is too large or missing");
        std::ifstream in(entry.path, std::ios::binary);
        if (!in)
            throw std::runtime_error("cannot read zip entry");

        uint32_t crc = 0;
        std::string buffer(64 * 1024, '\0');
        while (in)
        {
            in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
            auto count = in.gcount();
            if (count > 0)
                crc = crc32_update(crc, reinterpret_cast<const unsigned char *>(
                                            buffer.data()),
                                   static_cast<size_t>(count));
        }
        in.clear();
        in.seekg(0);

        auto pos = out.tellp();
        if (pos < 0 || static_cast<uint64_t>(pos) > 0xFFFFFFFFull - size - 1024)
            throw std::runtime_error("zip archive exceeds 4 GiB limit");
        auto offset = static_cast<uint32_t>(pos);
        auto name = sanitize_filename(entry.name);
        if (name.size() > 60000)
            name.resize(60000);
        write32(out, 0x04034b50);
        write16(out, 20);
        write16(out, 0x0800);  // UTF-8 names
        write16(out, 0);       // stored
        write16(out, 0);
        write16(out, 0);
        write32(out, crc);
        write32(out, static_cast<uint32_t>(size));
        write32(out, static_cast<uint32_t>(size));
        write16(out, static_cast<uint16_t>(name.size()));
        write16(out, 0);
        out.write(name.data(), static_cast<std::streamsize>(name.size()));
        while (in)
        {
            in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
            auto count = in.gcount();
            if (count > 0)
                out.write(buffer.data(), count);
        }
        if (!out)
            throw std::runtime_error("failed writing zip archive");
        central.push_back({name, crc, static_cast<uint32_t>(size), offset});
    }

    auto central_start = static_cast<uint32_t>(out.tellp());
    for (const auto &entry : central)
    {
        write32(out, 0x02014b50);
        write16(out, 20);
        write16(out, 20);
        write16(out, 0x0800);
        write16(out, 0);
        write16(out, 0);
        write16(out, 0);
        write32(out, entry.crc);
        write32(out, entry.size);
        write32(out, entry.size);
        write16(out, static_cast<uint16_t>(entry.name.size()));
        write16(out, 0);
        write16(out, 0);
        write16(out, 0);
        write16(out, 0);
        write32(out, 0);
        write32(out, entry.offset);
        out.write(entry.name.data(),
                  static_cast<std::streamsize>(entry.name.size()));
    }
    auto central_end = static_cast<uint32_t>(out.tellp());
    write32(out, 0x06054b50);
    write16(out, 0);
    write16(out, 0);
    write16(out, static_cast<uint16_t>(central.size()));
    write16(out, static_cast<uint16_t>(central.size()));
    write32(out, central_end - central_start);
    write32(out, central_start);
    write16(out, 0);
    out.flush();
    if (!out)
        throw std::runtime_error("failed finishing zip archive");
    ::chmod(output.c_str(), 0600);
}

}  // namespace df
