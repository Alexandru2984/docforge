#!/usr/bin/env python3
"""Add watermarks or page numbers to a PDF copy using the shared overlay code."""
import json
import math
import os
import sys

import pikepdf

import overlay


def number_object(payload, page_width, page_height):
    position = str(payload.get("position") or "bottom-center").lower()
    margin = max(0.0, float(payload.get("margin", 28) or 28))
    margin_x = min(0.2, max(0.01, margin / max(1.0, page_width)))
    margin_y = min(0.2, max(0.01, margin / max(1.0, page_height)))
    width = 0.6
    height = 0.06
    align = "center"
    if position.endswith("left"):
        x, width, align = margin_x, 0.4, "left"
    elif position.endswith("right"):
        x, width, align = 1.0 - margin_x - 0.4, 0.4, "right"
    else:
        x = (1.0 - width) / 2.0
    y = 1.0 - margin_y - height if position.startswith("bottom") else margin_y
    return {
        "type": "text",
        "text": str(payload.get("format") or "{n} / {total}"),
        "x": x,
        "y": y,
        "w": width,
        "h": height,
        "fontSize": float(payload.get("fontSize", 10) or 10),
        "fontFamily": "sans",
        "align": align,
        "color": str(payload.get("color") or "#111111"),
        "opacity": 1.0,
    }


def watermark_object(payload):
    return {
        "type": "watermark",
        "text": str(payload.get("text") or "CONFIDENTIAL"),
        "fontSize": float(payload.get("fontSize", 56) or 56),
        "rotation": float(payload.get("rotation", 45) or 45),
        "opacity": max(0.0, min(1.0, float(payload.get("opacity", 0.18) or 0.18))),
        "color": str(payload.get("color") or "#6b7280"),
    }


def main():
    with open(sys.argv[1], "r", encoding="utf-8") as handle:
        payload = json.load(handle)
    source = payload["input"]
    output = payload["output"]
    mode = str(payload.get("mode") or "watermark").lower()
    if mode not in ("watermark", "page_numbers"):
        raise ValueError("unsupported decoration mode")
    overlay.register_fonts()
    decorated = 0
    with pikepdf.open(source) as pdf:
        total = len(pdf.pages)
        start = int(payload.get("start", 1) or 1)
        for index, page in enumerate(pdf.pages):
            x0, y0, x1, y1 = overlay.visible_box(page)
            width, height = x1 - x0, y1 - y0
            if width <= 1 or height <= 1:
                continue
            objects = []
            if mode == "watermark":
                objects.append(watermark_object(payload))
            else:
                item = number_object(payload, width, height)
                item["text"] = (
                    str(item["text"])
                    .replace("{n}", str(start + index))
                    .replace("{total}", str(start + total - 1))
                )
                objects.append(item)
            tmp_path = output + f".decorate-{index}.pdf"
            overlay.render_page(objects, width, height, tmp_path)
            with pikepdf.open(tmp_path) as decoration:
                page.add_overlay(decoration.pages[0],
                                 rect=pikepdf.Rectangle(x0, y0, x1, y1))
            try:
                os.unlink(tmp_path)
            except OSError:
                pass
            decorated += 1
        pdf.save(output, object_stream_mode=pikepdf.ObjectStreamMode.generate,
                 compress_streams=True)
    print(json.dumps({"ok": True, "decorated_pages": decorated, "mode": mode}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": "decoration_failed",
                          "detail": str(exc)[:300]}))
        sys.exit(1)
