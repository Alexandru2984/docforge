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


def main():
    if len(sys.argv) < 3:
        print(json.dumps({"ok": False, "error": "usage"}))
        return 2
    plan_path = sys.argv[1]
    tool = sys.argv[2]
    extra = sys.argv[3:]
    tool_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), tool)
    if not os.path.isfile(tool_path):
        print(json.dumps({"ok": False, "error": "missing tool: " + tool}))
        return 2
    with open(plan_path, "r", encoding="utf-8") as handle:
        payload = json.load(handle)
    result = subprocess.run(
        [sys.executable, tool_path, *extra],
        input=json.dumps(payload).encode("utf-8"),
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        timeout=900,
    )
    sys.stdout.buffer.write(result.stdout)
    sys.stdout.buffer.flush()
    if result.stderr:
        sys.stderr.buffer.write(result.stderr)
        sys.stderr.buffer.flush()
    return result.returncode


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": str(exc)[:300]}))
        sys.exit(1)
