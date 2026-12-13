#!/usr/bin/env python3
"""Independently validate an existing PDF with veraPDF."""
import json
import os
import subprocess
import sys

import pdfa


def main():
    with open(sys.argv[1], "r", encoding="utf-8") as handle:
        payload = json.load(handle)
    source = payload["input"]
    profile = str(payload.get("profile", "2b"))
    if profile not in ("1b", "2b", "3b"):
        raise ValueError("unsupported PDF/A profile")
    if not os.path.exists(pdfa.VERAPDF):
        raise RuntimeError(
            "veraPDF is unavailable. Install an official project-scoped "
            "validator or set DOCFORGE_VERAPDF.")
    version = pdfa.validator_version()
    if not version:
        raise RuntimeError("veraPDF did not report a version")
    result = subprocess.run(
        [pdfa.VERAPDF, "-f", profile, "--format", "text", source],
        capture_output=True, text=True, timeout=300,
        env={**os.environ,
             "JAVA_TOOL_OPTIONS": "-Xmx512m -XX:CompressedClassSpaceSize=256m"},
    )
    text = (result.stdout or "") + (result.stderr or "")
    passed = result.returncode == 0 and any(
        line.startswith("PASS ") for line in text.splitlines())
    failures = [
        line.strip() for line in text.splitlines()
        if line.startswith("FAIL") or line.startswith("ERROR")
    ][:100]
    report = payload.get("report", "")
    if report:
        with open(report, "w", encoding="utf-8") as handle:
            handle.write(text)
    print(json.dumps({
        "ok": True,
        "validation": "passed" if passed else "failed",
        "validator": version,
        "profile": "PDF/A-" + profile,
        "failures": failures,
        "report": report,
        "exit_code": result.returncode,
    }, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": "validation_failed",
                          "detail": str(exc)[:400]}))
        sys.exit(1)
