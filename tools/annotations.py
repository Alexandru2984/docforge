#!/usr/bin/env python3
"""Delete selected native PDF annotations without touching page content."""
import io
import json
import os
import re
import sys
import uuid

import pikepdf
from reportlab.lib.utils import simpleSplit
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas

FONT_NAME = "DocForgeAnnotationSans"
FONT_PATH = os.environ.get(
    "DOCFORGE_FORM_FONT", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
)
_FONT_REGISTERED = False


def ensure_font():
    global _FONT_REGISTERED
    if not _FONT_REGISTERED:
        pdfmetrics.registerFont(TTFont(FONT_NAME, FONT_PATH))
        _FONT_REGISTERED = True


def color(value):
    text = str(value or "#000000").lstrip("#")
    if len(text) != 6:
        raise ValueError("annotation colour must be #rrggbb")
    return [int(text[index:index + 2], 16) / 255 for index in (0, 2, 4)]


def appearance(pdf, width, height, draw):
    ensure_font()
    buffer = io.BytesIO()
    drawing = canvas.Canvas(buffer, pagesize=(max(4, width), max(4, height)),
                            pageCompression=1)
    drawing.setFillColorRGB(1, 1, 1)
    drawing.setStrokeColorRGB(0, 0, 0)
    draw(drawing, width, height)
    drawing.showPage()
    drawing.save()
    buffer.seek(0)
    source = pikepdf.open(buffer)
    try:
        page = source.pages[0]
        content = page.obj.Contents.read_bytes()
        resources = pdf.copy_foreign(source.make_indirect(page.obj.Resources))
    finally:
        source.close()
    stream = pdf.make_stream(content)
    stream["/Type"] = pikepdf.Name("/XObject")
    stream["/Subtype"] = pikepdf.Name("/Form")
    stream["/FormType"] = 1
    stream["/BBox"] = [0, 0, width, height]
    stream["/Resources"] = resources
    return stream


def add_color(annot, value):
    annot["/C"] = color(value)


def add_annotation(pdf, item):
    page_number = int(item.get("page", 0))
    if page_number < 1 or page_number > len(pdf.pages):
        raise ValueError("annotation page is out of range")
    page = pdf.pages[page_number - 1]
    rect = item.get("rect")
    if not isinstance(rect, list) or len(rect) != 4:
        raise ValueError("annotation rectangle is required")
    x0, y0, x1, y1 = [float(value) for value in rect]
    if x1 <= x0 or y1 <= y0:
        raise ValueError("annotation rectangle is invalid")
    box = page.mediabox
    if x0 < float(box[0]) or y0 < float(box[1]) or x1 > float(box[2]) or y1 > float(box[3]):
        raise ValueError("annotation rectangle is outside the page")
    kind = str(item.get("type", "text"))
    allowed = {
        "highlight", "underline", "strikeout", "text", "freetext",
        "ink", "square", "line", "stamp",
    }
    if kind not in allowed:
        raise ValueError("unsupported annotation type")
    subtype_map = {
        "highlight": "/Highlight", "underline": "/Underline",
        "strikeout": "/StrikeOut", "text": "/Text", "freetext": "/FreeText",
        "ink": "/Ink", "square": "/Square", "line": "/Line", "stamp": "/Stamp",
    }
    annot = pdf.make_indirect(pikepdf.Dictionary({
        "/Type": "/Annot",
        "/Subtype": subtype_map[kind],
        "/Rect": [x0, y0, x1, y1],
        "/P": page.obj,
        "/F": 4,
        "/NM": str(uuid.uuid4()),
        "/M": "D:20260101000000Z",
        "/T": str(item.get("author", "DocForge"))[:200],
        "/Contents": str(item.get("contents", ""))[:4000],
        "/Border": [0, 0, 0],
    }))
    add_color(annot, item.get("color", "#eab308"))
    annot["/CA"] = max(0.05, min(1.0, float(item.get("opacity", 1) or 1)))
    width = x1 - x0
    height = y1 - y0
    if kind in ("highlight", "underline", "strikeout"):
        annot["/QuadPoints"] = [x0, y1, x1, y1, x0, y0, x1, y0]
    elif kind == "text":
        annot["/Name"] = pikepdf.Name("/Comment")
        annot["/Open"] = False
    elif kind == "freetext":
        text = str(item.get("contents", ""))[:2000]
        annot["/DA"] = f"/{FONT_NAME} 11 Tf 0 0 0 rg"
        annot["/Q"] = 0
        annot["/AP"] = {
            "/N": appearance(
                pdf, width, height,
                lambda drawing, w, h: (
                    drawing.setFillColorRGB(1, 1, 1),
                    drawing.rect(0, 0, w, h, fill=1, stroke=0),
                    drawing.setFillColorRGB(0, 0, 0),
                    drawing.setFont(FONT_NAME, 11),
                    [drawing.drawString(4, h - 16 - index * 14, line)
                     for index, line in enumerate(
                         simpleSplit(text, FONT_NAME, 11, max(1, w - 8))[:max(1, int(h // 14))]
                     )],
                )
            )
        }
    elif kind == "square":
        size = float(item.get("border_width", 2) or 2)
        annot["/BS"] = pikepdf.Dictionary({"/W": size, "/S": "/S"})
        annot["/AP"] = {
            "/N": appearance(
                pdf, width, height,
                lambda drawing, w, h: (
                    drawing.setLineWidth(size),
                    drawing.setStrokeColorRGB(*color(item.get("color", "#eab308"))),
                    drawing.rect(size / 2, size / 2, max(1, w - size), max(1, h - size), fill=0),
                )
            )
        }
    elif kind == "line":
        size = max(1.0, float(item.get("border_width", 1) or 1))
        annot["/L"] = [x0, y0, x1, y1]
        annot["/BS"] = pikepdf.Dictionary({"/W": size, "/S": "/S"})
    elif kind == "ink":
        points = item.get("points")
        if not isinstance(points, list) or len(points) < 2:
            points = [[x0, y0], [x1, y0], [x1, y1]]
        annot["/InkList"] = [
            [float(value) for value in point]
            for point in points if isinstance(point, list) and len(point) == 2
        ]
    elif kind == "stamp":
        text = str(item.get("contents") or "DRAFT")[:40]
        annot["/Name"] = pikepdf.Name("/" + re.sub(r"[^A-Za-z]", "", text) or "Draft")
        annot["/AP"] = {
            "/N": appearance(
                pdf, width, height,
                lambda drawing, w, h: (
                    drawing.setFillColorRGB(1, 1, 1),
                    drawing.rect(0, 0, w, h, fill=1, stroke=0),
                    drawing.setStrokeColorRGB(*color(item.get("color", "#eab308"))),
                    drawing.setLineWidth(2),
                    drawing.rect(2, 2, max(1, w - 4), max(1, h - 4), fill=0),
                    drawing.setFillColorRGB(*color(item.get("color", "#eab308"))),
                    drawing.setFont(FONT_NAME, min(22, max(8, h / 2))),
                    drawing.drawCentredString(w / 2, h / 2 - 6, text),
                )
            )
        }
    page.obj["/Annots"] = pikepdf.Array(
        list(page.obj.get("/Annots", [])) + [annot]
    )
    return annot


def add(payload):
    items = payload.get("items")
    if not isinstance(items, list) or not items or len(items) > 200:
        raise ValueError("provide 1 to 200 annotations")
    with pikepdf.open(payload["input"]) as pdf:
        for item in items:
            add_annotation(pdf, item)
        pdf.save(payload["output"], object_stream_mode=pikepdf.ObjectStreamMode.generate,
                 compress_streams=True)
    print(json.dumps({"ok": True, "added": len(items)}))
    return 0


def main():
    payload = json.load(sys.stdin)
    if len(sys.argv) > 1 and sys.argv[1] == "add":
        return add(payload)
    items = payload.get("items")
    if not isinstance(items, list) or not items:
        raise ValueError("no annotations selected")
    if len(items) > 500:
        raise ValueError("too many annotations selected")
    with pikepdf.open(payload["input"]) as pdf:
        removed = 0
        for item in items:
            page_number = int(item.get("page", 0))
            index = int(item.get("index", -1))
            if page_number < 1 or page_number > len(pdf.pages):
                raise ValueError("annotation page is out of range")
            page = pdf.pages[page_number - 1]
            annots = page.obj.get("/Annots")
            if annots is None or index < 0 or index >= len(annots):
                raise ValueError("annotation index is out of range")
            target = annots[index]
            if str(target.get("/Subtype", "")) == "/Widget":
                raise ValueError("form widgets must be flattened, not deleted as annotations")
            del annots[index]
            removed += 1
            if len(annots) == 0:
                del page.obj["/Annots"]
        pdf.save(
            payload["output"],
            object_stream_mode=pikepdf.ObjectStreamMode.generate,
            compress_streams=True,
        )
    print(json.dumps({"ok": True, "removed": removed}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "annotation_delete_failed",
                          "detail": str(exc)[:300]}))
        sys.exit(1)
