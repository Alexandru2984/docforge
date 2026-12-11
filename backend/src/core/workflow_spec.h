#pragma once

#include <string>
#include <vector>

#include <json/json.h>

namespace df {

struct WorkflowStep
{
    std::string kind;
    std::string mode{"each"};
    Json::Value params{Json::objectValue};
};

struct WorkflowSpec
{
    std::vector<WorkflowStep> steps;
    int operations{0};
    int initial_inputs{0};
};

struct WorkflowStepCapability
{
    std::string kind;
    bool each{false};
    bool combined{false};
    int min_inputs{1};
    int max_inputs{1};
    std::string input{"pdf"};
};

const std::vector<WorkflowStepCapability> &workflow_capabilities();
const WorkflowStepCapability *workflow_capability(const std::string &kind);
bool workflow_supports_batch(const std::string &kind);

// Parses and validates a workflow step array. The plan is simulated against the
// number of selected documents; incompatible step modes, excessive operations
// and unsupported kinds are rejected. Step parameters are validated again by
// the worker, but obvious size/secret violations are rejected here.
WorkflowSpec parse_workflow(const Json::Value &steps, int initial_inputs,
                            int max_steps = 10, int max_operations = 30);

Json::Value workflow_capabilities_json();

}  // namespace df
