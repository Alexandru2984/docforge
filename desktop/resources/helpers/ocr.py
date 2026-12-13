#!/usr/bin/env python3
"""Local OCR through OCRmyPDF in the project helper environment."""
import json
import os
import subprocess
import sys


def main():
    with open(sys.argv[1], "r", encoding="utf-8") as handle:
        plan = json.load(handle)
    source = plan["input"]
    output = plan["output"]
    languages = str(plan.get("languages") or "eng").strip() or "eng"
    mode = str(plan.get("mode") or "skip").lower()
    mode_arg = {
        "skip": "--skip-text",
        "redo": "--redo-ocr",
        "force": "--force-ocr",
    }.get(mode)
    if mode_arg is None:
        raise ValueError("unsupported OCR mode")
    argv = [
        sys.executable, "-m", "ocrmypdf",
        mode_arg, "-l", languages,
        "--output-type", "pdf",
        "--jobs", str(max(1, min(2, int(plan.get("jobs", 1) or 1)))),
        "--optimize", "1",
    ]
    if plan.get("deskew", True):
        argv.append("--deskew")
    if plan.get("rotate", True):
        argv.extend(["--rotate-pages", "--rotate-pages-threshold", "2"])
    if plan.get("clean", False):
        argv.extend(["--clean", "--remove-background"])
    argv.extend([source, output])
    result = subprocess.run(argv, capture_output=True, text=True, timeout=900)
    if result.returncode != 0 or not os.path.exists(output) or os.path.getsize(output) < 100:
        raise RuntimeError((result.stderr or result.stdout or "OCR failed")[:400])
    outputs = [output]
    sidecar = plan.get("sidecar")
    if sidecar:
        text = subprocess.run(
            ["pdftotext", output, "-"], capture_output=True, text=True,
            timeout=120,
        )
        if text.returncode != 0:
            raise RuntimeError("text sidecar extraction failed")
        with open(sidecar, "w", encoding="utf-8") as handle:
            handle.write(text.stdout)
        outputs.append(sidecar)
    print(json.dumps({"ok": True, "outputs": outputs, "languages": languages,
                      "mode": mode}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": "ocr_failed", "detail": str(exc)[:400]}))
        sys.exit(1)
