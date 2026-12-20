#!/usr/bin/env python3
"""Crop PDF page margins by a uniform amount.

Reads JSON from stdin: {"input","output","margin_mm","pages":"1-z"}
"""
import json
import math
import sys

import pikepdf
from page_geometry import visible_box

MM = 72.0 / 25.4


def parse_pages(spec, count):
    spec = (spec or "1-z").strip().lower()
    if spec in ("", "all", "1-z"):
        return list(range(1, count + 1))
    pages = set()
    for token in spec.split(","):
        token = token.strip()
        if not token:
            continue
        if "-" in token:
            first, last = token.split("-", 1)
            first = count if first == "z" else int(first)
            last = count if last == "z" else int(last)
            if not 1 <= first <= last <= count:
                raise ValueError("invalid page range")
            pages.update(range(first, last + 1))
        else:
            pages.add(count if token == "z" else int(token))
    result = sorted(page for page in pages if 1 <= page <= count)
    if not result:
        raise ValueError("no valid pages")
    return result


def main():
    payload = json.load(sys.stdin)
    raw_margin = float(payload.get("margin_mm", 0) or 0)
    if not math.isfinite(raw_margin):
        raise ValueError("margin must be a finite number")
    margin = max(0.0, min(200.0, raw_margin)) * MM
    with pikepdf.open(payload["input"]) as pdf:
        if margin <= 0:
            raise ValueError("margin must be greater than zero")
        selected = set(parse_pages(payload.get("pages", "1-z"), len(pdf.pages)))
        for index, page in enumerate(pdf.pages, start=1):
            if index not in selected:
                continue
            box = visible_box(page)
            x0 = float(box[0]) + margin
            y0 = float(box[1]) + margin
            x1 = float(box[2]) - margin
            y1 = float(box[3]) - margin
            if x1 - x0 < 20 or y1 - y0 < 20:
                raise ValueError(f"page {index} is too small for this margin")
            crop = [x0, y0, x1, y1]
            page.obj["/CropBox"] = crop
            for box_name in ("/TrimBox", "/BleedBox", "/ArtBox"):
                if box_name in page.obj:
                    existing = [float(v) for v in page.obj[box_name]]
                    clamped = [
                        max(x0, min(existing[0], existing[2])),
                        max(y0, min(existing[1], existing[3])),
                        min(x1, max(existing[0], existing[2])),
                        min(y1, max(existing[1], existing[3])),
                    ]
                    if clamped[2] > clamped[0] and clamped[3] > clamped[1]:
                        page.obj[box_name] = clamped
                    else:
                        page.obj[box_name] = crop
        pdf.save(
            payload["output"],
            object_stream_mode=pikepdf.ObjectStreamMode.generate,
            compress_streams=True,
        )
        print(json.dumps({"ok": True, "pages": len(selected)}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "crop_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
