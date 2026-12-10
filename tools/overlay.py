#!/usr/bin/env python3
"""Render editor overlays and page decorations into a PDF.

Reads a JSON document from stdin:
{
  "input": "/path/in.pdf",
  "output": "/path/out.pdf",
  "pages": {
     "1": [ {object}, ... ],
     "2": [...]
  }
}

Coordinates are normalized to the visible (rotation-flattened) page, with the
origin at the top-left. Text is drawn with DejaVu fonts which cover Romanian
diacritics and most Latin script.
"""
import base64
import io
import json
import math
import os
import sys

import pikepdf
from reportlab.lib.colors import HexColor
from reportlab.lib.utils import ImageReader
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas

FONT_DIR = "/usr/share/fonts/truetype/dejavu"
FONTS = {
    "sans": "DejaVuSans.ttf",
    "sans-bold": "DejaVuSans-Bold.ttf",
    "serif": "DejaVuSerif.ttf",
    "serif-bold": "DejaVuSerif-Bold.ttf",
    "mono": "DejaVuSansMono.ttf",
}
FONT_NAMES = {}
MAX_IMAGE_BYTES = 12 * 1024 * 1024


def register_fonts():
    for key, filename in FONTS.items():
        path = os.path.join(FONT_DIR, filename)
        if not os.path.exists(path):
            path = os.path.join(FONT_DIR, "DejaVuSans.ttf")
        name = "DF-" + key
        try:
            pdfmetrics.registerFont(TTFont(name, path))
            FONT_NAMES[key] = name
        except Exception:
            FONT_NAMES[key] = "Helvetica"
    FONT_NAMES.setdefault("sans", "Helvetica")


def font_for(family, bold=False):
    family = (family or "sans").lower()
    if family not in FONT_NAMES:
        family = "sans"
    if bold and family + "-bold" in FONT_NAMES:
        family = family + "-bold"
    return FONT_NAMES[family]


def color(value, fallback="#111111"):
    try:
        value = str(value or fallback)
        if not value.startswith("#"):
            value = "#" + value
        return HexColor(value)
    except Exception:
        return HexColor(fallback)


def set_alpha(c, value):
    try:
        alpha = max(0.0, min(1.0, float(value)))
    except Exception:
        alpha = 1.0
    c.setFillAlpha(alpha)
    c.setStrokeAlpha(alpha)


def wrap_text(text, font, size, width):
    if width <= 4:
        return str(text).splitlines() or [""]
    lines = []
    for paragraph in str(text).splitlines() or [""]:
        words = paragraph.split(" ")
        current = ""
        for word in words:
            candidate = (current + " " + word).strip()
            if pdfmetrics.stringWidth(candidate, font, size) <= width:
                current = candidate
            else:
                if current:
                    lines.append(current)
                current = word
        lines.append(current)
    return lines


def draw_text(c, obj, pw, ph):
    text = str(obj.get("text", ""))
    if not text:
        return
    size = float(obj.get("fontSize", 14) or 14)
    size = max(4.0, min(300.0, size))
    font = font_for(obj.get("fontFamily"), bool(obj.get("bold")))
    x = float(obj.get("x", 0.1)) * pw
    y_top = float(obj.get("y", 0.1)) * ph
    w = float(obj.get("w", 0.5)) * pw
    align = str(obj.get("align", "left"))
    leading = size * 1.22
    lines = wrap_text(text, font, size, max(4.0, w))
    c.setFont(font, size)
    c.setFillColor(color(obj.get("color")))
    set_alpha(c, obj.get("opacity", 1))
    y = ph - y_top - size
    for line in lines:
        line_width = pdfmetrics.stringWidth(line, font, size)
        draw_x = x
        if align == "center":
            draw_x = x + (w - line_width) / 2.0
        elif align == "right":
            draw_x = x + w - line_width
        c.drawString(draw_x, y, line)
        y -= leading
        if y < -size * 2:
            break


def draw_image(c, obj, pw, ph):
    data_url = str(obj.get("dataUrl", ""))
    if "," not in data_url:
        return
    try:
        raw = base64.b64decode(data_url.split(",", 1)[1], validate=False)
    except Exception:
        return
    if not raw or len(raw) > MAX_IMAGE_BYTES:
        return
    x = float(obj.get("x", 0.1)) * pw
    top = float(obj.get("y", 0.1)) * ph
    w = max(2.0, float(obj.get("w", 0.3)) * pw)
    h = max(2.0, float(obj.get("h", 0.2)) * ph)
    rotation = float(obj.get("rotation", 0) or 0)
    c.saveState()
    set_alpha(c, obj.get("opacity", 1))
    try:
        image = ImageReader(io.BytesIO(raw))
        c.translate(x + w / 2.0, ph - top - h / 2.0)
        if rotation:
            c.rotate(-rotation)
        width, height = image.getSize()
        scale = min(w / width, h / height)
        draw_w, draw_h = width * scale, height * scale
        c.drawImage(
            image,
            -draw_w / 2.0,
            -draw_h / 2.0,
            width=draw_w,
            height=draw_h,
            mask="auto",
            preserveAspectRatio=True,
        )
    except Exception:
        pass
    c.restoreState()


def draw_shape(c, obj, pw, ph):
    kind = str(obj.get("type", ""))
    x = float(obj.get("x", 0.0)) * pw
    top = float(obj.get("y", 0.0)) * ph
    w = float(obj.get("w", 0.1)) * pw
    h = float(obj.get("h", 0.1)) * ph
    y = ph - top - h
    fill = obj.get("fill", True)
    stroke = obj.get("stroke", False)
    fill_color = color(obj.get("color", "#f59e0b"))
    stroke_color = color(obj.get("strokeColor", obj.get("color", "#111111")))
    line_width = max(0.3, float(obj.get("strokeWidth", 1) or 1))
    c.saveState()
    set_alpha(c, obj.get("opacity", 1))
    c.setLineWidth(line_width)
    c.setFillColor(fill_color)
    c.setStrokeColor(stroke_color)
    if kind == "rect" or kind == "highlight":
        c.rect(x, y, w, h, stroke=1 if stroke or kind == "rect" else 0,
               fill=1 if fill else 0)
    elif kind == "ellipse":
        c.ellipse(x, y, x + w, y + h, stroke=1 if stroke else 0,
                  fill=1 if fill else 0)
    elif kind == "line":
        x2 = float(obj.get("x2", 0.5)) * pw
        top2 = float(obj.get("y2", 0.5)) * ph
        c.line(x, ph - top, x2, ph - top2)
    elif kind == "ink":
        points = obj.get("points") or []
        if len(points) >= 2:
            path = c.beginPath()
            first = points[0]
            path.moveTo(float(first[0]) * pw, ph - float(first[1]) * ph)
            for point in points[1:]:
                path.lineTo(float(point[0]) * pw, ph - float(point[1]) * ph)
            c.drawPath(path, stroke=1, fill=0)
    c.restoreState()


def draw_watermark(c, obj, pw, ph):
    text = str(obj.get("text", "CONFIDENTIAL"))
    size = float(obj.get("fontSize", 56) or 56)
    rotation = float(obj.get("rotation", 45) or 45)
    opacity = float(obj.get("opacity", 0.18) or 0.18)
    c.saveState()
    set_alpha(c, opacity)
    c.setFillColor(color(obj.get("color", "#6b7280")))
    c.setFont(font_for(obj.get("fontFamily"), True), size)
    c.translate(pw / 2.0, ph / 2.0)
    c.rotate(rotation)
    width = pdfmetrics.stringWidth(text, font_for(obj.get("fontFamily"), True), size)
    c.drawString(-width / 2.0, -size / 3.0, text)
    c.restoreState()


def render_page(objects, width, height, tmp_path):
    c = canvas.Canvas(tmp_path, pagesize=(width, height), pageCompression=1)
    for obj in objects:
        kind = str(obj.get("type", ""))
        if kind == "text" or kind == "signature-text":
            draw_text(c, obj, width, height)
        elif kind == "image" or kind == "signature":
            draw_image(c, obj, width, height)
        elif kind == "watermark":
            draw_watermark(c, obj, width, height)
        else:
            draw_shape(c, obj, width, height)
    c.showPage()
    c.save()


def main():
    payload = json.load(sys.stdin)
    source = payload["input"]
    output = payload["output"]
    pages = payload.get("pages") or {}
    shared = payload.get("all") or []
    sequence = payload.get("sequence") or {}
    register_fonts()
    with pikepdf.open(source) as pdf:
        targets = {}
        total = len(pdf.pages)
        for index in range(total):
            objects = list(pages.get(str(index + 1)) or [])
            objects.extend(shared)
            if sequence and isinstance(sequence.get("objects"), list):
                start = int(sequence.get("start", 1))
                number = start + index
                for template in sequence["objects"]:
                    item = dict(template)
                    if "text" in item:
                        item["text"] = (
                            str(item["text"])
                            .replace("{n}", str(number))
                            .replace("{total}", str(start + total - 1))
                        )
                    objects.append(item)
            if objects:
                targets[index] = objects
        for index, objects in sorted(targets.items()):
            page = pdf.pages[index]
            box = page.mediabox
            width = float(box[2]) - float(box[0])
            height = float(box[3]) - float(box[1])
            if width <= 1 or height <= 1:
                continue
            tmp_path = output + f".overlay-{index}.pdf"
            render_page(objects, width, height, tmp_path)
            with pikepdf.open(tmp_path) as overlay:
                pikepdf.Page(page).add_overlay(overlay.pages[0])
            try:
                os.unlink(tmp_path)
            except OSError:
                pass
        pdf.save(
            output,
            object_stream_mode=pikepdf.ObjectStreamMode.generate,
            compress_streams=True,
        )
    print(json.dumps({"ok": True, "decorated_pages": len(targets)}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "overlay_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
