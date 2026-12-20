#!/usr/bin/env python3
"""Create a PDF containing blank pages of a given size."""
import json
import math
import sys

from reportlab.pdfgen import canvas


def main():
    payload = json.load(sys.stdin)
    raw_w = float(payload.get("width", 595))
    raw_h = float(payload.get("height", 842))
    if not math.isfinite(raw_w) or not math.isfinite(raw_h):
        raise ValueError("dimensions must be finite numbers")
    width = max(36.0, min(10000.0, raw_w))
    height = max(36.0, min(10000.0, raw_h))
    pages = max(1, min(100, int(payload.get("pages", 1))))
    c = canvas.Canvas(payload["output"], pagesize=(width, height))
    for _ in range(pages):
        c.showPage()
    c.save()
    print(json.dumps({"ok": True}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "blank_page_failed", "detail": str(exc)[:200]}))
        sys.exit(1)
