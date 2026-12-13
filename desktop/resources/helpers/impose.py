#!/usr/bin/env python3
"""N-up and saddle-stitch booklet imposition.

Reads JSON from stdin:
{
  "input": "...", "output": "...",
  "mode": "nup" | "booklet",
  "cols": 2, "rows": 2,
  "page_size": "a4" | "letter" | "auto",
  "landscape": true,
  "margin_mm": 8, "gap_mm": 6
}
"""
import json
import sys

import pikepdf
from pikepdf import Dictionary, Name, Page, Rectangle

MM = 72.0 / 25.4
SIZES = {
    "a4": (595.28, 841.89),
    "letter": (612.0, 792.0),
}


def blank_page(width, height):
    return Page(
        Dictionary(
            Type=Name.Page,
            MediaBox=[0, 0, width, height],
            Resources=Dictionary(),
        )
    )


def clamp(value, low, high):
    return max(low, min(high, value))


def sheet_size(payload, pdf):
    key = str(payload.get("page_size", "a4")).lower()
    if key in SIZES:
        width, height = SIZES[key]
    else:
        first = pdf.pages[0]
        box = first.mediabox
        width = float(box[2]) - float(box[0])
        height = float(box[3]) - float(box[1])
    if payload.get("landscape"):
        width, height = height, width
    return width, height


def slots(width, height, cols, rows, margin, gap):
    usable_w = width - 2 * margin - gap * (cols - 1)
    usable_h = height - 2 * margin - gap * (rows - 1)
    cell_w = usable_w / cols
    cell_h = usable_h / rows
    result = []
    for row in range(rows):
        for col in range(cols):
            x = margin + col * (cell_w + gap)
            y = height - margin - (row + 1) * cell_h - row * gap
            result.append(Rectangle(x, y, x + cell_w, y + cell_h))
    return result


def main():
    payload = json.load(sys.stdin)
    source = payload["input"]
    output = payload["output"]
    mode = str(payload.get("mode", "nup")).lower()
    margin = clamp(float(payload.get("margin_mm", 8)) * MM, 0, 80)
    gap = clamp(float(payload.get("gap_mm", 6)) * MM, 0, 80)

    with pikepdf.open(source) as pdf:
        total = len(pdf.pages)
        if total == 0:
            raise ValueError("document has no pages")
        width, height = sheet_size(payload, pdf)
        out = pikepdf.Pdf.new()

        if mode == "booklet":
            padded = ((total + 3) // 4) * 4
            sheets = padded // 4
            cell_w = (width - 2 * margin - gap) / 2
            left_rect = Rectangle(margin, margin, margin + cell_w, height - margin)
            right_rect = Rectangle(
                margin + cell_w + gap, margin, width - margin, height - margin
            )
            for sheet in range(sheets):
                for side in ("front", "back"):
                    if side == "front":
                        order = (padded - 2 * sheet, 1 + 2 * sheet)
                    else:
                        order = (2 + 2 * sheet, padded - 1 - 2 * sheet)
                    out_page = blank_page(width, height)
                    out.pages.append(out_page)
                    for rect, page_number in zip((left_rect, right_rect), order):
                        if 1 <= page_number <= total:
                            out_page.add_overlay(
                                pdf.pages[page_number - 1],
                                rect,
                                shrink=True,
                                expand=True,
                            )
        else:
            cols = int(payload.get("cols", 2) or 2)
            rows = int(payload.get("rows", 2) or 2)
            cols = max(1, min(4, cols))
            rows = max(1, min(4, rows))
            per_sheet = cols * rows
            rects = slots(width, height, cols, rows, margin, gap)
            for start in range(0, total, per_sheet):
                out_page = blank_page(width, height)
                out.pages.append(out_page)
                for index, rect in enumerate(rects):
                    page_index = start + index
                    if page_index >= total:
                        break
                    out_page.add_overlay(
                        pdf.pages[page_index],
                        rect,
                        shrink=True,
                        expand=True,
                    )

        out.save(
            output,
            object_stream_mode=pikepdf.ObjectStreamMode.generate,
            compress_streams=True,
        )
    print(json.dumps({"ok": True, "source_pages": total,
                      "output_pages": len(out.pages)}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "imposition_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
