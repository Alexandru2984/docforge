#include <gtest/gtest.h>

#include <filesystem>
#include <cstdlib>
#include <fstream>

#include "core/util.h"
#include "core/zip.h"

using namespace df;

TEST(PageSelection, ParsesRangesAndReversedOrder)
{
    EXPECT_EQ(parse_page_selection("1-3,7", 10),
              (std::vector<int>{1, 2, 3, 7}));
    EXPECT_EQ(parse_page_selection("2-z", 4),
              (std::vector<int>{2, 3, 4}));
    EXPECT_EQ(parse_page_selection("3,1,2", 3),
              (std::vector<int>{3, 1, 2}));
    EXPECT_THROW(parse_page_selection("0-2", 10), ApiError);
    EXPECT_THROW(parse_page_selection("4-2", 10), ApiError);
    EXPECT_THROW(parse_page_selection("99", 10), ApiError);
}

TEST(FileNames, SanitizesDangerousNames)
{
    EXPECT_EQ(sanitize_filename("../../etc/passwd"), "etcpasswd");
    EXPECT_EQ(sanitize_filename("report\x01.pdf"), "report.pdf");
    EXPECT_EQ(sanitize_filename(""), "document");
    auto romanian = sanitize_filename("raport-școlar.pdf");
    EXPECT_EQ(romanian, "raport-școlar.pdf");
}

TEST(Crypto, Base64AndAesRoundTrip)
{
    auto raw = random_bytes(32);
    auto encoded = base64_encode(raw);
    auto decoded = base64_decode(encoded);
    ASSERT_TRUE(decoded.has_value());
    EXPECT_EQ(*decoded, raw);

    std::string key(32, 'k');
    auto sealed = aes_gcm_encrypt(key, "secret-value", "aad");
    auto opened = aes_gcm_decrypt(key, sealed, "aad");
    ASSERT_TRUE(opened.has_value());
    EXPECT_EQ(*opened, "secret-value");
    EXPECT_FALSE(aes_gcm_decrypt(key, sealed, "other").has_value());
}

TEST(Crypto, UuidAndHashes)
{
    auto id = uuid4();
    EXPECT_TRUE(is_uuid(id));
    EXPECT_EQ(sha256_hex("abc").size(), 64u);
    EXPECT_NE(sha256_hex("abc"), sha256_hex("abd"));
}

TEST(FileType, DetectsPdfPngAndText)
{
    auto dir = std::filesystem::temp_directory_path() / ("docforge-test-" + uuid4());
    std::filesystem::create_directories(dir);

    auto pdf = dir / "x.bin";
    {
        std::ofstream out(pdf, std::ios::binary);
        out << "%PDF-1.7\n1 0 obj\n<<>>\nendobj\n";
    }
    auto pdf_info = sniff_file(pdf.string(), "x.bin");
    EXPECT_TRUE(pdf_info.allowed);
    EXPECT_EQ(pdf_info.mime, "application/pdf");

    auto png = dir / "x.png";
    {
        std::ofstream out(png, std::ios::binary);
        const unsigned char header[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A,
                                        '\n', 0, 0, 0, 0x0D, 'I', 'H', 'D',
                                        'R'};
        out.write(reinterpret_cast<const char *>(header), sizeof(header));
        out << std::string(20, '\0');
    }
    auto png_info = sniff_file(png.string(), "x.png");
    EXPECT_TRUE(png_info.allowed);
    EXPECT_EQ(png_info.mime, "image/png");

    auto text = dir / "x.txt";
    {
        std::ofstream out(text);
        out << "hello world\n";
    }
    auto text_info = sniff_file(text.string(), "x.txt");
    EXPECT_TRUE(text_info.allowed);
    EXPECT_EQ(text_info.mime, "text/plain");
    std::filesystem::remove_all(dir);
}

TEST(Timestamps, ParsesPostgresTimestamp)
{
    auto iso = sql_timestamp_to_iso("2026-12-09 15:00:00.123+00");
    EXPECT_EQ(iso, "2026-12-09T15:00:00Z");
    EXPECT_GT(epoch_from_sql("2026-12-09 15:00:00+00"), 0);
}

TEST(Zip, CreatesReadableArchive)
{
    auto dir = std::filesystem::temp_directory_path() / ("docforge-zip-" + uuid4());
    std::filesystem::create_directories(dir);
    auto first = dir / "a.txt";
    auto second = dir / "b.txt";
    {
        std::ofstream out(first);
        out << "first";
    }
    {
        std::ofstream out(second);
        out << "second";
    }
    auto archive = dir / "bundle.zip";
    create_zip(archive.string(),
               {{"a.txt", first.string()}, {"b.txt", second.string()}});
    std::string command = "unzip -t '" + archive.string() + "' >/dev/null 2>&1";
    EXPECT_EQ(std::system(command.c_str()), 0);
    std::filesystem::remove_all(dir);
}
