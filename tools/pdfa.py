#!/usr/bin/env python3
"""Convert a PDF to PDF/A-1b, PDF/A-2b or PDF/A-3b and validate with veraPDF.

Conversion success is reported separately from validation success. If the
validator is unavailable the result says so; it never claims conformance.
"""
import json
import os
import re
import subprocess
import sys
import tempfile

import pikepdf

_TOOL_DIR = os.path.dirname(os.path.abspath(__file__))
if _TOOL_DIR not in sys.path:
    sys.path.insert(0, _TOOL_DIR)

from safe_xml import ParseError, parse_xml

VERAPDF = os.environ.get("DOCFORGE_VERAPDF", "/opt/docforge/verapdf/verapdf")


def run(argv, timeout=300):
    env = os.environ.copy()
    if os.path.basename(argv[0]).startswith("verapdf"):
        tmpdir = tempfile.gettempdir()
        env["JAVA_TOOL_OPTIONS"] = (
            f"-Xmx512m -XX:CompressedClassSpaceSize=256m -Djava.io.tmpdir={tmpdir}"
        )
    return subprocess.run(
        argv, capture_output=True, text=True, timeout=timeout, env=env
    )


def validator_version():
    if not os.path.exists(VERAPDF):
        return ""
    return "veraPDF"


def parse_verapdf_xml(xml_text):
    try:
        root = parse_xml(xml_text, max_bytes=8 * 1024 * 1024)
    except ValueError:
        return None, ["unexpected XML declaration in validator output"]
    except ParseError:
        return None, ["could not parse validator output"]
    reports = [el for el in root.iter() if el.tag.endswith("validationReport")]
    if not reports:
        return None, ["validator did not emit a validationReport"]
    all_compliant = True
    failures = []
    for report in reports:
        if report.attrib.get("isCompliant") != "true":
            all_compliant = False
        for rule in report.iter():
            if rule.tag.endswith("rule") and rule.attrib.get("status") == "failed":
                clause = rule.attrib.get("clause", "")
                test_num = rule.attrib.get("testNumber", "")
                desc = ""
                for child in rule:
                    if child.tag.endswith("description") and child.text:
                        desc = child.text.strip()[:160]
                        break
                failures.append(f"FAIL {clause}-{test_num}: {desc}")
                if len(failures) >= 50:
                    break
    return all_compliant, failures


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
        "gs", "-q", "-dSAFER", "-dNOPAUSE", "-dBATCH", "-dPDFSTOPONERROR",
        f"-dPDFA={profile[0]}", "-dPDFACompatibilityPolicy=1",
        "-sDEVICE=pdfwrite", "-sColorConversionStrategy=UseDeviceIndependentColor",
        "-sProcessColorModel=DeviceRGB", f"-sOutputFile={output}", "--", source,
    ]
    result = run(gs_args, timeout=300)
    if result.returncode != 0 or not os.path.exists(output) or os.path.getsize(output) < 100:
        raise ValueError(
            "Ghostscript conversion failed: "
            + (result.stderr or result.stdout or "unknown error")[:300]
        )
    warnings_list = [
        line.strip()[:200]
        for line in ((result.stderr or "") + "\n" + (result.stdout or "")).splitlines()
        if any(tok in line.lower() for tok in ("warning", "removed", "cannot", "pdfa"))
    ][:20]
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
        "warnings": warnings_list,
    }
    text = "veraPDF is unavailable. The converted document has not been validated.\n"
    try:
        version = validator_version()
        outcome["validator"] = version
        check = run([VERAPDF, "-f", profile, "--format", "xml", output], timeout=240) if version else None
    except subprocess.TimeoutExpired:
        check = None
        outcome["validation"] = "timed_out"
        text = "veraPDF exceeded its validation time limit. No conformance result is available.\n"
    except OSError as exc:
        check = None
        outcome["validation"] = "error"
        text = f"veraPDF could not be executed: {exc}\n"
    if check is not None:
        raw_out = check.stdout or ""
        raw_err = check.stderr or ""
        if "<validationReport" in raw_out or raw_out.lstrip().startswith("<?xml"):
            passed, failures = parse_verapdf_xml(raw_out)
            if passed is None:
                outcome["validation"] = "error"
                outcome["failures"] = failures
                header = f"ERROR PDF/A-{profile} validator output could not be parsed\n"
            elif passed and check.returncode == 0:
                outcome["validation"] = "passed"
                outcome["validated_profile"] = f"PDF/A-{profile}"
                header = f"PASS PDF/A-{profile}\n"
            else:
                outcome["validation"] = "failed"
                outcome["failures"] = failures
                header = f"FAIL PDF/A-{profile}\n" + "\n".join(failures) + "\n"
            text = header + raw_out + (("\n" + raw_err) if raw_err else "")
        else:
            combined = raw_out + raw_err
            outcome["validation"] = "failed"
            outcome["failures"] = [
                line.strip()
                for line in combined.splitlines()
                if line.startswith("FAIL") or line.startswith("ERROR")
            ][:50]
            text = combined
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
