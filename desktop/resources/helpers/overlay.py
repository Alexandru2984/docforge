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
from page_geometry import visible_box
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
    "sans-italic": "DejaVuSans-Oblique.ttf",
    "sans-bolditalic": "DejaVuSans-BoldOblique.ttf",
    "serif-italic": "DejaVuSerif-Italic.ttf",
    "serif-bolditalic": "DejaVuSerif-BoldItalic.ttf",
    "mono-italic": "DejaVuSansMono-Oblique.ttf",
    "mono-bolditalic": "DejaVuSansMono-BoldOblique.ttf",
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


def font_for(family, bold=False, italic=False):
    family = (family or "sans").lower()
    if family not in FONT_NAMES:
        family = "sans"
    suffix = ""
    if bold:
        suffix += "-bold"
    if italic:
        suffix += "italic"
    candidate = family + suffix
    if candidate in FONT_NAMES:
        return FONT_NAMES[candidate]
    if bold and family + "-bold" in FONT_NAMES:
        return FONT_NAMES[family + "-bold"]
    if italic and family + "-italic" in FONT_NAMES:
        return FONT_NAMES[family + "-italic"]
    return FONT_NAMES[family]


def color(value, fallback="#111111"):
    try:
        value = str(value or fallback)
        if not value.startswith("#"):
            value = "#" + value
        return HexColor(value)
    except Exception:
        return HexColor(fallback)


def opacity_value(value):
    try:
        return max(0.0, min(1.0, float(value)))
    except Exception:
        return 1.0


def set_alpha(c, value):
    alpha = opacity_value(value)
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
    font = font_for(
        obj.get("fontFamily"),
        bool(obj.get("bold")),
        bool(obj.get("italic")),
    )
    x = float(obj.get("x", 0.1)) * pw
    y_top = float(obj.get("y", 0.1)) * ph
    w = max(4.0, float(obj.get("w", 0.5)) * pw)
    h = max(4.0, float(obj.get("h", 0.09)) * ph)
    align = str(obj.get("align", "left"))
    rotation = float(obj.get("rotation", 0) or 0)
    line_height = max(0.8, float(obj.get("lineHeight", 1.25) or 1.25))
    leading = size * line_height
    lines = wrap_text(text, font, size, max(4.0, w - 8))
    opacity = opacity_value(obj.get("opacity", 1))
    c.saveState()
    c.translate(x + w / 2.0, ph - y_top - h / 2.0)
    if rotation:
        c.rotate(-rotation)
    left = -w / 2.0
    top = h / 2.0
    background = obj.get("background")
    if background:
        c.setFillColor(color(background, "#ffffff"), alpha=opacity)
        c.rect(left, -h / 2.0, w, h, stroke=0, fill=1)
    border = obj.get("borderColor")
    if border:
        c.setStrokeColor(color(border), alpha=opacity)
        c.setLineWidth(max(0.3, float(obj.get("borderWidth", 1) or 1)))
        c.rect(left, -h / 2.0, w, h, stroke=1, fill=0)
    c.setFont(font, size)
    c.setFillColor(color(obj.get("color")), alpha=opacity)
    y = top - size
    for line in lines:
        line_width = pdfmetrics.stringWidth(line, font, size)
        draw_x = left + 4
        if align == "center":
            draw_x = -line_width / 2.0
        elif align == "right":
            draw_x = -4 - line_width
        c.drawString(draw_x, y, line)
        if obj.get("underline"):
            c.setLineWidth(max(0.4, size * 0.05))
            c.line(draw_x, y - size * 0.12, draw_x + line_width, y - size * 0.12)
            c.setLineWidth(1)
        y -= leading
        if y < -h / 2.0 - size:
            break
    c.restoreState()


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
    rotation = float(obj.get("rotation", 0) or 0)
    c.saveState()
    c.setLineWidth(line_width)
    c.setFillColor(fill_color)
    c.setStrokeColor(stroke_color)
    set_alpha(c, obj.get("opacity", 1))
    if rotation and kind in ("rect", "highlight", "ellipse"):
        c.translate(x + w / 2.0, y + h / 2.0)
        c.rotate(-rotation)
        x, y = -w / 2.0, -h / 2.0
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
    rotation = float(obj.get("rotation", 45))
    opacity = opacity_value(obj.get("opacity", 0.18))
    font = font_for(obj.get("fontFamily"), True)
    width = pdfmetrics.stringWidth(text, font, size)
    ascent, descent = pdfmetrics.getAscentDescent(font, size)
    height = ascent - descent
    sine = abs(math.sin(math.radians(rotation)))
    cosine = abs(math.cos(math.radians(rotation)))
    scale = min(1.0, 0.9 * pw / max(1.0, width * cosine + height * sine),
                0.9 * ph / max(1.0, width * sine + height * cosine))
    c.saveState()
    c.setFillColor(color(obj.get("color", "#6b7280")), alpha=opacity)
    c.setFont(font, size * scale)
    c.translate(pw / 2.0, ph / 2.0)
    c.rotate(rotation)
    c.drawString(-width * scale / 2.0, -(ascent + descent) * scale / 2.0, text)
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
            x0, y0, x1, y1 = visible_box(page)
            width, height = x1 - x0, y1 - y0
            if width <= 1 or height <= 1:
                continue
            tmp_path = output + f".overlay-{index}.pdf"
            render_page(objects, width, height, tmp_path)
            with pikepdf.open(tmp_path) as overlay:
                page.add_overlay(overlay.pages[0], rect=pikepdf.Rectangle(x0, y0, x1, y1))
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
