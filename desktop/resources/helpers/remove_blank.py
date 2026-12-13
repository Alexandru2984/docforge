#!/usr/bin/env python3
"""Detect visually blank pages and remove them from a PDF copy."""
import json
import os
import subprocess
import sys
import tempfile

import pikepdf
from PIL import Image, ImageStat


def detect(source, limit, dpi):
    workdir = tempfile.mkdtemp(prefix="docforge-blank-")
    blanks = []
    try:
        info = subprocess.run(
            ["pdfinfo", source], check=True, stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL, text=True, timeout=60,
        ).stdout
        total = 0
        for line in info.splitlines():
            if line.startswith("Pages:"):
                total = int(line.split(":", 1)[1].strip())
                break
        if total <= 0:
            raise ValueError("the PDF has no pages")
        to_check = min(total, limit)
        subprocess.run(
            ["pdftoppm", "-f", "1", "-l", str(to_check), "-r", str(dpi),
             "-gray", "-png", source, os.path.join(workdir, "page")],
            check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
            timeout=180,
        )
        for name in sorted(os.listdir(workdir)):
            if not name.endswith(".png"):
                continue
            path = os.path.join(workdir, name)
            try:
                page_number = int("".join(ch for ch in name if ch.isdigit()))
                with Image.open(path) as image:
                    gray = image.convert("L")
                    stat = ImageStat.Stat(gray)
                    histogram = gray.histogram()
                    total_pixels = max(1, gray.width * gray.height)
                    dark = sum(histogram[:235])
                    ratio = dark / total_pixels
                    if stat.stddev[0] < 3.0 and ratio < 0.002:
                        blanks.append(page_number)
            except (ValueError, OSError):
                continue
        return blanks, total, to_check
    finally:
        for name in os.listdir(workdir):
            try:
                os.unlink(os.path.join(workdir, name))
            except OSError:
                pass
        try:
            os.rmdir(workdir)
        except OSError:
            pass


def main():
    with open(sys.argv[1], "r", encoding="utf-8") as handle:
        payload = json.load(handle)
    source = payload["input"]
    output = payload["output"]
    limit = max(1, min(1000, int(payload.get("max_pages", 300) or 300)))
    dpi = max(30, min(150, int(payload.get("dpi", 50) or 50)))
    blanks, total, analyzed = detect(source, limit, dpi)
    remove = set(blanks)
    if len(remove) >= total:
        remove.clear()
    with pikepdf.open(source) as pdf:
        for index in sorted(remove, reverse=True):
            del pdf.pages[index - 1]
        pdf.save(output, object_stream_mode=pikepdf.ObjectStreamMode.generate,
                 compress_streams=True)
    print(json.dumps({"ok": True, "removed_pages": sorted(remove),
                      "analyzed": analyzed, "total_pages": total}))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": "blank_removal_failed",
                          "detail": str(exc)[:300]}))
        sys.exit(1)
