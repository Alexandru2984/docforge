#!/usr/bin/env python3
"""Detect visually blank pages in a PDF.

Usage: blankpages.py <input.pdf> [max_pages]
Outputs JSON: {"pages":[1,4],"analyzed":n,"truncated":bool}
"""
import json
import os
import re
import subprocess
import sys
import tempfile

from PIL import Image, ImageStat

MAX_PAGES_DEFAULT = 300
MAX_RENDER_SIDE = 900
Image.MAX_IMAGE_PIXELS = 4_000_000


def main():
    if len(sys.argv) < 2:
        print(json.dumps({"error": "usage"}))
        return 2
    source = sys.argv[1]
    limit = int(sys.argv[2]) if len(sys.argv) > 2 else MAX_PAGES_DEFAULT
    limit = max(1, min(1000, limit))
    workdir = tempfile.mkdtemp(prefix="docforge-blank-")
    blanks = []
    analyzed = 0
    truncated = False
    try:
        info = subprocess.run(
            ["pdfinfo", "--", source],
            check=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
            timeout=60,
        ).stdout
        total = 0
        match = re.search(r"^Pages:\s+(\d+)\s*$", info, re.MULTILINE)
        if match:
            total = int(match.group(1))
        if total <= 0:
            raise RuntimeError("no pages")
        if total > limit:
            truncated = True
        to_check = min(total, limit)
        subprocess.run(
            [
                "pdftoppm",
                "-f",
                "1",
                "-l",
                str(to_check),
                "-scale-to",
                str(MAX_RENDER_SIDE),
                "-gray",
                "-png",
                "--",
                source,
                os.path.join(workdir, "page"),
            ],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
            timeout=120,
        )
        files = sorted(
            f for f in os.listdir(workdir) if f.endswith(".png")
        )
        for filename in files:
            num_match = re.search(r"page-(\d+)\.png$", filename)
            if not num_match:
                continue
            page_number = int(num_match.group(1))
            path = os.path.join(workdir, filename)
            try:
                with Image.open(path) as opened:
                    image = opened.convert("L")
                stat = ImageStat.Stat(image)
                histogram = image.histogram()
                total_pixels = max(1, image.width * image.height)
                dark = sum(histogram[:235])
                ratio = dark / total_pixels
                if stat.stddev[0] < 3.0 and ratio < 0.002:
                    blanks.append(page_number)
                analyzed += 1
            except Exception:
                continue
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
    print(json.dumps({"pages": blanks, "analyzed": analyzed,
                      "truncated": truncated}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "blank_detection_failed", "detail": str(exc)[:200]}))
        sys.exit(1)
