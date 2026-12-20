#include "core/workflow_spec.h"

#include <algorithm>
#include <set>

#include "core/json.h"
#include "core/util.h"

namespace df {
namespace {

const std::vector<WorkflowStepCapability> kCapabilities = {
    {"merge", false, true, 2, 20, "pdf"},
    {"images_to_pdf", false, true, 1, 20, "images"},
    {"ocr", true, false, 1, 1, "pdf"},
    {"rotate_pages", true, false, 1, 1, "pdf"},
    {"reverse_pages", true, false, 1, 1, "pdf"},
    {"remove_blank", true, false, 1, 1, "pdf"},
    {"compress", true, false, 1, 1, "pdf"},
    {"watermark", true, false, 1, 1, "pdf"},
    {"page_numbers", true, false, 1, 1, "pdf"},
    {"metadata_edit", true, false, 1, 1, "pdf"},
    {"metadata_strip", true, false, 1, 1, "pdf"},
    {"sanitize", true, false, 1, 1, "pdf"},
    {"crop_pages", true, false, 1, 1, "pdf"},
    {"nup", true, false, 1, 1, "pdf"},
    {"booklet", true, false, 1, 1, "pdf"},
    {"insert_blank", true, false, 1, 1, "pdf"},
    {"extract_pages", true, false, 1, 1, "pdf"},
    {"remove_pages", true, false, 1, 1, "pdf"},
    {"reorder_pages", true, false, 1, 1, "pdf"},
    {"fill_forms", true, false, 1, 1, "pdf"},
    {"flatten_forms", true, false, 1, 1, "pdf"},
    {"repair_pdf", true, false, 1, 1, "pdf"},
    {"linearize_pdf", true, false, 1, 1, "pdf"},
    {"pdfa", true, false, 1, 1, "pdf"},
    {"organize", true, false, 1, 1, "pdf"},
    {"scan_cleanup", true, false, 1, 1, "pdf"},
    {"office_to_pdf", true, false, 1, 1, "office"},
};

}  // namespace

const std::vector<WorkflowStepCapability> &workflow_capabilities()
{
    return kCapabilities;
}

const WorkflowStepCapability *workflow_capability(const std::string &kind)
{
    auto it = std::find_if(kCapabilities.begin(), kCapabilities.end(),
                           [&](const auto &item) { return item.kind == kind; });
    return it == kCapabilities.end() ? nullptr : &*it;
}

bool workflow_supports_batch(const std::string &kind)
{
    auto capability = workflow_capability(kind);
    return capability && capability->each;
}

WorkflowSpec parse_workflow(const Json::Value &steps, int initial_inputs,
                            int max_steps, int max_operations)
{
    if (!steps.isArray() || steps.empty())
        throw ApiError(400, "invalid_workflow",
                       "A workflow needs at least one step");
    if (static_cast<int>(steps.size()) > max_steps)
        throw ApiError(400, "invalid_workflow",
                       "The workflow exceeds the step limit");
    if (initial_inputs < 1 || initial_inputs > 20)
        throw ApiError(400, "invalid_workflow",
                       "Select between 1 and 20 input documents");

    static const std::set<std::string> forbidden_params = {
        "password", "document_password", "temporary", "confirm_signatures",
        "workflow_id", "folder_id"};

    WorkflowSpec plan;
    plan.initial_inputs = initial_inputs;
    int current = initial_inputs;
    for (size_t index = 0; index < steps.size(); ++index)
    {
        const auto &value = steps[static_cast<Json::ArrayIndex>(index)];
        if (!value.isObject())
            throw ApiError(400, "invalid_workflow",
                           "Every workflow step must be an object");
        WorkflowStep step;
        step.kind = lower(trim(json_str(value, "kind")));
        auto capability = workflow_capability(step.kind);
        if (!capability)
            throw ApiError(400, "invalid_workflow",
                           "Unsupported workflow step: " + step.kind);

        step.mode = lower(trim(json_str(value, "mode")));
        if (step.mode.empty())
            step.mode = capability->each ? "each" : "combined";
        if (step.mode != "each" && step.mode != "combined")
            throw ApiError(400, "invalid_workflow",
                           "Step mode must be each or combined");
        if (step.mode == "each" && !capability->each)
            throw ApiError(400, "invalid_workflow",
                           step.kind + " cannot run independently per document");
        if (step.mode == "combined" && !capability->combined)
            throw ApiError(400, "invalid_workflow",
                           step.kind + " cannot combine multiple documents");

        if (index > 0 &&
            (step.kind == "office_to_pdf" || step.kind == "images_to_pdf"))
            throw ApiError(400, "invalid_workflow",
                           step.kind + " must be the first workflow step");

        if (value.isMember("params"))
        {
            if (!value["params"].isObject())
                throw ApiError(400, "invalid_workflow",
                               "Step parameters must be an object");
            step.params = value["params"];
            for (const auto &name : step.params.getMemberNames())
                if (forbidden_params.count(name))
                    throw ApiError(400, "invalid_workflow",
                                   "Step parameter is not allowed: " + name);
            auto serialized = json_dump(step.params);
            if (serialized.size() > 256 * 1024)
                throw ApiError(413, "workflow_too_large",
                               "Step parameters are too large");
        }

        if (step.mode == "each")
        {
            if (current < 1 || capability->min_inputs > 1)
                throw ApiError(400, "invalid_workflow",
                               step.kind + " cannot run in each mode");
            plan.operations += current;
        }
        else
        {
            if (current < capability->min_inputs ||
                current > capability->max_inputs)
                throw ApiError(400, "invalid_workflow",
                               step.kind + " expects " +
                                   std::to_string(capability->min_inputs) +
                                   " to " +
                                   std::to_string(capability->max_inputs) +
                                   " input documents");
            plan.operations += 1;
            current = 1;
        }
        if (plan.operations > max_operations)
            throw ApiError(400, "invalid_workflow",
                           "The workflow exceeds the operation limit");
        plan.steps.push_back(std::move(step));
    }
    return plan;
}

Json::Value workflow_capabilities_json()
{
    Json::Value out(Json::arrayValue);
    for (const auto &capability : kCapabilities)
    {
        Json::Value item(Json::objectValue);
        item["kind"] = capability.kind;
        item["each"] = capability.each;
        item["combined"] = capability.combined;
        item["min_inputs"] = capability.min_inputs;
        item["max_inputs"] = capability.max_inputs;
        item["input"] = capability.input;
        item["batch"] = capability.each;
        out.append(item);
    }
    return out;
}

}  // namespace df
