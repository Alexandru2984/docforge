#!/usr/bin/env python3
"""Create a ZIP archive from already validated batch outputs."""
import json
import os
import sys
import zipfile


def main():
    with open(sys.argv[1], "r", encoding="utf-8") as handle:
        payload = json.load(handle)
    destination = payload["output"]
    files = [str(item) for item in payload.get("files") or []]
    if not files:
        raise ValueError("no files to archive")
    used = set()
    with zipfile.ZipFile(destination, "w", compression=zipfile.ZIP_DEFLATED,
                         compresslevel=6) as archive:
        for path in files:
            if not os.path.isfile(path):
                continue
            name = os.path.basename(path)
            stem, ext = os.path.splitext(name)
            candidate = name
            counter = 2
            while candidate in used:
                candidate = f"{stem}-{counter}{ext}"
                counter += 1
            used.add(candidate)
            archive.write(path, arcname=candidate)
    if not os.path.exists(destination) or os.path.getsize(destination) < 22:
        raise ValueError("the ZIP archive is empty")
    print(json.dumps({"ok": True, "output": destination,
                      "files": len(used)}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": "zip_failed",
                          "detail": str(exc)[:300]}))
        sys.exit(1)
