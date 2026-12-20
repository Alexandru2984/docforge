#include <gtest/gtest.h>

#include <filesystem>
#include <cstdlib>
#include <fstream>

#include "api/rate_limiter.h"
#include "core/otp.h"
#include "core/page_plan.h"
#include "core/workflow_spec.h"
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

TEST(FileType, DetectsPdfPngTextAndRtf)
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
    auto rtf = dir / "fixture.rtf";
    std::ofstream(rtf) << R"({\rtf1\ansi RTF conversion text.})";
    auto rtf_info = sniff_file(rtf.string(), "fixture.rtf");
    EXPECT_TRUE(rtf_info.allowed);
    EXPECT_EQ(rtf_info.mime, "application/rtf");
    EXPECT_EQ(extension_for_mime(rtf_info.mime), ".rtf");
    EXPECT_EQ(extension_for_mime("application/msword"), ".doc");
    EXPECT_EQ(extension_for_mime("application/vnd.ms-excel"), ".xls");
    EXPECT_EQ(extension_for_mime("application/vnd.ms-powerpoint"), ".ppt");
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

TEST(PagePlan, AcceptsOrderingDuplicatesBlanksAndCrop)
{
    Json::Value pages(Json::arrayValue);
    Json::Value first(Json::objectValue);
    first["source"] = 3;
    first["rotate"] = -90;
    first["crop_mm"] = 5.5;
    pages.append(first);
    Json::Value blank(Json::objectValue);
    blank["blank"] = true;
    pages.append(blank);
    Json::Value duplicate(Json::objectValue);
    duplicate["source"] = 3;
    pages.append(duplicate);

    auto plan = parse_page_plan(pages, {4});
    ASSERT_EQ(plan.size(), 3u);
    EXPECT_EQ(plan[0].source, 3);
    EXPECT_EQ(plan[0].rotate, 270);
    EXPECT_DOUBLE_EQ(plan[0].crop_left_mm, 5.5);
    EXPECT_DOUBLE_EQ(plan[0].crop_top_mm, 5.5);
    EXPECT_TRUE(plan[1].blank);
    EXPECT_EQ(plan[2].source, 3);
}

TEST(PagePlan, RejectsInvalidPlans)
{
    Json::Value empty(Json::arrayValue);
    EXPECT_THROW(parse_page_plan(empty, {4}), ApiError);

    Json::Value out_of_range(Json::arrayValue);
    Json::Value page(Json::objectValue);
    page["source"] = 9;
    out_of_range.append(page);
    EXPECT_THROW(parse_page_plan(out_of_range, {4}), ApiError);

    Json::Value bad_rotation(Json::arrayValue);
    Json::Value rotated(Json::objectValue);
    rotated["source"] = 1;
    rotated["rotate"] = 45;
    bad_rotation.append(rotated);
    EXPECT_THROW(parse_page_plan(bad_rotation, {4}), ApiError);

    Json::Value blank_with_source(Json::arrayValue);
    Json::Value blank(Json::objectValue);
    blank["blank"] = true;
    blank["source"] = 1;
    blank_with_source.append(blank);
    EXPECT_THROW(parse_page_plan(blank_with_source, {4}), ApiError);

    Json::Value crop(Json::arrayValue);
    Json::Value cropped(Json::objectValue);
    cropped["source"] = 1;
    cropped["crop_mm"] = 500;
    crop.append(cropped);
    EXPECT_THROW(parse_page_plan(crop, {4}), ApiError);
}

TEST(WorkflowSpec, SimulatesEachAndCombinedSteps)
{
    Json::Value steps(Json::arrayValue);
    Json::Value ocr(Json::objectValue);
    ocr["kind"] = "ocr";
    ocr["mode"] = "each";
    Json::Value ocrParams(Json::objectValue);
    ocrParams["language"] = "ron+eng";
    ocr["params"] = ocrParams;
    steps.append(ocr);
    Json::Value merge(Json::objectValue);
    merge["kind"] = "merge";
    merge["mode"] = "combined";
    steps.append(merge);
    Json::Value numbers(Json::objectValue);
    numbers["kind"] = "page_numbers";
    numbers["mode"] = "each";
    steps.append(numbers);

    auto plan = parse_workflow(steps, 3);
    ASSERT_EQ(plan.steps.size(), 3u);
    EXPECT_EQ(plan.steps[0].mode, "each");
    EXPECT_EQ(plan.steps[1].mode, "combined");
    EXPECT_EQ(plan.operations, 5);
}

TEST(WorkflowSpec, RejectsUnsafeOrIncompatibleSteps)
{
    auto one = [](const std::string &kind, const std::string &mode) {
        Json::Value steps(Json::arrayValue);
        Json::Value step(Json::objectValue);
        step["kind"] = kind;
        step["mode"] = mode;
        steps.append(step);
        return steps;
    };
    EXPECT_THROW(parse_workflow(one("shell", "each"), 2), ApiError);
    EXPECT_THROW(parse_workflow(one("merge", "each"), 2), ApiError);
    EXPECT_THROW(parse_workflow(one("ocr", "combined"), 2), ApiError);
    EXPECT_THROW(parse_workflow(one("merge", "combined"), 1), ApiError);

    Json::Value steps(Json::arrayValue);
    Json::Value first(Json::objectValue);
    first["kind"] = "office_to_pdf";
    steps.append(first);
    Json::Value second(Json::objectValue);
    second["kind"] = "office_to_pdf";
    steps.append(second);
    EXPECT_THROW(parse_workflow(steps, 1), ApiError);

    Json::Value secret(Json::arrayValue);
    Json::Value fill(Json::objectValue);
    fill["kind"] = "fill_forms";
    Json::Value params(Json::objectValue);
    params["password"] = "secret";
    fill["params"] = params;
    secret.append(fill);
    EXPECT_THROW(parse_workflow(secret, 1), ApiError);
}

TEST(PagePlan, SupportsMultipleSourcesCustomBlanksAndSideMargins)
{
    Json::Value pages(Json::arrayValue);
    Json::Value first(Json::objectValue);
    first["input"] = 2;
    first["source"] = 3;
    first["crop_left_mm"] = 4;
    first["crop_right_mm"] = 6;
    pages.append(first);
    Json::Value blank(Json::objectValue);
    blank["blank"] = true;
    blank["width_mm"] = 100;
    blank["height_mm"] = 150;
    pages.append(blank);
    Json::Value third(Json::objectValue);
    third["source"] = 1;
    pages.append(third);

    auto plan = parse_page_plan(pages, {4, 5});
    ASSERT_EQ(plan.size(), 3u);
    EXPECT_EQ(plan[0].input, 2);
    EXPECT_EQ(plan[0].source, 3);
    EXPECT_DOUBLE_EQ(plan[0].crop_left_mm, 4);
    EXPECT_DOUBLE_EQ(plan[0].crop_right_mm, 6);
    EXPECT_DOUBLE_EQ(plan[1].blank_width_mm, 100);
    EXPECT_EQ(plan[2].input, 1);
    EXPECT_THROW(parse_page_plan(pages, {2, 2}), ApiError);
}

TEST(Totp, MatchesRfc6238VectorsAndReportsStep)
{
    // RFC 6238 appendix B, SHA-1 seed "12345678901234567890", truncated to
    // six digits.
    const std::string secret = base32_encode("12345678901234567890");
    EXPECT_EQ(secret, "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ");
    EXPECT_EQ(totp_match_step(secret, "287082", 59), std::optional<long long>(1));
    EXPECT_EQ(totp_match_step(secret, "081804", 1111111109),
              std::optional<long long>(1111111109 / 30));
    EXPECT_EQ(totp_match_step(secret, "005924", 1234567890),
              std::optional<long long>(1234567890 / 30));
    // The previous and next steps are accepted and identified exactly.
    EXPECT_EQ(totp_match_step(secret, "005924", 1234567890 + 30),
              std::optional<long long>(1234567890 / 30));
    EXPECT_EQ(totp_match_step(secret, "005924", 1234567890 - 30),
              std::optional<long long>(1234567890 / 30));
    EXPECT_FALSE(totp_match_step(secret, "005924", 1234567890 + 90));
    EXPECT_EQ(totp_match_step(secret, " 005 924 ", 1234567890),
              std::optional<long long>(1234567890 / 30));
}

TEST(Totp, RejectsMalformedCodesAndSecrets)
{
    const std::string secret = base32_encode("12345678901234567890");
    EXPECT_FALSE(totp_match_step(secret, "", 59));
    EXPECT_FALSE(totp_match_step(secret, "28708", 59));
    EXPECT_FALSE(totp_match_step(secret, "2870821", 59));
    EXPECT_FALSE(totp_match_step(secret, "28708a", 59));
    EXPECT_FALSE(totp_match_step("not base32!", "287082", 59));
    EXPECT_FALSE(totp_match_step("", "287082", 59));
}

TEST(Base32, RoundTripsEveryLength)
{
    std::string data;
    for (int length = 0; length <= 40; ++length)
    {
        auto encoded = base32_encode(data);
        auto decoded = base32_decode(encoded);
        ASSERT_TRUE(decoded.has_value()) << length;
        EXPECT_EQ(*decoded, data) << length;
        data.push_back(static_cast<char>(0xFF - length * 7));
    }
    EXPECT_EQ(base32_decode("mzxw6ytb"), std::optional<std::string>("fooba"));
    EXPECT_FALSE(base32_decode("MZXW6YT1").has_value());
}

TEST(RecoveryCodes, NormalizesGroupedCodes)
{
    EXPECT_EQ(normalize_recovery_code("ABCDE-FGH27"), "abcdefgh27");
    EXPECT_EQ(normalize_recovery_code(" abcde fgh27 "), "abcdefgh27");
    EXPECT_EQ(normalize_recovery_code("abcdefgh27"), "abcdefgh27");
    EXPECT_EQ(normalize_recovery_code("abcde-fgh2"), "");
    EXPECT_EQ(normalize_recovery_code("abcde-fgh271"), "");
    EXPECT_EQ(normalize_recovery_code("abcde-fgh18"), "");
    EXPECT_EQ(normalize_recovery_code("123456"), "");
    EXPECT_EQ(normalize_recovery_code(""), "");
}

TEST(RateLimiter, EnforcesSlidingWindowPerKey)
{
    RateLimiter limiter;
    auto t0 = RateLimiter::Clock::time_point{} + std::chrono::hours(1);
    EXPECT_TRUE(limiter.allow_at("a", 2, 60, t0));
    EXPECT_TRUE(limiter.allow_at("a", 2, 60, t0 + std::chrono::seconds(1)));
    EXPECT_FALSE(limiter.allow_at("a", 2, 60, t0 + std::chrono::seconds(2)));
    EXPECT_TRUE(limiter.allow_at("b", 2, 60, t0 + std::chrono::seconds(2)));
    EXPECT_TRUE(limiter.allow_at("a", 2, 60, t0 + std::chrono::seconds(60)));
}

TEST(RateLimiter, BoundsMemoryAndKeepsActiveKeys)
{
    RateLimiter limiter;
    auto t0 = RateLimiter::Clock::time_point{} + std::chrono::hours(1);
    // The target key is exhausted first and then kept active.
    EXPECT_TRUE(limiter.allow_at("target", 1, 3600, t0));
    for (size_t i = 0; i < RateLimiter::kMaxKeys + 100; ++i)
    {
        auto now = t0 + std::chrono::milliseconds(i + 1);
        limiter.allow_at("noise-" + std::to_string(i), 5, 3600, now);
        if (i % 1000 == 0)
        {
            EXPECT_FALSE(limiter.allow_at("target", 1, 3600, now));
        }
    }
    EXPECT_LE(limiter.size(), RateLimiter::kMaxKeys);
    EXPECT_FALSE(limiter.allow_at("target", 1, 3600,
                                  t0 + std::chrono::seconds(120)));
    // Expired buckets are removed by their own window at the next sweep, and
    // sweeps are amortized instead of running on every request.
    RateLimiter short_lived;
    for (size_t i = 0; i <= RateLimiter::kCleanupThreshold; ++i)
        short_lived.allow_at("k" + std::to_string(i), 5, 1, t0);
    auto later = t0 + std::chrono::seconds(5);
    for (size_t i = 0; i <= RateLimiter::kCleanupThreshold / 4; ++i)
        short_lived.allow_at("late" + std::to_string(i), 5, 1, later);
    EXPECT_LE(short_lived.size(), RateLimiter::kCleanupThreshold / 4 + 1);
}

TEST(SecurityHelpers, StripsBidiAndValidatesLabelsColorsAndDataUrls)
{
    EXPECT_EQ(sanitize_filename("invoice" "\xe2\x80\xae" "fdp.exe"), "invoicefdp.exe");
    EXPECT_EQ(sanitize_filename("a;b.pdf"), "ab.pdf");
    EXPECT_EQ(sanitize_label("Ștefan: Proiect Q4\xe2\x80\xae\x01"), "Ștefan: Proiect Q4");
    EXPECT_EQ(escape_like("50%_\\x"), "50\\%\\_\\\\x");
    EXPECT_TRUE(is_valid_utf8("Română ăâîșț"));
    EXPECT_FALSE(is_valid_utf8(std::string("\xC0\xAF", 2)));
    EXPECT_FALSE(is_valid_utf8(std::string("\xED\xA0\x80", 3)));
    EXPECT_EQ(sanitize_utf8("ok\xFF!"), "ok\xEF\xBF\xBD!");
    EXPECT_TRUE(is_safe_image_data_url("data:image/png;base64,iVBORw0KGgo="));
    EXPECT_FALSE(is_safe_image_data_url("data:image/svg+xml;base64,PHN2Zz4="));
    EXPECT_FALSE(is_safe_image_data_url("https://evil.example/pixel.png"));
    EXPECT_EQ(safe_hex_color("#ff00aa", "#000000"), "#ff00aa");
    EXPECT_EQ(safe_hex_color("red", "#000000"), "#000000");
    EXPECT_THROW(parse_page_selection("1abc", 10), ApiError);
    EXPECT_THROW(parse_page_selection("99999999999", 10), ApiError);
}

TEST(Zip, SanitizesEntryNames)
{
    auto dir = std::filesystem::temp_directory_path() / ("docforge-zip-sec-" + uuid4());
    std::filesystem::create_directories(dir);
    auto file = dir / "a.txt";
    {
        std::ofstream out(file);
        out << "ok";
    }
    auto archive = dir / "safe.zip";
    create_zip(archive.string(), {{"../../etc/passwd", file.string()}});
    std::string command = "unzip -Z1 '" + archive.string() + "'";
    FILE *pipe = ::popen(command.c_str(), "r");
    ASSERT_NE(pipe, nullptr);
    char buf[256] = {};
    std::string listing;
    while (std::fgets(buf, sizeof(buf), pipe))
        listing += buf;
    ::pclose(pipe);
    EXPECT_EQ(listing, "etcpasswd\n");
    std::filesystem::remove_all(dir);
}

TEST(ImageDimensions, ParsesTiffAndRejectsOverflowPng)
{
    auto dir = std::filesystem::temp_directory_path() / ("docforge-img-" + uuid4());
    std::filesystem::create_directories(dir);
    auto png = dir / "overflow.png";
    {
        std::ofstream out(png, std::ios::binary);
        const unsigned char bytes[] = {
            0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n',
            0, 0, 0, 13, 'I', 'H', 'D', 'R',
            0x80, 0, 0, 1, 0, 0, 0, 10, 8, 2, 0, 0, 0
        };
        out.write(reinterpret_cast<const char *>(bytes), sizeof(bytes));
    }
    EXPECT_FALSE(image_dimensions(png.string()).has_value());

    auto tiff = dir / "sample.tiff";
    {
        std::ofstream out(tiff, std::ios::binary);
        const unsigned char bytes[] = {
            'I', 'I', 42, 0, 8, 0, 0, 0,
            2, 0,
            0x00, 0x01, 3, 0, 1, 0, 0, 0, 0x40, 0x01, 0, 0,
            0x01, 0x01, 3, 0, 1, 0, 0, 0, 0xE0, 0x01, 0, 0,
        };
        out.write(reinterpret_cast<const char *>(bytes), sizeof(bytes));
    }
    auto dims = image_dimensions(tiff.string());
    ASSERT_TRUE(dims.has_value());
    EXPECT_EQ(dims->first, 320);
    EXPECT_EQ(dims->second, 480);
    std::filesystem::remove_all(dir);
}
