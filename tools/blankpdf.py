#!/usr/bin/env python3
"""Create a PDF containing blank pages of a given size."""
import json
import sys

from reportlab.pdfgen import canvas


def main():
    payload = json.load(sys.stdin)
    width = max(36.0, min(10000.0, float(payload.get("width", 595))))
    height = max(36.0, min(10000.0, float(payload.get("height", 842))))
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
