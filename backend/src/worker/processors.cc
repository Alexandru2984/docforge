#include "worker/processors.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sys/stat.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include <drogon/drogon.h>

#include "core/json.h"
#include "core/page_plan.h"
#include "core/workflow_spec.h"
#include "core/util.h"

namespace fs = std::filesystem;

namespace df {
namespace {

constexpr int kMaxOutputs = 100;

std::string read_file_limited(const std::string &path, size_t limit)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return {};
    std::string data(limit, '\0');
    in.read(data.data(), static_cast<std::streamsize>(limit));
    data.resize(static_cast<size_t>(in.gcount()));
    return data;
}

void copy_file(const std::string &from, const std::string &to)
{
    std::error_code ec;
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    if (ec)
        throw ApiError(500, "copy_failed", "Could not prepare output file");
}

std::string range_spec(const std::vector<int> &pages)
{
    if (pages.empty())
        throw ApiError(400, "invalid_pages", "No pages selected");
    std::string out;
    size_t i = 0;
    while (i < pages.size())
    {
        size_t j = i;
        while (j + 1 < pages.size() && pages[j + 1] == pages[j] + 1)
            ++j;
        if (!out.empty())
            out += ",";
        out += std::to_string(pages[i]);
        if (j > i)
            out += "-" + std::to_string(pages[j]);
        i = j + 1;
    }
    return out;
}

std::string complement_spec(int page_count, const std::vector<int> &remove)
{
    std::set<int> removed(remove.begin(), remove.end());
    std::vector<int> kept;
    for (int page = 1; page <= page_count; ++page)
        if (!removed.count(page))
            kept.push_back(page);
    if (kept.empty())
        throw ApiError(400, "all_pages_removed",
                       "The operation would remove every page");
    return range_spec(kept);
}

std::string stem_of(std::string name)
{
    auto dot = name.find_last_of('.');
    if (dot != std::string::npos && dot > 0)
        name.resize(dot);
    auto clean = sanitize_filename(name);
    return clean.empty() ? "document" : clean;
}

std::string parse_pdfinfo_pages(const std::string &text)
{
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line))
        if (line.rfind("Pages:", 0) == 0)
            return trim(line.substr(6));
    return {};
}

std::string natural_file_suffix(const std::string &name)
{
    auto pos = name.find_last_of('-');
    std::string digits;
    if (pos != std::string::npos)
    {
        for (size_t i = pos + 1; i < name.size(); ++i)
            if (std::isdigit(static_cast<unsigned char>(name[i])))
                digits.push_back(name[i]);
    }
    return digits;
}

Json::Value metadata_from_analysis(const Document &doc)
{
    try
    {
        return json_parse(doc.analysis_json);
    }
    catch (...)
    {
        return Json::Value(Json::objectValue);
    }
}

std::string zip_outputs(ProcessorContext &ctx, const std::string &zip_path,
                        const std::vector<std::string> &files)
{
    if (files.empty())
        throw ApiError(422, "no_files", "No files were produced");
    std::vector<std::string> argv = {"zip", "-j", "-q", "-X", zip_path};
    for (const auto &file : files)
        argv.push_back(file);
    run_tool(ctx, argv, 180);
    return zip_path;
}

bool signature_warning_required(const std::string &kind)
{
    static const std::set<std::string> exempt = {
        "analyze", "compare", "pdf_to_text", "pdf_to_images", "extract_images",
        "redact_search"};
    return !exempt.count(kind);
}

void enforce_signatures(ProcessorContext &ctx)
{
    if (!signature_warning_required(ctx.job.kind))
        return;
    if (json_bool(ctx.params, "confirm_signatures", false))
        return;
    bool signed_input = false;
    for (const auto &doc : ctx.inputs)
    {
        auto analysis = metadata_from_analysis(doc);
        if (analysis.isMember("signatures") &&
            analysis["signatures"].isArray() &&
            !analysis["signatures"].empty())
            signed_input = true;
    }
    if (signed_input)
        throw ApiError(
            409, "signature_confirmation_required",
            "This document contains digital signatures. The operation produces "
            "an unsigned copy and may invalidate signature validity. Confirm "
            "explicitly to continue.");
}

void require_pdf(const Document &doc)
{
    if (doc.mime != "application/pdf")
        throw ApiError(400, "not_pdf", "This operation requires PDF inputs");
}

void validate_pdf_output(ProcessorContext &ctx, const std::string &path)
{
    if (!fs::exists(path) || fs::file_size(path) == 0)
        throw ApiError(422, "empty_output", "The operation produced an empty file");
    auto check = run_tool(ctx, {"qpdf", "--check", path}, 60, {}, true);
    if (check.exit_code != 0)
        throw ApiError(422, "invalid_output",
                       "The generated PDF failed structural validation");
}

std::string qpdf_pages(ProcessorContext &ctx, const Document &doc,
                       const std::string &spec, const std::string &out_name)
{
    auto out = ctx.work_path(out_name);
    run_tool(ctx, {"qpdf", ctx.storage.path_for_key(doc.storage_key), "--pages",
                   ctx.storage.path_for_key(doc.storage_key), spec, "--", out},
             180);
    validate_pdf_output(ctx, out);
    return out;
}

std::string thumb_from_pdf(ProcessorContext &ctx, const std::string &path)
{
    auto key = ctx.storage.thumb_key(ctx.inputs[0].id);
    auto prefix = ctx.work_path("thumb");
    auto result = run_tool(
        ctx, {"pdftoppm", "-f", "1", "-l", "1", "-scale-to", "420", "-png",
              "-singlefile", path, prefix},
        60, {}, true);
    if (result.exit_code != 0)
        return {};
    auto file = prefix + ".png";
    auto data = read_file_limited(file, 2 * 1024 * 1024);
    if (data.empty())
        return {};
    ctx.storage.write_bytes(key, data);
    return key;
}

std::string thumb_from_image(ProcessorContext &ctx, const std::string &path)
{
    auto key = ctx.storage.thumb_key(ctx.inputs[0].id);
    auto output = ctx.work_path("thumb.png");
    auto result = run_tool(
        ctx, {ctx.config.python_bin, ctx.config.helpers_dir + "/imgthumb.py",
              path, output, "420"},
        60, {}, true);
    if (result.exit_code != 0)
        return {};
    auto data = read_file_limited(output, 2 * 1024 * 1024);
    if (data.empty())
        return {};
    ctx.storage.write_bytes(key, data);
    return key;
}

void analyze_document(ProcessorContext &ctx)
{
    if (ctx.inputs.empty())
        throw ApiError(400, "no_input", "No document to analyze");
    const auto &doc = ctx.inputs[0];
    ctx.set_progress(10);

    if (is_image_mime(doc.mime))
    {
        auto dims = image_dimensions(ctx.input_path(0));
        Json::Value analysis(Json::objectValue);
        analysis["type"] = "image";
        analysis["width"] = dims ? dims->first : 0;
        analysis["height"] = dims ? dims->second : 0;
        if (dims)
        {
            auto pixels = static_cast<long long>(dims->first) * dims->second;
            if (pixels > ctx.settings.get_int("max_image_pixels", 50000000))
            {
                ctx.documents.mark_error(doc.id, "Image dimensions exceed the limit");
                throw ApiError(422, "image_too_large",
                               "Image dimensions exceed the limit");
            }
        }
        auto thumb = thumb_from_image(ctx, ctx.input_path(0));
        ctx.documents.set_analysis(doc.id, json_dump(analysis), 1, thumb,
                                   "ready", "");
        ctx.result["page_count"] = 1;
        ctx.result["type"] = "image";
        return;
    }

    if (!is_pdf_mime(doc.mime))
    {
        Json::Value analysis(Json::objectValue);
        analysis["type"] = is_office_mime(doc.mime) ? "office" : "text";
        ctx.documents.set_analysis(doc.id, json_dump(analysis), 0, "", "ready",
                                   "");
        ctx.result["page_count"] = 0;
        ctx.result["type"] = analysis["type"];
        return;
    }

    ctx.check_cancel();
    if (pdf_is_encrypted(ctx, ctx.input_path(0)))
    {
        Json::Value analysis(Json::objectValue);
        analysis["type"] = "pdf";
        analysis["encrypted"] = true;
        analysis["signatures"] = Json::Value(Json::arrayValue);
        ctx.documents.set_analysis(doc.id, json_dump(analysis), 0, "", "ready",
                                   "");
        ctx.result["encrypted"] = true;
        return;
    }

    auto info = run_tool(ctx, {"pdfinfo", ctx.input_path(0)}, 60, {}, true);
    if (info.exit_code != 0)
    {
        ctx.documents.mark_error(doc.id, "The PDF structure could not be read");
        throw ApiError(422, "invalid_pdf", "The PDF could not be parsed");
    }
    auto pages_text = parse_pdfinfo_pages(info.out);
    int page_count = 0;
    try
    {
        page_count = pages_text.empty() ? 0 : std::stoi(pages_text);
    }
    catch (...)
    {
        page_count = 0;
    }
    auto max_pages = static_cast<int>(ctx.settings.get_int("max_pages", 2000));
    if (page_count <= 0)
    {
        ctx.documents.mark_error(doc.id, "The PDF contains no readable pages");
        throw ApiError(422, "invalid_pdf", "The PDF contains no readable pages");
    }
    if (page_count > max_pages)
    {
        ctx.documents.mark_error(doc.id, "Document exceeds the page limit");
        throw ApiError(422, "too_many_pages", "Document exceeds the page limit");
    }

    auto check =
        run_tool(ctx, {"qpdf", "--check", ctx.input_path(0)}, 90, {}, true);
    if (check.exit_code >= 3)
    {
        ctx.documents.mark_error(doc.id, "The PDF is damaged");
        throw ApiError(422, "damaged_pdf",
                       "The PDF is damaged and cannot be used");
    }

    Json::Value analysis = inspect_pdf(ctx, ctx.input_path(0));
    analysis["type"] = "pdf";
    analysis["page_count"] = page_count;
    if (check.exit_code == 2)
        analysis["warnings"].append("The PDF has minor structural warnings");

    auto sig = run_tool(
        ctx, {"pdfsig", "-nocert", "-no-ocsp", ctx.input_path(0)}, 60, {}, true);
    if (sig.exit_code == 0 && sig.out.find("Signature #") != std::string::npos)
    {
        Json::Value verification(Json::arrayValue);
        std::istringstream stream(sig.out);
        std::string line;
        while (std::getline(stream, line))
        {
            auto clean = trim(line);
            if (clean.find("Signature Validation") != std::string::npos ||
                clean.find("Certificate Validation") != std::string::npos ||
                clean.find("Signature Type") != std::string::npos ||
                clean.find("Signer Certificate") != std::string::npos)
            {
                Json::Value entry(Json::objectValue);
                entry["text"] = printable_error(clean);
                verification.append(entry);
            }
        }
        analysis["signature_verification"] = verification;
        if (!analysis.isMember("signatures") ||
            !analysis["signatures"].isArray() ||
            analysis["signatures"].empty())
        {
            analysis["signatures"] = Json::Value(Json::arrayValue);
            Json::Value entry(Json::objectValue);
            entry["field"] = "detected-by-pdfsig";
            analysis["signatures"].append(entry);
        }
    }
    else if (analysis.isMember("signatures") &&
             analysis["signatures"].isArray() &&
             !analysis["signatures"].empty())
    {
        analysis["signature_verification"] = "unavailable";
    }

    auto thumb = thumb_from_pdf(ctx, ctx.input_path(0));
    ctx.documents.set_analysis(doc.id, json_dump(analysis), page_count, thumb,
                               "ready", "");
    ctx.result["page_count"] = page_count;
    ctx.result["encrypted"] = false;
    if (analysis.isMember("signatures"))
        ctx.result["signature_count"] =
            static_cast<int>(analysis["signatures"].size());
    ctx.set_progress(100);
}

void do_merge(ProcessorContext &ctx)
{
    if (ctx.inputs.size() < 2)
        throw ApiError(400, "need_two", "Merging requires at least two PDFs");
    std::vector<std::string> argv = {"qpdf", "--empty", "--pages"};
    for (const auto &doc : ctx.inputs)
    {
        require_pdf(doc);
        argv.push_back(ctx.storage.path_for_key(doc.storage_key));
    }
    argv.push_back("--");
    auto out = ctx.work_path("merged.pdf");
    argv.push_back(out);
    run_tool(ctx, argv, 300);
    validate_pdf_output(ctx, out);
    auto name = sanitize_filename(json_str(ctx.params, "name", "merged.pdf"));
    if (name.find('.') == std::string::npos)
        name += ".pdf";
    ctx.add_output(out, name, "application/pdf");
    ctx.result["page_count"] = pdf_page_count(ctx, out);
}

void do_split(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF to split");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    int pages = pdf_page_count(ctx, ctx.input_path(0));
    std::string mode = json_str(ctx.params, "mode", "each_page");
    std::vector<std::pair<std::string, std::string>> parts;
    if (mode == "each_page")
    {
        for (int page = 1; page <= pages; ++page)
            parts.push_back({"", std::to_string(page)});
    }
    else if (mode == "chunks")
    {
        int size = static_cast<int>(json_int(ctx.params, "chunk_size", 10));
        size = std::clamp(size, 1, 500);
        for (int start = 1; start <= pages; start += size)
        {
            int end = std::min(pages, start + size - 1);
            parts.push_back({"", std::to_string(start) + "-" + std::to_string(end)});
        }
    }
    else if (mode == "ranges")
    {
        const auto &ranges = ctx.params["ranges"];
        if (!ranges.isArray() || ranges.empty())
            throw ApiError(400, "invalid_ranges", "Provide at least one range");
        for (const auto &range : ranges)
        {
            std::string spec = json_str(range, "pages");
            auto selected = parse_page_selection(spec, pages);
            parts.push_back({json_str(range, "name"), range_spec(selected)});
        }
    }
    else
        throw ApiError(400, "invalid_mode", "Unknown split mode");
    if (parts.size() > kMaxOutputs)
        throw ApiError(400, "too_many_outputs",
                       "Split would create too many files");
    if (parts.empty())
        throw ApiError(400, "invalid_ranges", "No output ranges");

    auto stem = stem_of(doc.name);
    int index = 1;
    for (const auto &[custom, spec] : parts)
    {
        ctx.check_cancel();
        std::string name = custom.empty()
                               ? stem + "-part-" + (index < 10 ? "0" : "") +
                                     std::to_string(index) + ".pdf"
                               : sanitize_filename(custom);
        if (name.find('.') == std::string::npos)
            name += ".pdf";
        auto out =
            qpdf_pages(ctx, doc, spec, "split-" + std::to_string(index) + ".pdf");
        ctx.add_output(out, name, "application/pdf");
        ctx.set_progress(10 + static_cast<int>(80.0 * index / parts.size()));
        ++index;
    }
    ctx.result["outputs"] = static_cast<int>(parts.size());
}

void do_page_operation(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    int pages = pdf_page_count(ctx, ctx.input_path(0));
    auto stem = stem_of(doc.name);
    std::string kind = ctx.job.kind;
    if (kind == "rotate_pages")
    {
        auto out = ctx.work_path("rotated.pdf");
        std::vector<std::string> argv = {"qpdf", ctx.input_path(0)};
        const auto &rotations = ctx.params["rotations"];
        if (rotations.isArray() && !rotations.empty())
        {
            for (const auto &rotation : rotations)
            {
                int angle = static_cast<int>(json_int(rotation, "angle", 90));
                if (angle != 90 && angle != 180 && angle != 270 &&
                    angle != -90 && angle != -180 && angle != -270)
                    throw ApiError(400, "invalid_rotation",
                                   "Angle must be a multiple of 90");
                auto selected = parse_page_selection(
                    json_str(rotation, "pages", "1-z"), pages);
                argv.push_back("--rotate=" + std::to_string(angle) + ":" +
                               range_spec(selected));
            }
        }
        else
        {
            int angle = static_cast<int>(json_int(ctx.params, "angle", 90));
            if (angle != 90 && angle != 180 && angle != 270 && angle != -90 &&
                angle != -180 && angle != -270)
                throw ApiError(400, "invalid_rotation",
                               "Angle must be a multiple of 90");
            auto selected = parse_page_selection(
                json_str(ctx.params, "pages", "1-z"), pages);
            argv.push_back("--rotate=" + std::to_string(angle) + ":" +
                           range_spec(selected));
        }
        argv.push_back("--");
        argv.push_back(out);
        run_tool(ctx, argv, 180);
        validate_pdf_output(ctx, out);
        ctx.add_output(out, stem + "-rotated.pdf", "application/pdf");
        return;
    }

    std::string spec;
    std::string suffix;
    if (kind == "extract_pages")
    {
        spec = range_spec(parse_page_selection(
            json_str(ctx.params, "pages", "1-z"), pages));
        suffix = "-extracted.pdf";
    }
    else if (kind == "remove_pages")
    {
        auto remove = parse_page_selection(json_str(ctx.params, "pages"), pages);
        spec = complement_spec(pages, remove);
        suffix = "-pages-removed.pdf";
    }
    else if (kind == "reorder_pages")
    {
        std::vector<int> order;
        const auto &values = ctx.params["order"];
        if (!values.isArray() || values.empty())
            throw ApiError(400, "invalid_order", "Provide a page order");
        for (const auto &value : values)
        {
            int page = 0;
            if (value.isInt())
                page = value.asInt();
            else if (value.isString())
            {
                auto parsed = parse_page_selection(value.asString(), pages);
                if (parsed.size() != 1)
                    throw ApiError(400, "invalid_order", "Page order out of range");
                page = parsed[0];
            }
            if (page < 1 || page > pages)
                throw ApiError(400, "invalid_order", "Page order out of range");
            order.push_back(page);
        }
        spec = range_spec(order);
        suffix = "-reordered.pdf";
    }
    else if (kind == "reverse_pages")
    {
        std::vector<int> order;
        for (int page = pages; page >= 1; --page)
            order.push_back(page);
        spec = range_spec(order);
        suffix = "-reversed.pdf";
    }
    else
        throw ApiError(400, "unknown_job", "Unsupported page operation");

    auto out = qpdf_pages(ctx, doc, spec, "pages.pdf");
    ctx.add_output(out, stem + suffix, "application/pdf");
    ctx.result["page_count"] = static_cast<int>(parse_page_selection(spec, pages).size());
}

void do_organize(ProcessorContext &ctx)
{
    if (ctx.inputs.empty() || ctx.inputs.size() > 20)
        throw ApiError(400, "invalid_inputs",
                       "Select between 1 and 20 organizer sources");
    std::vector<int> page_counts;
    Json::Value inputs(Json::arrayValue);
    for (size_t index = 0; index < ctx.inputs.size(); ++index)
    {
        require_pdf(ctx.inputs[index]);
        page_counts.push_back(pdf_page_count(ctx, ctx.input_path(index)));
        inputs.append(ctx.input_path(index));
    }
    auto plan = parse_page_plan(ctx.params["pages"], page_counts);

    Json::Value payload(Json::objectValue);
    payload["inputs"] = inputs;
    payload["output"] = ctx.work_path("organized.pdf");
    Json::Value entries(Json::arrayValue);
    for (const auto &entry : plan)
    {
        Json::Value item(Json::objectValue);
        item["input"] = entry.input - 1;
        if (entry.blank)
        {
            item["blank"] = true;
            if (entry.blank_width_mm > 0)
                item["width_mm"] = entry.blank_width_mm;
            if (entry.blank_height_mm > 0)
                item["height_mm"] = entry.blank_height_mm;
        }
        else
            item["source"] = entry.source;
        if (entry.rotate != 0)
            item["rotate"] = entry.rotate;
        if (entry.crop_left_mm > 0 || entry.crop_bottom_mm > 0 ||
            entry.crop_right_mm > 0 || entry.crop_top_mm > 0)
        {
            item["crop_left_mm"] = entry.crop_left_mm;
            item["crop_bottom_mm"] = entry.crop_bottom_mm;
            item["crop_right_mm"] = entry.crop_right_mm;
            item["crop_top_mm"] = entry.crop_top_mm;
        }
        entries.append(item);
    }
    payload["pages"] = entries;
    run_helper(ctx, "organize.py", payload, 300);
    auto out = payload["output"].asString();
    validate_pdf_output(ctx, out);
    ctx.add_output(out, stem_of(ctx.inputs.front().name) + "-organized.pdf",
                   "application/pdf");
    ctx.result["page_count"] = static_cast<int>(plan.size());
    ctx.result["source_page_count"] = page_counts.front();
}

void do_odd_even(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    int pages = pdf_page_count(ctx, ctx.input_path(0));
    std::vector<int> odd, even;
    for (int page = 1; page <= pages; ++page)
        (page % 2 ? odd : even).push_back(page);
    auto stem = stem_of(doc.name);
    if (!odd.empty())
        ctx.add_output(qpdf_pages(ctx, doc, range_spec(odd), "odd.pdf"),
                       stem + "-odd.pdf", "application/pdf");
    if (!even.empty())
        ctx.add_output(qpdf_pages(ctx, doc, range_spec(even), "even.pdf"),
                       stem + "-even.pdf", "application/pdf");
    ctx.result["odd_pages"] = static_cast<int>(odd.size());
    ctx.result["even_pages"] = static_cast<int>(even.size());
}

void do_insert_blank(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    int pages = pdf_page_count(ctx, ctx.input_path(0));
    int after = static_cast<int>(json_int(ctx.params, "after_page", pages));
    int count = static_cast<int>(json_int(ctx.params, "count", 1));
    after = std::clamp(after, 0, pages);
    count = std::clamp(count, 1, 20);

    auto info = run_tool(
        ctx, {"pdfinfo", "-box", "-f", "1", "-l", "1", ctx.input_path(0)}, 60,
        {}, true);
    double width = 595.0, height = 842.0;
    std::istringstream stream(info.out);
    std::string line;
    while (std::getline(stream, line))
    {
        if (line.rfind("Page size:", 0) == 0)
        {
            std::istringstream values(line.substr(10));
            double w = 0, h = 0;
            std::string skip;
            if (values >> w >> skip >> h && w > 1 && h > 1)
            {
                width = w;
                height = h;
            }
            break;
        }
    }
    Json::Value payload(Json::objectValue);
    payload["output"] = ctx.work_path("blank.pdf");
    payload["width"] = width;
    payload["height"] = height;
    payload["pages"] = count;
    run_helper(ctx, "blankpdf.py", payload, 60);

    std::vector<std::string> argv = {"qpdf", "--empty", "--pages"};
    if (after > 0)
    {
        argv.push_back(ctx.input_path(0));
        argv.push_back("1-" + std::to_string(after));
    }
    argv.push_back(payload["output"].asString());
    argv.push_back("1-" + std::to_string(count));
    if (after < pages)
    {
        argv.push_back(ctx.input_path(0));
        argv.push_back(std::to_string(after + 1) + "-z");
    }
    argv.push_back("--");
    auto out = ctx.work_path("inserted.pdf");
    argv.push_back(out);
    run_tool(ctx, argv, 180);
    validate_pdf_output(ctx, out);
    ctx.add_output(out, stem_of(doc.name) + "-with-blank.pdf",
                   "application/pdf");
    ctx.result["inserted_pages"] = count;
}

void do_compress(ProcessorContext &ctx)
{
    std::string preset = json_str(ctx.params, "preset", "balanced");
    int dpi = static_cast<int>(json_int(ctx.params, "dpi", 150));
    int quality = static_cast<int>(json_int(ctx.params, "quality", 80));
    long long target_total = json_int(ctx.params, "target_total_bytes", 0);
    long long target = json_int(ctx.params, "target_bytes", 0);
    std::vector<long long> sizes;
    long long total = 0;
    for (const auto &doc : ctx.inputs)
    {
        require_pdf(doc);
        sizes.push_back(doc.size_bytes);
        total += doc.size_bytes;
    }
    long long total_output = 0;
    Json::Value files(Json::arrayValue);
    int index = 0;
    for (const auto &doc : ctx.inputs)
    {
        ctx.check_cancel();
        long long document_target = target;
        if (target_total > 0 && total > 0)
            document_target = static_cast<long long>(
                static_cast<double>(target_total) * doc.size_bytes / total);
        auto out = ctx.work_path("compressed-" + std::to_string(index) + ".pdf");

        auto lossless = ctx.work_path("lossless-" + std::to_string(index) + ".pdf");
        auto lossless_run = run_tool(
            ctx, {"qpdf", ctx.input_path(index), "--recompress-flate",
                  "--compression-level=9", "--object-streams=generate", "--",
                  lossless},
            240, {}, true);
        std::string best = ctx.input_path(index);
        long long best_size = doc.size_bytes;
        std::string mode = "original";
        if (lossless_run.exit_code == 0 && fs::exists(lossless))
        {
            auto size = static_cast<long long>(fs::file_size(lossless));
            if (size < best_size)
            {
                best = lossless;
                best_size = size;
                mode = "lossless";
            }
        }

        int base_dpi = dpi, base_quality = quality;
        if (preset == "balanced")
        {
            base_dpi = 150;
            base_quality = 80;
        }
        else if (preset == "high")
        {
            base_dpi = 110;
            base_quality = 62;
        }
        else if (preset == "lossless")
        {
            base_dpi = 0;
        }
        base_dpi = std::clamp(base_dpi, 0, 400);
        base_quality = std::clamp(base_quality, 20, 95);

        if (base_dpi > 0)
        {
            std::vector<std::pair<int, int>> attempts;
            if (document_target > 0)
                attempts = {{base_dpi, base_quality},
                            {std::max(96, base_dpi - 30),
                             std::max(45, base_quality - 15)},
                            {96, 58},
                            {72, 45}};
            else
                attempts = {{base_dpi, base_quality}};
            std::string smallest = best;
            long long smallest_size = best_size;
            for (const auto &[attempt_dpi, attempt_quality] : attempts)
            {
                ctx.check_cancel();
                auto candidate = ctx.work_path("gs-" + uuid4().substr(0, 8) + ".pdf");
                std::vector<std::string> argv = {
                    "gs", "-q", "-dNOPAUSE", "-dBATCH", "-dSAFER",
                    "-sDEVICE=pdfwrite", "-dCompatibilityLevel=1.7",
                    "-dDetectDuplicateImages=true", "-dCompressFonts=true",
                    "-dSubsetFonts=true", "-dDownsampleColorImages=true",
                    "-dColorImageDownsampleType=/Bicubic",
                    "-dColorImageResolution=" + std::to_string(attempt_dpi),
                    "-dDownsampleGrayImages=true",
                    "-dGrayImageDownsampleType=/Bicubic",
                    "-dGrayImageResolution=" + std::to_string(attempt_dpi),
                    "-dDownsampleMonoImages=true",
                    "-dMonoImageResolution=" + std::to_string(attempt_dpi),
                    "-dJPEGQ=" + std::to_string(attempt_quality),
                    "-dAutoRotatePages=/None", "-dEmbedAllFonts=true",
                    "-sOutputFile=" + candidate, ctx.input_path(index)};
                auto run = run_tool(ctx, argv, 300, {}, true);
                if (run.exit_code != 0 || !fs::exists(candidate))
                    continue;
                auto size = static_cast<long long>(fs::file_size(candidate));
                if (size < smallest_size)
                {
                    smallest = candidate;
                    smallest_size = size;
                    mode = "downsampled-" + std::to_string(attempt_dpi) + "dpi";
                }
                if (document_target > 0 && size <= document_target)
                    break;
            }
            best = smallest;
            best_size = smallest_size;
        }

        if (best == ctx.input_path(index))
            copy_file(ctx.input_path(index), out);
        else
        {
            copy_file(best, out);
            validate_pdf_output(ctx, out);
        }
        total_output += best_size;
        Json::Value entry(Json::objectValue);
        entry["input_id"] = doc.id;
        entry["name"] = stem_of(doc.name) + "-compressed.pdf";
        entry["mode"] = mode;
        entry["original_size"] = Json::Value::Int64(doc.size_bytes);
        entry["output_size"] = Json::Value::Int64(best_size);
        entry["ratio"] = doc.size_bytes > 0
                             ? static_cast<double>(best_size) / doc.size_bytes
                             : 1.0;
        if (document_target > 0)
        {
            entry["target_bytes"] = Json::Value::Int64(document_target);
            entry["target_met"] = best_size <= document_target;
        }
        files.append(entry);
        ctx.add_output(out, stem_of(doc.name) + "-compressed.pdf",
                       "application/pdf");
        ctx.set_progress(10 +
                         static_cast<int>(80.0 * (index + 1) / ctx.inputs.size()));
        ++index;
    }
    Json::Value summary(Json::objectValue);
    summary["original_size"] = Json::Value::Int64(total);
    summary["output_size"] = Json::Value::Int64(total_output);
    summary["ratio"] = total > 0 ? static_cast<double>(total_output) / total : 1.0;
    summary["files"] = files;
    if (target > 0 && ctx.inputs.size() == 1)
        summary["target_met"] = total_output <= target;
    if (target_total > 0)
    {
        summary["target_total_bytes"] = Json::Value::Int64(target_total);
        summary["target_met"] = total_output <= target_total;
        summary["note"] =
            "Size targets are best-effort. Complex or already optimized PDFs "
            "may not reach a target without unacceptable quality loss.";
    }
    ctx.result = summary;
}

void do_images_to_pdf(ProcessorContext &ctx)
{
    std::vector<std::string> argv = {"img2pdf", "-o",
                                     ctx.work_path("images.pdf")};
    std::string page_size = lower(json_str(ctx.params, "page_size", "auto"));
    if (page_size == "a4")
        argv.push_back("--pagesize=A4");
    else if (page_size == "a3")
        argv.push_back("--pagesize=A3");
    else if (page_size == "letter")
        argv.push_back("--pagesize=Letter");
    else if (page_size == "legal")
        argv.push_back("--pagesize=Legal");
    long long margin_mm = json_int(ctx.params, "margin_mm", 0);
    if (margin_mm > 0)
        argv.push_back("--border=" + std::to_string(margin_mm) + "mm");
    argv.push_back("--");
    for (size_t i = 0; i < ctx.inputs.size(); ++i)
    {
        if (!is_image_mime(ctx.inputs[i].mime))
            throw ApiError(400, "not_image",
                           "This operation accepts images only");
        argv.push_back(ctx.input_path(i));
    }
    run_tool(ctx, argv, 240);
    auto out = ctx.work_path("images.pdf");
    validate_pdf_output(ctx, out);
    auto name = sanitize_filename(json_str(ctx.params, "name", "images.pdf"));
    if (name.find('.') == std::string::npos)
        name += ".pdf";
    ctx.add_output(out, name, "application/pdf");
    ctx.result["page_count"] = static_cast<int>(ctx.inputs.size());
}

void do_pdf_to_images(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    int pages = pdf_page_count(ctx, ctx.input_path(0));
    auto selected =
        parse_page_selection(json_str(ctx.params, "pages", "1-z"), pages);
    if (selected.size() > 100)
        throw ApiError(400, "too_many_pages", "Select at most 100 pages");
    int dpi = static_cast<int>(json_int(ctx.params, "dpi", 150));
    dpi = std::clamp(dpi, 72, 300);
    std::string format = lower(json_str(ctx.params, "format", "png"));
    if (format != "png" && format != "jpeg")
        throw ApiError(400, "invalid_format", "Format must be png or jpeg");

    auto extracted = qpdf_pages(ctx, doc, range_spec(selected), "selected.pdf");
    auto stem = stem_of(doc.name);
    auto prefix = ctx.work_path("page");
    std::vector<std::string> argv = {"pdftoppm", "-r", std::to_string(dpi),
                                     format == "png" ? "-png" : "-jpeg"};
    if (format == "jpeg")
    {
        argv.push_back("-jpegopt");
        argv.push_back("quality=88");
    }
    argv.push_back(extracted);
    argv.push_back(prefix);
    run_tool(ctx, argv, 300);

    std::vector<std::string> files;
    for (const auto &entry : fs::directory_iterator(ctx.dir))
    {
        auto name = entry.path().filename().string();
        if (name.rfind("page-", 0) == 0 && entry.is_regular_file())
            files.push_back(entry.path().string());
    }
    std::sort(files.begin(), files.end(), [](const auto &a, const auto &b) {
        auto da = natural_file_suffix(fs::path(a).filename().string());
        auto db = natural_file_suffix(fs::path(b).filename().string());
        try
        {
            return std::stoll(da.empty() ? "0" : da) <
                   std::stoll(db.empty() ? "0" : db);
        }
        catch (...)
        {
            return a < b;
        }
    });
    if (files.empty())
        throw ApiError(422, "render_failed", "No pages could be rendered");
    if (files.size() == 1)
    {
        auto ext = format == "png" ? ".png" : ".jpg";
        ctx.add_output(files[0],
                       stem + "-page-" + std::to_string(selected[0]) + ext,
                       format == "png" ? "image/png" : "image/jpeg");
    }
    else
    {
        auto archive = ctx.work_path("pages.zip");
        zip_outputs(ctx, archive, files);
        ctx.add_output(archive, stem + "-images.zip", "application/zip");
    }
}

void do_pdf_to_text(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto out = ctx.work_path("text.txt");
    run_tool(ctx, {"pdftotext", "-layout", ctx.input_path(0), out}, 240);
    ctx.add_output(out, stem_of(doc.name) + ".txt", "text/plain");
    ctx.result["preview"] = read_file_limited(out, 4000);
    ctx.result["characters"] = Json::Value::Int64(static_cast<long long>(fs::file_size(out)));
}

void do_office_to_pdf(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one document");
    const auto &doc = ctx.inputs[0];
    if (!is_office_mime(doc.mime) && doc.mime != "text/plain" &&
        doc.mime != "application/rtf")
        throw ApiError(400, "not_convertible",
                       "This input format is not supported for conversion");
    auto ext = extension_for_mime(doc.mime);
    auto input = ctx.work_path("input" + ext);
    copy_file(ctx.input_path(0), input);
    auto profile = ctx.work_path("lo-profile");
    auto profile_user = profile + "/user";
    fs::create_directories(profile_user);
    // Block macros and external/local link updates inside headless LibreOffice.
    {
        std::ofstream xcu(profile_user + "/registrymodifications.xcu",
                          std::ios::binary | std::ios::trunc);
        xcu << R"(<?xml version="1.0" encoding="UTF-8"?>
<oor:items xmlns:oor="http://openoffice.org/2001/registry" xmlns:xs="http://www.w3.org/2001/XMLSchema" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance">
  <item oor:path="/org.openoffice.Office.Common/Security/Scripting">
    <prop oor:name="MacroSecurityLevel" oor:op="fuse"><value>3</value></prop>
    <prop oor:name="DisableMacrosExecution" oor:op="fuse"><value>true</value></prop>
  </item>
  <item oor:path="/org.openoffice.Office.Writer/Content/Update">
    <prop oor:name="Link" oor:op="fuse"><value>0</value></prop>
  </item>
  <item oor:path="/org.openoffice.Office.Calc/Content/Update">
    <prop oor:name="Link" oor:op="fuse"><value>0</value></prop>
  </item>
</oor:items>
)";
    }
    auto outdir = ctx.work_path("lo-out");
    fs::create_directories(outdir);
    run_tool(
        ctx,
        {"soffice", "--headless", "--norestore", "--nolockcheck", "--nodefault",
         "--nofirststartwizard", "-env:UserInstallation=file://" + profile,
         "--convert-to", "pdf", "--outdir", outdir, input},
        300);
    std::string result;
    for (const auto &entry : fs::directory_iterator(outdir))
        if (entry.path().extension() == ".pdf")
        {
            result = entry.path().string();
            break;
        }
    if (result.empty())
        throw ApiError(422, "conversion_failed",
                       "The document could not be converted to PDF");
    validate_pdf_output(ctx, result);
    ctx.add_output(result, stem_of(doc.name) + ".pdf", "application/pdf");
    ctx.result["page_count"] = pdf_page_count(ctx, result);
}

void do_ocr(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one document");
    const auto &doc = ctx.inputs[0];
    std::string input;
    if (is_image_mime(doc.mime))
    {
        input = ctx.work_path("ocr-input.pdf");
        run_tool(ctx, {"img2pdf", "-o", input, "--", ctx.input_path(0)}, 120);
    }
    else if (is_pdf_mime(doc.mime))
    {
        auto analysis = metadata_from_analysis(doc);
        if (analysis.isMember("encrypted") && analysis["encrypted"].asBool())
            throw ApiError(400, "encrypted",
                           "Unlock the PDF before running OCR");
        input = ctx.input_path(0);
    }
    else
        throw ApiError(400, "not_ocr",
                       "OCR accepts PDFs and images");

    auto max_pages = ctx.settings.get_int("max_pages", 2000);
    if (is_pdf_mime(doc.mime))
    {
        int pages = pdf_page_count(ctx, input);
        if (pages > max_pages)
            throw ApiError(422, "too_many_pages", "Document exceeds the page limit");
    }

    std::vector<std::string> languages;
    for (const auto &item : split(lower(json_str(ctx.params, "language",
                                                 "ron+eng")),
                                  '+'))
    {
        auto language = trim(item);
        if (language == "ron" || language == "eng")
            languages.push_back(language);
    }
    if (languages.empty())
        languages = {"eng"};
    std::string mode = json_str(ctx.params, "mode", "skip");
    std::vector<std::string> argv = {
        "ocrmypdf", "--output-type", "pdf", "--optimize", "1", "--jobs", "1",
        "--language", join(languages, "+")};
    if (mode == "force")
        argv.push_back("--force-ocr");
    else if (mode == "redo")
        argv.push_back("--redo-ocr");
    else
        argv.push_back("--skip-text");
    if (json_bool(ctx.params, "deskew", true))
        argv.push_back("--deskew");
    if (json_bool(ctx.params, "rotate_pages", true))
        argv.push_back("--rotate-pages");
    auto page_spec = trim(json_str(ctx.params, "pages", ""));
    if (!page_spec.empty() && is_pdf_mime(doc.mime))
    {
        int pages = pdf_page_count(ctx, input);
        auto selected = parse_page_selection(page_spec, pages);
        argv.push_back("--pages");
        argv.push_back(range_spec(selected));
    }
    auto out = ctx.work_path("ocr.pdf");
    auto sidecar = ctx.work_path("ocr.txt");
    bool export_text = json_bool(ctx.params, "export_text", false);
    if (export_text)
    {
        argv.push_back("--sidecar");
        argv.push_back(sidecar);
    }
    argv.push_back(input);
    argv.push_back(out);
    run_tool(ctx, argv, 600);
    validate_pdf_output(ctx, out);
    ctx.add_output(out, stem_of(doc.name) + "-ocr.pdf", "application/pdf");
    if (export_text && fs::exists(sidecar) && fs::file_size(sidecar) > 0)
        ctx.add_output(sidecar, stem_of(doc.name) + "-ocr.txt", "text/plain");
    ctx.result["languages"] = join(languages, "+");
    ctx.result["page_count"] = pdf_page_count(ctx, out);
    ctx.result["text_exported"] = export_text;
}

Json::Value text_object(double x, double y, double w, const std::string &text,
                        double font_size, const std::string &color,
                        const std::string &align)
{
    Json::Value object(Json::objectValue);
    object["type"] = "text";
    object["x"] = x;
    object["y"] = y;
    object["w"] = w;
    object["text"] = text;
    object["fontSize"] = font_size;
    object["fontFamily"] = "sans";
    object["color"] = color;
    object["align"] = align;
    return object;
}

void do_watermark(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto text = trim(json_str(ctx.params, "text", "CONFIDENTIAL"));
    if (text.empty() || text.size() > 200)
        throw ApiError(400, "invalid_text", "Watermark text is required");
    Json::Value object(Json::objectValue);
    object["type"] = "watermark";
    object["text"] = text;
    object["opacity"] = std::clamp(static_cast<double>(json_int(ctx.params, "opacity", 18)), 1.0, 100.0) / 100.0;
    object["rotation"] = static_cast<double>(json_int(ctx.params, "rotation", 45));
    object["fontSize"] = std::clamp(static_cast<double>(json_int(ctx.params, "fontSize", 58)), 8.0, 200.0);
    object["color"] = safe_hex_color(json_str(ctx.params, "color", "#6b7280"), "#6b7280");
    object["tiled"] = json_bool(ctx.params, "tiled", false);
    object["fontFamily"] = json_str(ctx.params, "fontFamily", "sans");

    auto flattened = ctx.work_path("flat.pdf");
    run_tool(ctx, {"qpdf", "--flatten-rotation", ctx.input_path(0), "--",
                   flattened},
             120);
    Json::Value payload(Json::objectValue);
    payload["input"] = flattened;
    payload["output"] = ctx.work_path("watermarked.pdf");
    payload["target_pages"] = json_str(ctx.params, "target_pages", "all");
    payload["skip_first"] = json_bool(ctx.params, "skip_first", false);
    payload["underlay"] = json_bool(ctx.params, "underlay", false);
    payload["filename"] = doc.name;
    payload["all"] = Json::Value(Json::arrayValue);
    payload["all"].append(object);
    run_helper(ctx, "overlay.py", payload, 180);
    validate_pdf_output(ctx, payload["output"].asString());
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-watermarked.pdf", "application/pdf");
}

void do_page_numbers(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto text = json_str(ctx.params, "text", "Page {n} of {total}");
    if (text.empty() || text.size() > 200)
        throw ApiError(400, "invalid_text", "Text is required");
    int font_size = std::clamp(static_cast<int>(json_int(ctx.params, "fontSize", 10)), 6, 72);
    int start = std::clamp(static_cast<int>(json_int(ctx.params, "start", 1)), 0, 1000000);
    std::string position = json_str(ctx.params, "position", "bottom-center");
    std::string color = safe_hex_color(json_str(ctx.params, "color", "#374151"), "#374151");

    double x = 0.1, y = 0.94, w = 0.8;
    std::string align = "center";
    if (position == "top-center")
        y = 0.03;
    else if (position == "bottom-left")
    {
        x = 0.06;
        w = 0.5;
        align = "left";
    }
    else if (position == "bottom-right")
    {
        x = 0.44;
        w = 0.5;
        align = "right";
    }
    else if (position == "top-left")
    {
        x = 0.06;
        y = 0.03;
        w = 0.5;
        align = "left";
    }
    else if (position == "top-right")
    {
        x = 0.44;
        y = 0.03;
        w = 0.5;
        align = "right";
    }
    auto object = text_object(x, y, w, text, font_size, color, align);
    object["fontFamily"] = json_str(ctx.params, "fontFamily", "sans");

    auto flattened = ctx.work_path("flat.pdf");
    run_tool(ctx, {"qpdf", "--flatten-rotation", ctx.input_path(0), "--",
                   flattened},
             120);
    Json::Value payload(Json::objectValue);
    payload["input"] = flattened;
    payload["output"] = ctx.work_path("numbered.pdf");
    payload["target_pages"] = json_str(ctx.params, "target_pages", "all");
    payload["filename"] = doc.name;
    payload["sequence"] = Json::Value(Json::objectValue);
    payload["sequence"]["start"] = start;
    payload["sequence"]["skip_first"] = json_bool(ctx.params, "skip_first", false);
    payload["sequence"]["mirror_even"] = json_bool(ctx.params, "mirror_even", false);
    payload["sequence"]["objects"] = Json::Value(Json::arrayValue);
    payload["sequence"]["objects"].append(object);
    run_helper(ctx, "overlay.py", payload, 180);
    validate_pdf_output(ctx, payload["output"].asString());
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-numbered.pdf", "application/pdf");
}

void do_metadata_edit(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto metadata = ctx.params["metadata"];
    if (!metadata.isObject())
        throw ApiError(400, "invalid_metadata", "Metadata must be an object");
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("metadata.pdf");
    payload["metadata"] = metadata;
    run_helper(ctx, "secure.py", payload, 120, {"metadata_set"});
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-metadata.pdf", "application/pdf");
}

void do_metadata_strip(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("stripped.pdf");
    run_helper(ctx, "secure.py", payload, 120, {"metadata_strip"});
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-metadata-removed.pdf",
                   "application/pdf");
}

void do_sanitize(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("sanitized.pdf");
    payload["remove_forms"] = json_bool(ctx.params, "remove_forms", true);
    payload["remove_annotations"] =
        json_bool(ctx.params, "remove_annotations", false);
    run_helper(ctx, "secure.py", payload, 120, {"sanitize"});
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-sanitized.pdf", "application/pdf");
}

void do_encrypt(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    if (!ctx.secret || ctx.secret->empty())
        throw ApiError(400, "password_required", "A password is required");
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("protected.pdf");
    payload["user_password"] = *ctx.secret;
    payload["owner_password"] = *ctx.secret;
    payload["allow_print"] = json_bool(ctx.params, "allow_print", true);
    payload["allow_copy"] = json_bool(ctx.params, "allow_copy", false);
    run_helper(ctx, "secure.py", payload, 120, {"encrypt"});
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-protected.pdf", "application/pdf");
    ctx.result["algorithm"] = "AES-256";
}

void do_decrypt(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    if (!ctx.secret || ctx.secret->empty())
        throw ApiError(400, "password_required", "A password is required");
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("unlocked.pdf");
    payload["password"] = *ctx.secret;
    run_helper(ctx, "secure.py", payload, 120, {"decrypt"});
    validate_pdf_output(ctx, payload["output"].asString());
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-unlocked.pdf", "application/pdf");
}

void do_redact(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    const auto &pages = ctx.params["pages"];
    if (!pages.isArray() || pages.empty())
        throw ApiError(400, "invalid_redaction",
                       "Select at least one area to redact");
    if (pages.size() > 200)
        throw ApiError(400, "too_many_redactions",
                       "Too many redaction areas");
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("redacted.pdf");
    payload["pages"] = pages;
    payload["dpi"] = std::clamp(static_cast<int>(json_int(ctx.params, "dpi", 200)), 100, 400);
    payload["sanitize"] = json_bool(ctx.params, "sanitize", true);
    if (ctx.params.isMember("terms") && ctx.params["terms"].isArray())
        payload["terms"] = ctx.params["terms"];
    auto output = run_helper(ctx, "redact.py", payload, 600);
    try
    {
        ctx.result = json_parse(output);
    }
    catch (...)
    {
    }
    validate_pdf_output(ctx, payload["output"].asString());
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-redacted.pdf", "application/pdf");
}

void do_extract_images(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto prefix = ctx.work_path("image");
    run_tool(ctx, {"pdfimages", "-all", ctx.input_path(0), prefix}, 300);
    std::vector<std::string> files;
    for (const auto &entry : fs::directory_iterator(ctx.dir))
    {
        auto name = entry.path().filename().string();
        if (name.rfind("image-", 0) == 0 && entry.is_regular_file())
            files.push_back(entry.path().string());
    }
    if (files.empty())
        throw ApiError(422, "no_images", "No embedded images were found");
    if (files.size() > 500)
        throw ApiError(422, "too_many_images",
                       "PDF contains more than 500 embedded images");
    std::sort(files.begin(), files.end());
    auto archive = ctx.work_path("images.zip");
    zip_outputs(ctx, archive, files);
    ctx.add_output(archive, stem_of(doc.name) + "-images.zip",
                   "application/zip");
    ctx.result["images"] = static_cast<int>(files.size());
}

void do_remove_blank(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    int pages = pdf_page_count(ctx, ctx.input_path(0));
    auto detection = run_tool(
        ctx, {ctx.config.python_bin,
              ctx.config.helpers_dir + "/blankpages.py", ctx.input_path(0),
              "300"},
        240, {}, true);
    if (detection.exit_code != 0)
        throw ApiError(422, "blank_detection_failed",
                       "Blank-page analysis failed");
    Json::Value detected = Json::Value(Json::objectValue);
    try
    {
        detected = json_parse(detection.out);
    }
    catch (...)
    {
        throw ApiError(422, "blank_detection_failed",
                       "Blank-page analysis failed");
    }
    std::vector<int> blanks;
    if (detected.isMember("pages") && detected["pages"].isArray())
        for (const auto &page : detected["pages"])
            blanks.push_back(page.asInt());
    if (blanks.empty())
    {
        auto out = ctx.work_path("unchanged.pdf");
        copy_file(ctx.input_path(0), out);
        ctx.add_output(out, stem_of(doc.name) + "-no-blanks-removed.pdf",
                       "application/pdf");
        ctx.result["removed"] = 0;
    }
    else
    {
        auto spec = complement_spec(pages, blanks);
        auto out = qpdf_pages(ctx, doc, spec, "blank-removed.pdf");
        ctx.add_output(out, stem_of(doc.name) + "-blank-removed.pdf",
                       "application/pdf");
        ctx.result["removed"] = static_cast<int>(blanks.size());
        ctx.result["pages_removed"] = Json::Value(Json::arrayValue);
        for (int page : blanks)
            ctx.result["pages_removed"].append(page);
    }
    ctx.result["analyzed"] = detected["analyzed"];
    ctx.result["truncated"] = detected["truncated"];
}

void do_compare(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 2)
        throw ApiError(400, "two_inputs",
                       "Comparison requires exactly two documents");
    for (const auto &doc : ctx.inputs)
        require_pdf(doc);
    auto left_text = ctx.work_path("left.txt");
    auto right_text = ctx.work_path("right.txt");
    run_tool(ctx, {"pdftotext", "-layout", ctx.input_path(0), left_text}, 240);
    run_tool(ctx, {"pdftotext", "-layout", ctx.input_path(1), right_text}, 240);
    auto text_report = ctx.work_path("text-diff.json");
    auto diff = run_tool(
        ctx, {ctx.config.python_bin, ctx.config.helpers_dir + "/textdiff.py",
              left_text, right_text, text_report},
        120, {}, true);
    if (diff.exit_code != 0)
        throw ApiError(422, "comparison_failed", "Text comparison failed");
    Json::Value result = Json::Value(Json::objectValue);
    try
    {
        result = json_parse(read_file_limited(text_report, 16 * 1024 * 1024));
    }
    catch (...)
    {
        throw ApiError(422, "comparison_failed",
                       "Text comparison returned invalid data");
    }
    int left_pages = pdf_page_count(ctx, ctx.input_path(0));
    int right_pages = pdf_page_count(ctx, ctx.input_path(1));
    result["left"] = Json::Value(Json::objectValue);
    result["left"]["name"] = ctx.inputs[0].name;
    result["left"]["page_count"] = left_pages;
    result["left"]["size_bytes"] = Json::Value::Int64(ctx.inputs[0].size_bytes);
    result["right"] = Json::Value(Json::objectValue);
    result["right"]["name"] = ctx.inputs[1].name;
    result["right"]["page_count"] = right_pages;
    result["right"]["size_bytes"] = Json::Value::Int64(ctx.inputs[1].size_bytes);
    auto left_meta = metadata_from_analysis(ctx.inputs[0]);
    auto right_meta = metadata_from_analysis(ctx.inputs[1]);
    result["metadata"] = Json::Value(Json::objectValue);
    result["metadata"]["left"] = left_meta["metadata"];
    result["metadata"]["right"] = right_meta["metadata"];
    result["page_count_difference"] = left_pages - right_pages;
    result["exact_match"] = ctx.inputs[0].sha256 == ctx.inputs[1].sha256;
    // Page-level text summary. A missing text layer is not evidence that two
    // scanned pages are identical.
    auto left_text_data = read_file_limited(left_text, 8 * 1024 * 1024);
    auto right_text_data = read_file_limited(right_text, 8 * 1024 * 1024);
    auto split_pages = [](const std::string &text) {
        std::vector<std::string> pages;
        std::string current;
        for (char ch : text)
        {
            if (ch == '\f')
            {
                pages.push_back(current);
                current.clear();
            }
            else
                current.push_back(ch);
        }
        if (!current.empty() || pages.empty())
            pages.push_back(current);
        return pages;
    };
    auto left_pages_text = split_pages(left_text_data);
    auto right_pages_text = split_pages(right_text_data);
    Json::Value page_summary(Json::objectValue);
    Json::Value changed_pages(Json::arrayValue);
    Json::Value added_pages(Json::arrayValue);
    Json::Value removed_pages(Json::arrayValue);
    int unchanged = 0;
    int unknown = 0;
    for (int page = 1; page <= std::max(left_pages, right_pages); ++page)
    {
        bool has_left = page <= static_cast<int>(left_pages_text.size());
        bool has_right = page <= static_cast<int>(right_pages_text.size());
        if (page > left_pages)
            added_pages.append(page);
        else if (page > right_pages)
            removed_pages.append(page);
        else if (!has_left || !has_right ||
                 (trim(left_pages_text[page - 1]).empty() &&
                  trim(right_pages_text[page - 1]).empty()))
            ++unknown;
        else if (trim(left_pages_text[page - 1]) !=
                     trim(right_pages_text[page - 1]))
        {
            changed_pages.append(page);
        }
        else
            ++unchanged;
    }
    page_summary["changed_pages"] = changed_pages;
    page_summary["added_pages"] = added_pages;
    page_summary["removed_pages"] = removed_pages;
    page_summary["unchanged_pages"] = unchanged;
    page_summary["unknown_pages"] = unknown;
    page_summary["text_available"] =
        std::any_of(left_pages_text.begin(), left_pages_text.end(),
                    [](const std::string &page) { return !trim(page).empty(); }) ||
        std::any_of(right_pages_text.begin(), right_pages_text.end(),
                    [](const std::string &page) { return !trim(page).empty(); });
    result["page_summary"] = page_summary;
    try
    {
        Json::Value visual_payload(Json::objectValue);
        visual_payload["left_pdf"] = ctx.input_path(0);
        visual_payload["right_pdf"] = ctx.input_path(1);
        visual_payload["left_name"] = ctx.inputs[0].name;
        visual_payload["right_name"] = ctx.inputs[1].name;
        visual_payload["tolerance"] =
            static_cast<int>(json_int(ctx.params, "tolerance", 3));
        visual_payload["json_output"] = ctx.work_path("visual-comparison.json");
        visual_payload["html_output"] = ctx.work_path("visual-comparison.html");
        auto visual_output = run_helper(ctx, "visualdiff.py", visual_payload, 300);
        auto visual_result = json_parse(visual_output);
        result["visual_summary"] = visual_result["summary"];
        ctx.add_output(visual_payload["json_output"].asString(),
                       "visual-comparison.json", "application/json");
        ctx.add_output(visual_payload["html_output"].asString(),
                       "visual-comparison.html", "text/html");
    }
    catch (const ApiError &error)
    {
        result["visual_error"] = error.what();
    }
    Json::Value report = result;
    report["report_version"] = 1;
    report["generated_at"] = now_iso8601();
    auto report_path = ctx.work_path("comparison-report.json");
    {
        std::ofstream out(report_path, std::ios::binary | std::ios::trunc);
        out << json_dump(report);
    }
    ctx.add_output(report_path, "comparison-report.json", "application/json");
    ctx.result = result;
}

void do_editor_export(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto overlay = ctx.params["overlay"];
    if (!overlay.isObject())
        throw ApiError(400, "invalid_overlay", "Missing editor overlay data");
    auto flattened = ctx.work_path("flat.pdf");
    run_tool(ctx, {"qpdf", "--flatten-rotation", ctx.input_path(0), "--",
                   flattened},
             180);
    Json::Value payload(Json::objectValue);
    payload["input"] = flattened;
    payload["output"] = ctx.work_path("edited.pdf");
    payload["pages"] = overlay["pages"];
    if (overlay.isMember("all"))
        payload["all"] = overlay["all"];
    if (overlay.isMember("sequence"))
        payload["sequence"] = overlay["sequence"];
    auto output = run_helper(ctx, "overlay.py", payload, 300);
    validate_pdf_output(ctx, payload["output"].asString());
    auto name = sanitize_filename(json_str(ctx.params, "name",
                                           stem_of(doc.name) + "-edited.pdf"));
    if (name.find('.') == std::string::npos)
        name += ".pdf";
    ctx.add_output(payload["output"].asString(), name, "application/pdf");
    try
    {
        ctx.result = json_parse(output);
    }
    catch (...)
    {
    }
}

void do_fill_forms(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto values = ctx.params["values"];
    if (!values.isObject() || values.empty())
        throw ApiError(400, "invalid_values", "Provide at least one field value");
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("filled.pdf");
    payload["values"] = values;
    auto output = run_helper(ctx, "secure.py", payload, 120, {"fill_forms"});
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-filled.pdf", "application/pdf");
    try
    {
        ctx.result = json_parse(output);
    }
    catch (...)
    {
    }
}


void do_flatten_forms(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("flattened.pdf");
    auto output = run_helper(ctx, "secure.py", payload, 180, {"flatten_forms"});
    validate_pdf_output(ctx, payload["output"].asString());
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-flattened.pdf", "application/pdf");
    try
    {
        ctx.result = json_parse(output);
    }
    catch (...)
    {
    }
}

void do_delete_annotations(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    const auto &items = ctx.params["items"];
    if (!items.isArray() || items.empty() || items.size() > 500)
        throw ApiError(400, "invalid_annotations",
                       "Select between 1 and 500 annotations");
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("annotations-removed.pdf");
    payload["items"] = items;
    auto output = run_helper(ctx, "annotations.py", payload, 180);
    validate_pdf_output(ctx, payload["output"].asString());
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-annotations-removed.pdf",
                   "application/pdf");
    try
    {
        ctx.result = json_parse(output);
    }
    catch (...)
    {
    }
}

void do_pdf_to_docx(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("converted.docx");
    payload["mode"] = json_str(ctx.params, "mode", "text");
    payload["pages"] = json_str(ctx.params, "pages", "");
    auto output = run_helper(ctx, "pdf_to_docx.py", payload, 900);
    ctx.add_output(payload["output"].asString(), stem_of(doc.name) + ".docx",
                   "application/vnd.openxmlformats-officedocument.wordprocessingml.document");
    try
    {
        ctx.result = json_parse(output);
    }
    catch (...)
    {
    }
}

void do_extract_tables(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto format = lower(json_str(ctx.params, "format", "csv"));
    if (format != "csv" && format != "xlsx" && format != "json" && format != "md")
        throw ApiError(400, "invalid_format",
                       "Format must be csv, xlsx, json or md");
    auto output_dir = ctx.work_path("tables");
    fs::create_directories(output_dir);
    ::chmod(output_dir.c_str(), 0700);
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output_dir"] = output_dir;
    payload["pages"] = json_str(ctx.params, "pages", "1-z");
    payload["format"] = format;
    payload["min_rows"] = static_cast<int>(json_int(ctx.params, "min_rows", 2));
    payload["min_columns"] =
        static_cast<int>(json_int(ctx.params, "min_columns", 2));
    auto output = run_helper(ctx, "tables.py", payload, 300);
    Json::Value parsed = json_parse(output);
    auto mime = format == "xlsx"
                    ? "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"
                : format == "json" ? "application/json"
                : format == "md"   ? "text/markdown"
                                   : "text/csv";
    Json::Value names(Json::arrayValue);
    std::error_code dir_ec;
    auto canonical_dir = fs::canonical(output_dir, dir_ec);
    if (parsed.isMember("files") && parsed["files"].isArray() && !dir_ec)
    {
        for (const auto &file : parsed["files"])
        {
            auto raw_path = file.asString();
            std::error_code st_ec;
            auto st = fs::symlink_status(raw_path, st_ec);
            if (st_ec || !fs::is_regular_file(st))
                continue;
            auto resolved = fs::canonical(raw_path, st_ec);
            if (st_ec || resolved.parent_path() != canonical_dir)
                continue;
            auto name = resolved.filename().string();
            ctx.add_output(resolved.string(), name, mime);
            names.append(name);
        }
    }
    if (names.empty())
        throw ApiError(422, "table_extraction_failed",
                       "No table files were produced");
    parsed.removeMember("files");
    parsed["output_names"] = names;
    ctx.result = parsed;
}

void do_repair(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto out = ctx.work_path("repaired.pdf");
    auto result = run_tool(ctx, {"qpdf", ctx.input_path(0), out}, 300, {}, true);
    std::error_code ec;
    if (!fs::exists(out, ec) || fs::file_size(out, ec) == 0)
        throw ApiError(422, "repair_failed", "The PDF could not be repaired");
    validate_pdf_output(ctx, out);
    ctx.add_output(out, stem_of(doc.name) + "-repaired.pdf", "application/pdf");
    ctx.result["repaired"] = true;
    ctx.result["source_errors"] = result.exit_code >= 2;
    ctx.result["page_count"] = pdf_page_count(ctx, out);
}

void do_linearize(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto out = ctx.work_path("linearized.pdf");
    run_tool(ctx, {"qpdf", "--linearize", ctx.input_path(0), out}, 300);
    validate_pdf_output(ctx, out);
    ctx.add_output(out, stem_of(doc.name) + "-linearized.pdf",
                   "application/pdf");
    ctx.result["linearized"] = true;
    ctx.result["page_count"] = pdf_page_count(ctx, out);
}

void do_pdfa(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto profile = lower(json_str(ctx.params, "profile", "2b"));
    if (profile != "2b" && profile != "1b" && profile != "3b")
        throw ApiError(400, "invalid_profile", "Unsupported PDF/A profile");
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("pdfa.pdf");
    payload["report"] = ctx.work_path("pdfa-validation.txt");
    payload["profile"] = profile;
    auto output = run_helper(ctx, "pdfa.py", payload, 600);
    validate_pdf_output(ctx, payload["output"].asString());
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-pdfa-" + profile + ".pdf",
                   "application/pdf");
    if (fs::exists(payload["report"].asString()) &&
        fs::file_size(payload["report"].asString()) > 0)
        ctx.add_output(payload["report"].asString(),
                       stem_of(doc.name) + "-pdfa-validation.txt",
                       "text/plain");
    try
    {
        ctx.result = json_parse(output);
    }
    catch (...)
    {
    }
}

void do_add_annotations(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    const auto &items = ctx.params["items"];
    if (!items.isArray() || items.empty() || items.size() > 200)
        throw ApiError(400, "invalid_annotations",
                       "Provide between 1 and 200 annotations");
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("annotated.pdf");
    payload["items"] = items;
    auto output = run_helper(ctx, "annotations.py", payload, 180, {"add"});
    validate_pdf_output(ctx, payload["output"].asString());
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-annotated.pdf", "application/pdf");
    try
    {
        ctx.result = json_parse(output);
    }
    catch (...)
    {
    }
}

void do_set_outline(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    const auto &outline = ctx.params["outline"];
    if (!outline.isArray() || outline.empty() || outline.size() > 500)
        throw ApiError(400, "invalid_outline", "Provide a non-empty outline");
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("outline.pdf");
    payload["outline"] = outline;
    auto output = run_helper(ctx, "outline.py", payload, 180);
    validate_pdf_output(ctx, payload["output"].asString());
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-bookmarks.pdf", "application/pdf");
    try
    {
        ctx.result = json_parse(output);
    }
    catch (...)
    {
    }
}

void do_nup(ProcessorContext &ctx, bool booklet)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path(booklet ? "booklet.pdf" : "nup.pdf");
    payload["mode"] = booklet ? "booklet" : "nup";
    payload["cols"] = static_cast<int>(json_int(ctx.params, "cols", 2));
    payload["rows"] = static_cast<int>(json_int(ctx.params, "rows", 2));
    payload["page_size"] = json_str(ctx.params, "page_size", "a4");
    payload["landscape"] = json_bool(ctx.params, "landscape", true);
    payload["margin_mm"] = static_cast<int>(json_int(ctx.params, "margin_mm", 8));
    payload["gap_mm"] = static_cast<int>(json_int(ctx.params, "gap_mm", 6));
    auto output = run_helper(ctx, "impose.py", payload, 300);
    validate_pdf_output(ctx, payload["output"].asString());
    auto suffix = booklet ? "-booklet.pdf" : "-nup.pdf";
    ctx.add_output(payload["output"].asString(), stem_of(doc.name) + suffix,
                   "application/pdf");
    try
    {
        ctx.result = json_parse(output);
    }
    catch (...)
    {
    }
}

void do_crop(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    int pages = pdf_page_count(ctx, ctx.input_path(0));
    auto spec = json_str(ctx.params, "pages", "1-z");
    parse_page_selection(spec, pages);
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output"] = ctx.work_path("cropped.pdf");
    payload["margin_mm"] = static_cast<int>(json_int(ctx.params, "margin_mm", 10));
    payload["pages"] = spec;
    auto output = run_helper(ctx, "crop.py", payload, 180);
    validate_pdf_output(ctx, payload["output"].asString());
    ctx.add_output(payload["output"].asString(),
                   stem_of(doc.name) + "-cropped.pdf", "application/pdf");
    try
    {
        ctx.result = json_parse(output);
    }
    catch (...)
    {
    }
}

void do_extract_attachments(ProcessorContext &ctx)
{
    if (ctx.inputs.size() != 1)
        throw ApiError(400, "one_input", "Select exactly one PDF");
    const auto &doc = ctx.inputs[0];
    require_pdf(doc);
    auto directory = ctx.work_path("attachments");
    fs::create_directories(directory);
    Json::Value payload(Json::objectValue);
    payload["input"] = ctx.input_path(0);
    payload["output_dir"] = directory;
    auto output = run_helper(ctx, "attachments.py", payload, 180);
    Json::Value parsed = Json::Value(Json::objectValue);
    try
    {
        parsed = json_parse(output);
    }
    catch (...)
    {
    }
    std::vector<std::string> files;
    std::error_code dir_ec;
    auto canonical_dir = fs::canonical(directory, dir_ec);
    if (parsed.isMember("files") && parsed["files"].isArray() && !dir_ec)
    {
        for (const auto &file : parsed["files"])
        {
            auto leaf = fs::path(file.asString()).filename().string();
            if (leaf.empty() || leaf == "." || leaf == "..")
                continue;
            auto candidate = directory + "/" + leaf;
            std::error_code st_ec;
            auto st = fs::symlink_status(candidate, st_ec);
            if (st_ec || !fs::is_regular_file(st))
                continue;
            auto resolved = fs::canonical(candidate, st_ec);
            if (st_ec || resolved.parent_path() != canonical_dir)
                continue;
            files.push_back(resolved.string());
        }
    }
    if (files.empty())
        throw ApiError(422, "no_attachments",
                       "No embedded attachments were found");
    auto archive = ctx.work_path("attachments.zip");
    zip_outputs(ctx, archive, files);
    ctx.add_output(archive, stem_of(doc.name) + "-attachments.zip",
                   "application/zip");
    ctx.result["attachments"] = static_cast<int>(files.size());
}

}  // namespace

std::string ProcessorContext::work_path(const std::string &name) const
{
    auto clean = sanitize_filename(name);
    if (clean.empty())
        clean = uuid4();
    return dir + "/" + clean;
}

void ProcessorContext::check_cancel()
{
    if (stop.load())
        throw JobCanceled(false);
    if (jobs.should_stop(job.id, job.lease_id))
        throw JobCanceled(true);
    if (std::chrono::steady_clock::now() > deadline)
        throw JobTimedOut();
}

int ProcessorContext::remaining_seconds(int requested) const
{
    auto remaining = std::chrono::duration_cast<std::chrono::seconds>(
                         deadline - std::chrono::steady_clock::now())
                         .count();
    if (remaining <= 0)
        throw JobTimedOut();
    return static_cast<int>(std::max<long long>(1, std::min<long long>(requested, remaining)));
}

void ProcessorContext::set_progress(int value)
{
    value = std::clamp(value, 0, 100);
    int mapped = progress_base + (value * progress_span) / 100;
    jobs.heartbeat(job.id, job.lease_id, std::clamp(mapped, 0, 99));
}

void ProcessorContext::add_output(const std::string &path,
                                  const std::string &name,
                                  const std::string &mime,
                                  const std::string &parent_id,
                                  const std::string &operation)
{
    if (outputs.size() >= kMaxOutputs)
        throw ApiError(400, "too_many_outputs", "Too many output files");
    if (!fs::exists(path) || fs::file_size(path) == 0)
        throw ApiError(422, "empty_output", "The operation produced an empty file");
    auto parent = parent_id.empty()
                      ? (inputs.empty() ? std::string{} : inputs.front().id)
                      : parent_id;
    auto op = operation.empty() ? job.kind : operation;
    outputs.push_back({path, sanitize_filename(name), mime, parent, op});
}

RunResult run_tool(ProcessorContext &ctx, const std::vector<std::string> &argv,
                   int timeout_seconds,
                   const std::vector<std::pair<std::string, std::string>> &env,
                   bool allow_failure, const std::string &stdin_data)
{
    ctx.check_cancel();
    RunOptions options;
    options.working_dir = ctx.dir;
    options.timeout_seconds = ctx.remaining_seconds(timeout_seconds);
    options.environment = env;
    options.stdin_data = stdin_data;
    options.cancel = [&ctx] {
        return ctx.stop.load() || ctx.jobs.should_stop(ctx.job.id, ctx.job.lease_id);
    };
    auto result = run_process(argv, options);
    if (result.canceled)
    {
        bool user = ctx.jobs.should_stop(ctx.job.id, ctx.job.lease_id);
        throw JobCanceled(user);
    }
    if (result.timed_out)
        throw JobTimedOut();
    if (result.spawn_failed)
        throw ApiError(500, "tool_missing", "A required document tool is unavailable");
    if (result.exit_code != 0 && !allow_failure)
    {
        LOG_WARN << "job " << ctx.job.id << " tool " << argv[0]
                 << " failed rc=" << result.exit_code << " "
                 << printable_error(result.err);
        throw ApiError(422, "processing_failed",
                       "The document operation failed");
    }
    return result;
}

std::string run_helper(ProcessorContext &ctx, const std::string &helper,
                       const Json::Value &payload, int timeout_seconds,
                       const std::vector<std::string> &args)
{
    auto path = ctx.config.helpers_dir + "/" + helper;
    if (!fs::exists(path))
        throw ApiError(500, "helper_missing", "A required helper is unavailable");
    std::vector<std::string> argv = {ctx.config.python_bin, path};
    for (const auto &arg : args)
        argv.push_back(arg);
    auto result = run_tool(ctx, argv, timeout_seconds,
                           {{"PYTHONUNBUFFERED", "1"}}, true,
                           json_dump(payload));
    if (result.exit_code != 0)
    {
        std::string detail = "Internal processing error";
        std::string code = "processing_failed";
        try
        {
            auto parsed = json_parse(result.out);
            if (parsed.isMember("detail") && parsed["detail"].isString())
                detail = printable_error(parsed["detail"].asString());
            if (parsed.isMember("error") && parsed["error"].isString())
                code = parsed["error"].asString();
        }
        catch (...)
        {
            detail = printable_error(result.err);
        }
        LOG_WARN << "job " << ctx.job.id << " helper " << helper
                 << " failed: " << printable_error(result.err);
        throw ApiError(422, code, detail);
    }
    return result.out;
}

Json::Value inspect_pdf(ProcessorContext &ctx, const std::string &path)
{
    const auto report = ctx.work_path("inspection.json");
    auto inspected = run_tool(
        ctx, {ctx.config.python_bin, ctx.config.helpers_dir + "/pdfinspect.py", path, report},
        60, {}, true);
    if (inspected.exit_code == 0)
    {
        try
        {
            auto analysis = json_parse(read_file_limited(report, 16 * 1024 * 1024));
            if (analysis.isObject())
                return analysis;
        }
        catch (const std::exception &)
        {
        }
    }
    return Json::Value(Json::objectValue);
}

int pdf_page_count(ProcessorContext &ctx, const std::string &path)
{
    auto info = run_tool(ctx, {"pdfinfo", path}, 60, {}, true);
    auto pages = parse_pdfinfo_pages(info.out);
    if (info.exit_code != 0 || pages.empty())
        throw ApiError(422, "invalid_pdf", "The PDF could not be read");
    try
    {
        return std::stoi(pages);
    }
    catch (...)
    {
        throw ApiError(422, "invalid_pdf", "The PDF could not be read");
    }
}

bool pdf_is_encrypted(ProcessorContext &ctx, const std::string &path)
{
    auto result = run_tool(ctx, {"qpdf", "--is-encrypted", path}, 60, {}, true);
    return result.exit_code == 0;
}

std::string output_stem(const Document &doc)
{
    return stem_of(doc.name);
}

Document virtual_output(ProcessorContext &ctx, const std::string &path,
                            const OutputFile &file, int step_index)
{
    std::error_code ec;
    auto relative = fs::relative(path, ctx.storage.root(), ec);
    if (ec || relative.empty() || relative.native().rfind("..", 0) == 0)
        throw ApiError(500, "workflow_storage",
                       "A workflow intermediate path is invalid");
    Document doc;
    doc.id = uuid4();
    doc.owner_id = ctx.job.owner_id;
    doc.name = file.name;
    doc.mime = file.mime;
    doc.size_bytes = static_cast<long long>(fs::file_size(path, ec));
    doc.storage_key = relative.generic_string();
    doc.kind = "output";
    doc.page_count = file.mime == "application/pdf"
                         ? pdf_page_count(ctx, path)
                         : 1;
    doc.status = "ready";
    doc.temporary = true;
    Json::Value analysis(Json::objectValue);
    analysis["generated"] = true;
    analysis["workflow_step"] = step_index;
    doc.analysis_json = json_dump(analysis);
    return doc;
}

void do_workflow(ProcessorContext &ctx)
{
    auto steps = ctx.params["steps"];
    auto plan = parse_workflow(steps, static_cast<int>(ctx.inputs.size()));
    std::vector<Document> current = ctx.inputs;
    Json::Value step_results(Json::arrayValue);
    int unit = 0;
    const int total_units = std::max(1, plan.operations);

    for (size_t index = 0; index < plan.steps.size(); ++index)
    {
        const auto &step = plan.steps[index];
        ctx.check_cancel();
        std::vector<Document> next;
        Json::Value names(Json::arrayValue);

        auto run_one = [&](const std::vector<Document> &inputs,
                           const std::string &dir_name) {
            Json::Value step_params = step.params;
            // Root execution already required confirmation; intermediate
            // documents are unsigned copies produced by the workflow.
            step_params["confirm_signatures"] = true;
            Job step_job = ctx.job;
            step_job.kind = step.kind;
            auto dir = ctx.work_path(dir_name);
            fs::create_directories(dir);
            ::chmod(dir.c_str(), 0700);
            ProcessorContext step_ctx{ctx.config,
                                      ctx.db,
                                      ctx.settings,
                                      ctx.storage,
                                      ctx.documents,
                                      ctx.jobs,
                                      step_job,
                                      step_params,
                                      inputs,
                                      dir,
                                      {},
                                      Json::Value(Json::objectValue),
                                      ctx.stop,
                                      ctx.deadline,
                                      ctx.secret};
            int base = 5 + (unit * 90) / total_units;
            int span = std::max(1, 90 / total_units);
            step_ctx.progress_base = base;
            step_ctx.progress_span = span;
            ++unit;
            process_job(step_ctx);
            if (step_ctx.outputs.size() != 1)
                throw ApiError(422, "workflow_output",
                               "A workflow step must produce exactly one PDF");
            auto &file = step_ctx.outputs.front();
            auto doc = virtual_output(step_ctx, file.path, file, static_cast<int>(index));
            next.push_back(std::move(doc));
            names.append(file.name);
        };

        if (step.mode == "each")
        {
            for (const auto &doc : current)
                run_one({doc}, "step-" + std::to_string(index) + "-" +
                                   std::to_string(next.size()));
        }
        else
        {
            run_one(current, "step-" + std::to_string(index));
        }

        if (next.empty())
            throw ApiError(422, "workflow_output", "The workflow produced no output");
        current = std::move(next);
        Json::Value step_result(Json::objectValue);
        step_result["index"] = static_cast<int>(index) + 1;
        step_result["kind"] = step.kind;
        step_result["mode"] = step.mode;
        step_result["status"] = "succeeded";
        step_result["outputs"] = names;
        step_results.append(step_result);
    }

    auto workflow_name = json_str(ctx.params, "workflow_name", "Workflow");
    for (const auto &doc : current)
        ctx.add_output(ctx.storage.path_for_key(doc.storage_key),
                       sanitize_filename(workflow_name + "-" + doc.name),
                       doc.mime, {},
                       plan.steps.empty() ? "workflow"
                                          : plan.steps.back().kind);
    ctx.result["workflow_id"] = json_str(ctx.params, "workflow_id", "");
    ctx.result["workflow_name"] = workflow_name;
    ctx.result["steps"] = step_results;
    ctx.result["partial"] = false;
}

void do_batch(ProcessorContext &ctx)
{
    auto kind = lower(trim(json_str(ctx.params, "kind")));
    if (!workflow_supports_batch(kind))
        throw ApiError(400, "unsupported_batch",
                       "This tool does not support batch processing");
    auto base_params = ctx.params["params"];
    if (!base_params.isNull() && !base_params.isObject())
        throw ApiError(400, "invalid_params", "Batch parameters must be an object");
    Json::Value items(Json::arrayValue);
    int succeeded = 0;
    int failed = 0;
    const int total = static_cast<int>(ctx.inputs.size());
    for (size_t index = 0; index < ctx.inputs.size(); ++index)
    {
        ctx.check_cancel();
        const auto &input = ctx.inputs[index];
        Json::Value step_params = base_params.isObject()
                                      ? base_params
                                      : Json::Value(Json::objectValue);
        step_params["confirm_signatures"] =
            json_bool(ctx.params, "confirm_signatures", false);
        Job step_job = ctx.job;
        step_job.kind = kind;
        auto dir = ctx.work_path("batch-" + std::to_string(index));
        fs::create_directories(dir);
        ::chmod(dir.c_str(), 0700);
        ProcessorContext step_ctx{ctx.config,
                                  ctx.db,
                                  ctx.settings,
                                  ctx.storage,
                                  ctx.documents,
                                  ctx.jobs,
                                  step_job,
                                  step_params,
                                  {input},
                                  dir,
                                  {},
                                  Json::Value(Json::objectValue),
                                  ctx.stop,
                                  ctx.deadline,
                                  ctx.secret};
        step_ctx.progress_base = 5 + (static_cast<int>(index) * 90) / std::max(1, total);
        step_ctx.progress_span = std::max(1, 90 / std::max(1, total));
        Json::Value item(Json::objectValue);
        item["document_id"] = input.id;
        item["name"] = input.name;
        try
        {
            process_job(step_ctx);
            if (step_ctx.outputs.empty())
                throw ApiError(422, "batch_output",
                               "The batch step produced no output");
            Json::Value outputs(Json::arrayValue);
            for (const auto &file : step_ctx.outputs)
            {
                ctx.add_output(file.path, file.name, file.mime, input.id, kind);
                outputs.append(file.name);
            }
            item["status"] = "succeeded";
            item["outputs"] = outputs;
            ++succeeded;
        }
        catch (const JobCanceled &)
        {
            throw;
        }
        catch (const JobTimedOut &)
        {
            throw;
        }
        catch (const ApiError &error)
        {
            item["status"] = "failed";
            item["error_code"] = error.code;
            item["error"] = printable_error(error.what());
            ++failed;
        }
        items.append(item);
    }
    ctx.result["kind"] = kind;
    ctx.result["succeeded"] = succeeded;
    ctx.result["failed"] = failed;
    ctx.result["partial"] = failed > 0 && succeeded > 0;
    ctx.result["items"] = items;
    if (succeeded == 0)
        throw ApiError(422, "batch_failed",
                       "No document in the batch could be processed");
}

void enforce_worker_feature(ProcessorContext &ctx, const std::string &kind)
{
    std::string flag;
    if (kind == "ocr" || kind == "scan_cleanup")
        flag = "ocr";
    else if (kind == "office_to_pdf" || kind == "pdf_to_docx")
        flag = "office_convert";
    else if (kind == "redact" || kind == "redact_search")
        flag = "redaction";
    else if (kind == "encrypt" || kind == "decrypt")
        flag = "encryption";
    else if (kind == "editor_export")
        flag = "editor";
    else if (kind == "compare")
        flag = "comparison";
    if (flag.empty())
        return;
    auto features =
        ctx.settings.get_json("features", Json::Value(Json::objectValue));
    if (features.isObject() && features[flag].isBool() &&
        !features[flag].asBool())
        throw ApiError(403, "feature_disabled",
                       "This feature is disabled on this server");
}

void process_job(ProcessorContext &ctx)
{
    if (ctx.job.kind != "analyze")
    {
        enforce_worker_feature(ctx, ctx.job.kind);
        for (const auto &doc : ctx.inputs)
        {
            if (ctx.job.kind == "repair_pdf" && is_pdf_mime(doc.mime) && doc.status == "error")
            {
                if (!json_bool(ctx.params, "confirm_signatures", false))
                    throw ApiError(409, "signature_confirmation_required",
                                   "Analysis could not check for digital signatures");
                continue;
            }
            if (doc.status == "error")
                throw ApiError(422, "document_error",
                               "One of the input documents is invalid");
            if (doc.status != "ready")
                throw ApiError(409, "document_not_ready",
                               "A document is still being analyzed");
        }
        enforce_signatures(ctx);
    }
    ctx.set_progress(5);

    const auto &kind = ctx.job.kind;
    if (kind == "analyze")
        analyze_document(ctx);
    else if (kind == "merge")
        do_merge(ctx);
    else if (kind == "split")
        do_split(ctx);
    else if (kind == "extract_pages" || kind == "remove_pages" ||
             kind == "reorder_pages" || kind == "reverse_pages" ||
             kind == "rotate_pages")
        do_page_operation(ctx);
    else if (kind == "workflow")
        do_workflow(ctx);
    else if (kind == "batch")
        do_batch(ctx);
    else if (kind == "organize")
        do_organize(ctx);
    else if (kind == "odd_even")
        do_odd_even(ctx);
    else if (kind == "insert_blank")
        do_insert_blank(ctx);
    else if (kind == "compress")
        do_compress(ctx);
    else if (kind == "images_to_pdf")
        do_images_to_pdf(ctx);
    else if (kind == "pdf_to_images")
        do_pdf_to_images(ctx);
    else if (kind == "pdf_to_text")
        do_pdf_to_text(ctx);
    else if (kind == "office_to_pdf")
        do_office_to_pdf(ctx);
    else if (kind == "ocr")
        do_ocr(ctx);
    else if (kind == "watermark")
        do_watermark(ctx);
    else if (kind == "page_numbers")
        do_page_numbers(ctx);
    else if (kind == "metadata_edit")
        do_metadata_edit(ctx);
    else if (kind == "metadata_strip")
        do_metadata_strip(ctx);
    else if (kind == "sanitize")
        do_sanitize(ctx);
    else if (kind == "encrypt")
        do_encrypt(ctx);
    else if (kind == "decrypt")
        do_decrypt(ctx);
    else if (kind == "redact")
        do_redact(ctx);
    else if (kind == "extract_images")
        do_extract_images(ctx);
    else if (kind == "remove_blank")
        do_remove_blank(ctx);
    else if (kind == "compare")
        do_compare(ctx);
    else if (kind == "editor_export")
        do_editor_export(ctx);
    else if (kind == "fill_forms")
        do_fill_forms(ctx);
    else if (kind == "flatten_forms")
        do_flatten_forms(ctx);
    else if (kind == "delete_annotations")
        do_delete_annotations(ctx);
    else if (kind == "pdf_to_docx")
        do_pdf_to_docx(ctx);
    else if (kind == "extract_tables")
        do_extract_tables(ctx);
    else if (kind == "repair_pdf")
        do_repair(ctx);
    else if (kind == "linearize_pdf")
        do_linearize(ctx);
    else if (kind == "pdfa")
        do_pdfa(ctx);
    else if (kind == "add_annotations")
        do_add_annotations(ctx);
    else if (kind == "set_outline")
        do_set_outline(ctx);
    else if (kind == "nup")
        do_nup(ctx, false);
    else if (kind == "booklet")
        do_nup(ctx, true);
    else if (kind == "crop_pages")
        do_crop(ctx);
    else if (kind == "extract_attachments")
        do_extract_attachments(ctx);
    else if (kind == "split_bookmarks" || kind == "split_size")
    {
        if (ctx.inputs.size() != 1)
            throw ApiError(400, "one_input", "Select exactly one PDF");
        const auto &doc = ctx.inputs[0];
        require_pdf(doc);
        auto outdir = ctx.work_path("smart-split");
        fs::create_directories(outdir);
        ::chmod(outdir.c_str(), 0700);
        Json::Value payload(Json::objectValue);
        payload["input"] = ctx.input_path(0);
        payload["output_dir"] = outdir;
        std::string mode = kind == "split_bookmarks" ? "bookmarks" : "size";
        if (kind == "split_bookmarks")
            payload["level"] = static_cast<int>(json_int(ctx.params, "level", 1));
        else
            payload["target_bytes"] = Json::Value::Int64(json_int(ctx.params, "target_bytes", 10LL * 1024 * 1024));
        auto output = run_helper(ctx, "split_smart.py", payload, 300, {mode});
        Json::Value parsed = json_parse(output);
        std::error_code dir_ec;
        auto canonical_dir = fs::canonical(outdir, dir_ec);
        int produced = 0;
        if (parsed.isMember("files") && parsed["files"].isArray() && !dir_ec)
        {
            for (const auto &item : parsed["files"])
            {
                auto raw_path = json_str(item, "path");
                auto name = sanitize_filename(json_str(item, "name", "part.pdf"));
                std::error_code st_ec;
                auto st = fs::symlink_status(raw_path, st_ec);
                if (st_ec || !fs::is_regular_file(st))
                    continue;
                auto resolved = fs::canonical(raw_path, st_ec);
                if (st_ec || resolved.parent_path() != canonical_dir)
                    continue;
                validate_pdf_output(ctx, resolved.string());
                ctx.add_output(resolved.string(), name, "application/pdf");
                ++produced;
            }
        }
        if (produced == 0)
            throw ApiError(422, "split_failed", "No PDF parts were created");
        parsed.removeMember("files");
        ctx.result = parsed;
    }
    else if (kind == "scan_cleanup")
    {
        if (ctx.inputs.size() != 1)
            throw ApiError(400, "one_input", "Select exactly one document");
        const auto &doc = ctx.inputs[0];
        if (!is_pdf_mime(doc.mime) && !is_image_mime(doc.mime))
            throw ApiError(400, "not_scannable", "Scan cleanup accepts PDFs and images");
        Json::Value payload(Json::objectValue);
        payload["input"] = ctx.input_path(0);
        payload["output"] = ctx.work_path("cleaned.pdf");
        payload["is_image"] = is_image_mime(doc.mime);
        payload["mode"] = lower(json_str(ctx.params, "mode", "grayscale"));
        payload["auto_crop"] = json_bool(ctx.params, "auto_crop", false);
        payload["ocr"] = json_bool(ctx.params, "ocr", false);
        payload["dpi"] = static_cast<int>(json_int(ctx.params, "dpi", 200));
        auto output = run_helper(ctx, "scan_cleanup.py", payload, 480);
        validate_pdf_output(ctx, payload["output"].asString());
        ctx.add_output(payload["output"].asString(),
                       stem_of(doc.name) + "-cleaned.pdf", "application/pdf");
        try
        {
            ctx.result = json_parse(output);
        }
        catch (...)
        {
        }
    }
    else if (kind == "redact_search")
    {
        if (ctx.inputs.size() != 1)
            throw ApiError(400, "one_input", "Select exactly one PDF");
        const auto &doc = ctx.inputs[0];
        require_pdf(doc);
        Json::Value payload(Json::objectValue);
        payload["input"] = ctx.input_path(0);
        if (ctx.params.isMember("terms") && ctx.params["terms"].isArray())
            payload["terms"] = ctx.params["terms"];
        if (ctx.params.isMember("patterns") && ctx.params["patterns"].isArray())
            payload["patterns"] = ctx.params["patterns"];
        auto output = run_helper(ctx, "pii_search.py", payload, 180);
        try
        {
            ctx.result = json_parse(output);
        }
        catch (...)
        {
            throw ApiError(422, "redact_search_failed", "Search returned invalid data");
        }
    }
    else
        throw ApiError(400, "unknown_job", "Unknown job type");
    ctx.check_cancel();
    ctx.set_progress(100);
}

}  // namespace df
