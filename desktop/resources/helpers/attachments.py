#!/usr/bin/env python3
"""Inspect, extract, add or remove embedded PDF attachments.

Reads JSON from stdin:
  {"action": "extract", "input", "output_dir", "names": [...]}
  {"action": "add", "input", "output", "files": [...], "replace": false}
  {"action": "remove", "input", "output", "names": [...]}
Attachment names are untrusted and sanitized before extraction.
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


def attachment_info(attachment):
    info = {"size": 0, "mime": "", "description": ""}
    try:
        data = attachment.get_file().read_bytes()
        info["size"] = len(data)
    except Exception:
        pass
    try:
        info["mime"] = str(attachment.get("/F", "") or "")
    except Exception:
        pass
    try:
        info["description"] = str(attachment.get("/Desc", "") or "")
    except Exception:
        pass
    return info


def extract(payload):
    target = payload["output_dir"]
    os.makedirs(target, exist_ok=True)
    requested = {str(name) for name in payload.get("names") or []}
    extracted = []
    with pikepdf.open(payload["input"]) as pdf:
        try:
            attachments = pdf.attachments
        except Exception:
            attachments = {}
        for name, attachment in attachments.items():
            if requested and name not in requested:
                continue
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
    print(json.dumps({"ok": True, "action": "extract", "files": extracted}))
    return 0


def add(payload):
    files = [str(path) for path in payload.get("files") or []]
    if not files:
        raise ValueError("no attachment files were selected")
    replace = bool(payload.get("replace", False))
    added = []
    with pikepdf.open(payload["input"]) as pdf:
        for path in files:
            if not os.path.isfile(path):
                raise ValueError("attachment source is missing: " + os.path.basename(path))
            name = safe_name(os.path.basename(path))
            if name in pdf.attachments and not replace:
                raise ValueError("an attachment with this name already exists: " + name)
            with open(path, "rb") as handle:
                data = handle.read()
            pdf.attachments[name] = pikepdf.AttachedFileSpec(
                pdf, data, filename=name,
                mime_type=str(payload.get("mime") or ""),
                description=str(payload.get("description") or ""),
            )
            added.append(name)
        pdf.save(payload["output"], object_stream_mode=pikepdf.ObjectStreamMode.generate,
                 compress_streams=True)
    print(json.dumps({"ok": True, "action": "add", "added": added,
                      "outputs": [payload["output"]]}))
    return 0


def remove(payload):
    names = [safe_name(name) for name in payload.get("names") or []]
    if not names:
        raise ValueError("select at least one attachment")
    removed = []
    with pikepdf.open(payload["input"]) as pdf:
        for name in names:
            if name not in pdf.attachments:
                raise ValueError("attachment not found: " + name)
            del pdf.attachments[name]
            removed.append(name)
        pdf.save(payload["output"], object_stream_mode=pikepdf.ObjectStreamMode.generate,
                 compress_streams=True)
    print(json.dumps({"ok": True, "action": "remove", "removed": removed,
                      "outputs": [payload["output"]]}))
    return 0


def main():
    if len(sys.argv) > 1:
        with open(sys.argv[1], "r", encoding="utf-8") as handle:
            payload = json.load(handle)
    else:
        payload = json.load(sys.stdin)
    action = str(payload.get("action") or "extract").lower()
    if action == "extract":
        return extract(payload)
    if action == "add":
        return add(payload)
    if action == "remove":
        return remove(payload)
    raise ValueError("unsupported attachment action")


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": "attachment_failed",
                          "detail": str(exc)[:300]}))
        sys.exit(1)
