#!/usr/bin/env python3
"""Extract embedded PDF attachments into individual files.

Reads JSON from stdin: {"input","output_dir"}
Writes a JSON list of extracted filenames to stdout.
"""
import json
import os
import re
import sys

import pikepdf


def safe_name(value):
    value = str(value or "attachment")
    value = re.sub(r"[\x00-\x1f/\\:*?\"<>|]+", "_", value)
    value = value.strip(". ")
    return value[:160] or "attachment"


def main():
    payload = json.load(sys.stdin)
    target = payload["output_dir"]
    os.makedirs(target, exist_ok=True)
    extracted = []
    with pikepdf.open(payload["input"]) as pdf:
        try:
            attachments = pdf.attachments
        except Exception:
            attachments = {}
        for name, attachment in attachments.items():
            try:
                data = attachment.get_file().read_bytes()
            except Exception:
                continue
            filename = safe_name(name)
            candidate = os.path.join(target, filename)
            counter = 2
            while os.path.exists(candidate):
                stem, ext = os.path.splitext(filename)
                candidate = os.path.join(target, f"{stem}-{counter}{ext}")
                counter += 1
            with open(candidate, "wb") as handle:
                handle.write(data)
            extracted.append(os.path.basename(candidate))
    print(json.dumps({"ok": True, "files": extracted}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "attachment_extract_failed",
                          "detail": str(exc)[:300]}))
        sys.exit(1)
