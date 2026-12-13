#!/usr/bin/env python3
"""Run a bundled web-derived helper with a plan file on stdin.

Usage: run_web_tool.py <plan.json> <tool.py> [tool arguments...]
The tool keeps its existing stdin/stdout JSON contract; this wrapper only
bridges the desktop job's plan-file invocation and bounded subprocess rules.
"""
import json
import os
import subprocess
import sys

TOOLS = {
    "attachments.py", "compare_text.py", "impose.py", "pdf_to_docx.py",
    "pdfa.py", "redact.py", "secure.py", "tables.py", "visualdiff.py",
}


def main():
    if len(sys.argv) < 3:
        print(json.dumps({"ok": False, "error": "usage"}))
        return 2
    plan_path = sys.argv[1]
    tool = sys.argv[2]
    extra = sys.argv[3:]
    if tool not in TOOLS:
        print(json.dumps({"ok": False, "error": "unsupported document tool"}))
        return 2
    tool_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), tool)
    if not os.path.isfile(tool_path):
        print(json.dumps({"ok": False, "error": "missing tool: " + tool}))
        return 2
    with open(plan_path, "rb") as handle:
        result = subprocess.run(
            [sys.executable, "-B", "-s", tool_path, *extra],
            stdin=handle, timeout=900,
        )
    return result.returncode


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": str(exc)[:300]}))
        sys.exit(1)
