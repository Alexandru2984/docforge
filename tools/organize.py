#!/usr/bin/env python3
"""Apply a declarative multi-source page plan to PDFs.

Reads JSON from stdin:
{
  "inputs": ["source-a.pdf", "source-b.pdf"],
  "output": "organized.pdf",
  "pages": [
    {"input": 0, "source": 3, "rotate": 90, "crop_left_mm": 5},
    {"blank": true, "width_mm": 210, "height_mm": 297},
    {"input": 1, "source": 1}
  ]
}

The plan is ordered. Repeating a source duplicates it, omitting pages removes
them, and blank entries insert pages. Input indexes are zero-based in the helper
payload (one-based in the API). Cropping changes the visible page area only; it
is not redaction.
"""
import json
import math
import sys
from contextlib import ExitStack

import pikepdf
from page_geometry import effective_rotation

MM = 72.0 / 25.4
MAX_PAGES = 500
MAX_MARGIN_MM = 200.0


def page_size(page):
    box = page.mediabox
    return abs(float(box[2]) - float(box[0])), abs(float(box[3]) - float(box[1]))


def finite_float(value, fallback=0.0):
    number = float(value if value is not None else fallback)
    if not math.isfinite(number):
        raise ValueError("non-finite numeric value")
    return number


def main():
    payload = json.load(sys.stdin)
    plan = payload.get("pages")
    paths = payload.get("inputs")
    if not isinstance(plan, list) or not plan:
        raise ValueError("page plan is empty")
    if not isinstance(paths, list) or not paths or len(paths) > 20:
        raise ValueError("input list is invalid")
    if len(plan) > MAX_PAGES:
        raise ValueError("page plan exceeds the page limit")

    with ExitStack() as stack:
        sources = [stack.enter_context(pikepdf.open(path)) for path in paths]
        counts = [len(pdf.pages) for pdf in sources]
        if any(count == 0 for count in counts):
            raise ValueError("source PDF has no pages")
        width, height = page_size(sources[0].pages[0])
        output = pikepdf.Pdf.new()
        try:
            for item in plan:
                if not isinstance(item, dict):
                    raise ValueError("invalid page plan entry")
                if item.get("blank"):
                    raw_w = finite_float(item.get("width_mm", 0) or 0)
                    raw_h = finite_float(item.get("height_mm", 0) or 0)
                    # Fallback dimensions come from page_size() in points: convert to mm.
                    blank_width = raw_w if raw_w > 0 else (width / MM)
                    blank_height = raw_h if raw_h > 0 else (height / MM)
                    if not 10 <= blank_width <= 2000 or not 10 <= blank_height <= 2000:
                        raise ValueError("blank page dimensions are out of range")
                    output.add_blank_page(page_size=(blank_width * MM, blank_height * MM))
                    width, height = blank_width * MM, blank_height * MM
                    continue

                input_index = int(item.get("input", 0))
                if input_index < 0 or input_index >= len(sources):
                    raise ValueError("input index is out of range")
                number = item.get("source")
                if isinstance(number, bool) or not isinstance(number, int) or not 1 <= number <= counts[input_index]:
                    raise ValueError("source page is outside the document")
                output.pages.append(sources[input_index].pages[number - 1])
                page = output.pages[-1]
                width, height = page_size(page)

                angle = int(item.get("rotate", 0) or 0)
                if angle % 90 != 0 or angle < -270 or angle > 270:
                    raise ValueError("rotation must be a multiple of 90 degrees")
                if angle:
                    current = effective_rotation(page)
                    page.obj["/Rotate"] = (current + angle) % 360

                margins = {}
                for key in ("left", "bottom", "right", "top"):
                    value = finite_float(item.get(f"crop_{key}_mm", 0) or 0)
                    if value < 0 or value > MAX_MARGIN_MM:
                        raise ValueError("crop margin is out of range")
                    margins[key] = value * MM
                if any(margins.values()):
                    box = page.mediabox
                    x0 = min(float(box[0]), float(box[2])) + margins["left"]
                    y0 = min(float(box[1]), float(box[3])) + margins["bottom"]
                    x1 = max(float(box[0]), float(box[2])) - margins["right"]
                    y1 = max(float(box[1]), float(box[3])) - margins["top"]
                    if x1 - x0 < 20 or y1 - y0 < 20:
                        raise ValueError("page is too small for the crop margins")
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
