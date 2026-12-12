#!/usr/bin/env python3
"""Convert a PDF to PDF/A-1b, PDF/A-2b or PDF/A-3b and validate with veraPDF.

Conversion success is reported separately from validation success. If the
validator is unavailable the result says so; it never claims conformance.
"""
import json
import os
import subprocess
import sys

import pikepdf

VERAPDF = os.environ.get("DOCFORGE_VERAPDF", "/opt/docforge/verapdf/verapdf")


def run(argv, timeout=300):
    env = os.environ.copy()
    if os.path.basename(argv[0]).startswith("verapdf"):
        env["JAVA_TOOL_OPTIONS"] = (
            "-Xmx512m -XX:CompressedClassSpaceSize=256m"
        )
    return subprocess.run(
        argv, capture_output=True, text=True, timeout=timeout, env=env
    )


def validator_version():
    if not os.path.exists(VERAPDF):
        return ""
    result = run([VERAPDF, "--version"], timeout=20)
    if result.returncode != 0:
        return ""
    for line in (result.stdout or "").splitlines():
        if line.startswith("veraPDF"):
            return line.strip()
    return ""


def main():
    payload = json.load(sys.stdin)
    source = payload["input"]
    output = payload["output"]
    report = payload.get("report", "")
    profile = str(payload.get("profile", "2b"))
    if profile not in ("2b", "1b", "3b"):
        raise ValueError("unsupported PDF/A profile")
    try:
        with pikepdf.open(source) as pdf:
            if pdf.is_encrypted:
                raise ValueError("Decrypt the PDF before converting it to PDF/A")
            source_pages = len(pdf.pages)
    except pikepdf.PasswordError as exc:
        raise ValueError("Decrypt the PDF before converting it to PDF/A") from exc

    gs_args = [
        "gs", "-q", "-dNOPAUSE", "-dBATCH", "-dPDFSTOPONERROR", f"-dPDFA={profile[0]}",
        "-dPDFACompatibilityPolicy=1", "-sDEVICE=pdfwrite",
        "-sColorConversionStrategy=UseDeviceIndependentColor",
        "-sProcessColorModel=DeviceRGB", f"-sOutputFile={output}", source,
    ]
    result = run(gs_args, timeout=300)
    if result.returncode != 0 or not os.path.exists(output) or os.path.getsize(output) < 100:
        raise ValueError(
            "Ghostscript conversion failed: "
            + (result.stderr or result.stdout or "unknown error")[:300]
        )
    with pikepdf.open(output) as converted:
        if source_pages == 0 or len(converted.pages) != source_pages or converted.is_encrypted:
            raise ValueError("Ghostscript did not produce the expected unencrypted pages")

    outcome = {
        "ok": True,
        "conversion": "succeeded",
        "profile": f"PDF/A-{profile}",
        "validation": "unavailable",
        "validator": "",
        "failures": [],
    }
    text = "veraPDF is unavailable. The converted document has not been validated.\n"
    try:
        version = validator_version()
        outcome["validator"] = version
        check = run([VERAPDF, "-f", profile, "--format", "text", output], timeout=240) if version else None
    except subprocess.TimeoutExpired:
        check = None
        outcome["validation"] = "timed_out"
        text = "veraPDF exceeded its validation time limit. No conformance result is available.\n"
    except OSError:
        check = None
    if check is not None:
        text = (check.stdout or "") + (check.stderr or "")
        passed = any(
            line.startswith("PASS ") for line in text.splitlines()
        ) and check.returncode == 0
        outcome["validation"] = "passed" if passed else "failed"
        if not passed:
            outcome["failures"] = [
                line.strip()
                for line in text.splitlines()
                if line.startswith("FAIL") or line.startswith("ERROR")
            ][:50]
        if passed:
            outcome["validated_profile"] = f"PDF/A-{profile}"
    if report:
        with open(report, "w", encoding="utf-8") as handle:
            handle.write(text)
    print(json.dumps(outcome))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "pdfa_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
