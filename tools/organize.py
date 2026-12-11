#!/usr/bin/env python3
"""Apply a declarative page plan to a PDF.

Reads JSON from stdin:
{
  "input": "source.pdf",
  "output": "organized.pdf",
  "pages": [
    {"source": 3, "rotate": 90, "crop_mm": 5},
    {"blank": true},
    {"source": 1}
  ]
}

The plan is ordered. Repeating a source duplicates it, omitting pages removes
them, and blank entries insert pages sized like the previous page.
"""
import json
import sys

import pikepdf

MM = 72.0 / 25.4
MAX_PAGES = 500
MAX_CROP_MM = 200.0


def page_size(page):
    box = page.mediabox
    return float(box[2]) - float(box[0]), float(box[3]) - float(box[1])


def main():
    payload = json.load(sys.stdin)
    plan = payload.get("pages")
    if not isinstance(plan, list) or not plan:
        raise ValueError("page plan is empty")
    if len(plan) > MAX_PAGES:
        raise ValueError("page plan exceeds the page limit")

    with pikepdf.open(payload["input"]) as source:
        source_count = len(source.pages)
        if source_count == 0:
            raise ValueError("source PDF has no pages")
        width, height = page_size(source.pages[0])
        output = pikepdf.Pdf.new()
        try:
            for item in plan:
                if not isinstance(item, dict):
                    raise ValueError("invalid page plan entry")
                if item.get("blank"):
                    output.add_blank_page(page_size=(width, height))
                    page = output.pages[-1]
                    continue

                number = item.get("source")
                if not isinstance(number, int) or not 1 <= number <= source_count:
                    raise ValueError("source page is outside the document")
                output.pages.append(source.pages[number - 1])
                page = output.pages[-1]
                width, height = page_size(page)

                angle = int(item.get("rotate", 0) or 0)
                if angle % 90 != 0 or angle < -270 or angle > 270:
                    raise ValueError("rotation must be a multiple of 90 degrees")
                if angle:
                    current = int(page.obj.get("/Rotate", 0) or 0)
                    page.obj["/Rotate"] = (current + angle) % 360

                margin = float(item.get("crop_mm", 0) or 0)
                if margin < 0 or margin > MAX_CROP_MM:
                    raise ValueError("crop margin is out of range")
                if margin > 0:
                    points = margin * MM
                    box = page.mediabox
                    x0 = float(box[0]) + points
                    y0 = float(box[1]) + points
                    x1 = float(box[2]) - points
                    y1 = float(box[3]) - points
                    if x1 - x0 < 20 or y1 - y0 < 20:
                        raise ValueError("page is too small for the crop margin")
                    page.obj["/CropBox"] = [x0, y0, x1, y1]

            if len(output.pages) == 0:
                raise ValueError("the plan produced no pages")
            output.save(
                payload["output"],
                object_stream_mode=pikepdf.ObjectStreamMode.generate,
                compress_streams=True,
            )
            print(json.dumps({"ok": True, "pages": len(output.pages)}))
        finally:
            output.close()
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "organize_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
