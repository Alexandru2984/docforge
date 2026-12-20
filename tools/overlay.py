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
import binascii
import datetime
import io
import json
import math
import os
import re
import sys
import warnings

import pikepdf
from page_geometry import effective_rotation, visible_box
from PIL import Image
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
MAX_IMAGE_B64 = ((MAX_IMAGE_BYTES + 2) // 3) * 4 + 64
MAX_IMAGE_PIXELS = 40_000_000
MAX_TEXT_LENGTH = 20_000
MAX_INK_POINTS = 20_000
ALLOWED_IMAGE_FORMATS = {"PNG", "JPEG", "WEBP"}
DATA_URL_RE = re.compile(r"^data:image/(?:png|jpeg|jpg|webp);base64,", re.IGNORECASE)

Image.MAX_IMAGE_PIXELS = MAX_IMAGE_PIXELS
warnings.simplefilter("error", Image.DecompressionBombWarning)


def finite_float(value, fallback=0.0, minimum=None, maximum=None):
    try:
        number = float(value)
    except Exception:
        number = float(fallback)
    if not math.isfinite(number):
        number = float(fallback)
    if minimum is not None:
        number = max(minimum, number)
    if maximum is not None:
        number = min(maximum, number)
    return number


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
        value = str(value or fallback).strip()
        if not value.startswith("#"):
            value = "#" + value
        if not re.fullmatch(r"#[0-9a-fA-F]{3}|#[0-9a-fA-F]{6}", value):
            return HexColor(fallback)
        return HexColor(value)
    except Exception:
        return HexColor(fallback)


def opacity_value(value):
    return finite_float(value, 1.0, 0.0, 1.0)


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
    text = str(obj.get("text", ""))[:MAX_TEXT_LENGTH]
    if not text:
        return
    size = finite_float(obj.get("fontSize", 14) or 14, 14.0, 4.0, 300.0)
    font = font_for(
        obj.get("fontFamily"),
        bool(obj.get("bold")),
        bool(obj.get("italic")),
    )
    x = finite_float(obj.get("x", 0.1), 0.1, -0.5, 1.5) * pw
    y_top = finite_float(obj.get("y", 0.1), 0.1, -0.5, 1.5) * ph
    w = max(4.0, finite_float(obj.get("w", 0.5), 0.5, 0.0, 2.0) * pw)
    h = max(4.0, finite_float(obj.get("h", 0.09), 0.09, 0.0, 2.0) * ph)
    align = str(obj.get("align", "left"))
    rotation = finite_float(obj.get("rotation", 0) or 0, 0.0, -360.0, 360.0)
    line_height = finite_float(obj.get("lineHeight", 1.25) or 1.25, 1.25, 0.8, 4.0)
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
        c.setLineWidth(finite_float(obj.get("borderWidth", 1) or 1, 1.0, 0.3, 40.0))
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


def decode_safe_image(data_url):
    if not isinstance(data_url, str) or not data_url:
        raise ValueError("image object is missing data")
    match = DATA_URL_RE.match(data_url)
    if not match:
        raise ValueError("unsupported image data URL format")
    encoded = data_url[match.end():]
    if len(encoded) > MAX_IMAGE_B64:
        raise ValueError("image payload exceeds size limit")
    try:
        raw = base64.b64decode(encoded, validate=True)
    except (binascii.Error, ValueError) as exc:
        raise ValueError("invalid base64 image payload") from exc
    if not raw or len(raw) > MAX_IMAGE_BYTES:
        raise ValueError("image payload exceeds byte limit")
    with Image.open(io.BytesIO(raw)) as img:
        if img.format not in ALLOWED_IMAGE_FORMATS:
            raise ValueError("unsupported image format")
        if img.width <= 0 or img.height <= 0 or img.width * img.height > MAX_IMAGE_PIXELS:
            raise ValueError("image dimensions exceed limit")
        img.load()
        out = io.BytesIO()
        if img.mode in ("RGBA", "LA") or ("transparency" in img.info):
            img.convert("RGBA").save(out, format="PNG")
        else:
            img.convert("RGB").save(out, format="PNG")
        out.seek(0)
        return out


def draw_image(c, obj, pw, ph, image_cache):
    data_url = obj.get("dataUrl", "")
    key = hash(data_url) if isinstance(data_url, str) else None
    if key not in image_cache:
        image_cache[key] = ImageReader(decode_safe_image(data_url))
    image = image_cache[key]
    x = finite_float(obj.get("x", 0.1), 0.1, -0.5, 1.5) * pw
    top = finite_float(obj.get("y", 0.1), 0.1, -0.5, 1.5) * ph
    w = max(2.0, finite_float(obj.get("w", 0.3), 0.3, 0.0, 2.0) * pw)
    h = max(2.0, finite_float(obj.get("h", 0.2), 0.2, 0.0, 2.0) * ph)
    rotation = finite_float(obj.get("rotation", 0) or 0, 0.0, -360.0, 360.0)
    c.saveState()
    set_alpha(c, obj.get("opacity", 1))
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
    c.restoreState()


def draw_shape(c, obj, pw, ph):
    kind = str(obj.get("type", ""))
    if kind not in ("rect", "highlight", "ellipse", "line", "ink"):
        raise ValueError(f"unsupported shape type: {kind}")
    x = finite_float(obj.get("x", 0.0), 0.0, -0.5, 1.5) * pw
    top = finite_float(obj.get("y", 0.0), 0.0, -0.5, 1.5) * ph
    w = finite_float(obj.get("w", 0.1), 0.1, 0.0, 2.0) * pw
    h = finite_float(obj.get("h", 0.1), 0.1, 0.0, 2.0) * ph
    y = ph - top - h
    fill = bool(obj.get("fill", True))
    stroke = bool(obj.get("stroke", False))
    fill_color = color(obj.get("color", "#f59e0b"))
    stroke_color = color(obj.get("strokeColor", obj.get("color", "#111111")))
    line_width = finite_float(obj.get("strokeWidth", 1) or 1, 1.0, 0.3, 40.0)
    rotation = finite_float(obj.get("rotation", 0) or 0, 0.0, -360.0, 360.0)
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
        x2 = finite_float(obj.get("x2", 0.5), 0.5, -0.5, 1.5) * pw
        top2 = finite_float(obj.get("y2", 0.5), 0.5, -0.5, 1.5) * ph
        c.line(x, ph - top, x2, ph - top2)
    elif kind == "ink":
        points = obj.get("points") or []
        if len(points) > MAX_INK_POINTS:
            raise ValueError("ink path contains too many points")
        if len(points) >= 2:
            path = c.beginPath()
            first = points[0]
            path.moveTo(
                finite_float(first[0], 0.0, -0.5, 1.5) * pw,
                ph - finite_float(first[1], 0.0, -0.5, 1.5) * ph,
            )
            for point in points[1:]:
                path.lineTo(
                    finite_float(point[0], 0.0, -0.5, 1.5) * pw,
                    ph - finite_float(point[1], 0.0, -0.5, 1.5) * ph,
                )
            c.drawPath(path, stroke=1, fill=0)
    c.restoreState()


def draw_watermark(c, obj, pw, ph):
    text = str(obj.get("text", "CONFIDENTIAL"))[:200]
    size = finite_float(obj.get("fontSize", 56) or 56, 56.0, 6.0, 300.0)
    rotation = finite_float(obj.get("rotation", 45), 45.0, -360.0, 360.0)
    opacity = opacity_value(obj.get("opacity", 0.18))
    font = font_for(obj.get("fontFamily"), True)
    tiled = bool(obj.get("tiled", False))
    width = pdfmetrics.stringWidth(text, font, size)
    ascent, descent = pdfmetrics.getAscentDescent(font, size)
    height = ascent - descent
    c.saveState()
    c.setFillColor(color(obj.get("color", "#6b7280")), alpha=opacity)
    if tiled:
        tile_size = max(10.0, min(size, min(pw, ph) * 0.2))
        tw = pdfmetrics.stringWidth(text, font, tile_size)
        step_x = max(tw * 1.45, tile_size * 4.0)
        step_y = max(tile_size * 4.2, 90.0)
        c.setFont(font, tile_size)
        c.translate(pw / 2.0, ph / 2.0)
        c.rotate(rotation)
        diag = math.hypot(pw, ph)
        y = -diag
        row = 0
        while y <= diag:
            x = -diag + (step_x / 2.0 if row % 2 else 0.0)
            while x <= diag:
                c.drawString(x - tw / 2.0, y, text)
                x += step_x
            y += step_y
            row += 1
    else:
        sine = abs(math.sin(math.radians(rotation)))
        cosine = abs(math.cos(math.radians(rotation)))
        scale = min(
            1.0,
            0.9 * pw / max(1.0, width * cosine + height * sine),
            0.9 * ph / max(1.0, width * sine + height * cosine),
        )
        c.setFont(font, size * scale)
        c.translate(pw / 2.0, ph / 2.0)
        c.rotate(rotation)
        c.drawString(-width * scale / 2.0, -(ascent + descent) * scale / 2.0, text)
    c.restoreState()


def draw_objects(c, objects, width, height, image_cache):
    for obj in objects:
        if not isinstance(obj, dict):
            raise ValueError("invalid overlay object")
        kind = str(obj.get("type", ""))
        if kind in ("text", "signature-text"):
            draw_text(c, obj, width, height)
        elif kind in ("image", "signature"):
            draw_image(c, obj, width, height, image_cache)
        elif kind == "watermark":
            draw_watermark(c, obj, width, height)
        else:
            draw_shape(c, obj, width, height)


def apply_rotation_transform(c, width, height, rotation):
    """Map upright top-left overlay coords onto the unrotated page box."""
    if rotation == 90:
        c.translate(0, height)
        c.rotate(-90)
    elif rotation == 180:
        c.translate(width, height)
        c.rotate(180)
    elif rotation == 270:
        c.translate(width, 0)
        c.rotate(90)


def format_sequence_text(template, number, total, context):
    text = str(template)
    # Support padded Bates placeholders like {n:06d}.
    def replace_num(match):
        digits = max(1, min(12, int(match.group(1))))
        return str(number).zfill(digits)

    text = re.sub(r"\{n:0(\d+)d\}", replace_num, text)
    text = text.replace("{n}", str(number)).replace("{total}", str(total))
    for key, value in context.items():
        text = text.replace("{" + key + "}", str(value))
    return text


def selected_page_set(spec, total):
    if not spec or str(spec).strip().lower() in ("all", "1-z"):
        return set(range(total))
    raw = str(spec).strip().lower()
    if raw == "odd":
        return {i for i in range(total) if (i + 1) % 2 == 1}
    if raw == "even":
        return {i for i in range(total) if (i + 1) % 2 == 0}
    out = set()
    for part in raw.split(","):
        token = part.strip()
        if not token:
            continue
        if "-" in token:
            a, b = token.split("-", 1)
            start = total if a.strip() == "z" else int(a.strip())
            end = total if b.strip() == "z" else int(b.strip())
            if start < 1 or end > total or start > end:
                raise ValueError("page range out of bounds")
            for page in range(start, end + 1):
                out.add(page - 1)
        else:
            page = total if token == "z" else int(token)
            if page < 1 or page > total:
                raise ValueError("page number out of bounds")
            out.add(page - 1)
    return out


def main():
    payload = json.load(sys.stdin)
    source = payload["input"]
    output = payload["output"]
    pages = payload.get("pages") or {}
    shared = payload.get("all") or []
    sequence = payload.get("sequence") or {}
    target_pages_spec = payload.get("target_pages")
    skip_first = bool(payload.get("skip_first", False))
    underlay = bool(payload.get("underlay", False))
    today = datetime.date.today().isoformat()
    context = {
        "date": today,
        "filename": str(payload.get("filename", ""))[:120],
        "title": str(payload.get("title", ""))[:120],
    }

    register_fonts()
    image_cache = {}
    with pikepdf.open(source) as pdf:
        total = len(pdf.pages)
        allowed_pages = selected_page_set(target_pages_spec, total)
        if skip_first:
            allowed_pages.discard(0)
        if not context["title"]:
            try:
                if "/Info" in pdf.trailer and "/Title" in pdf.trailer["/Info"]:
                    context["title"] = str(pdf.trailer["/Info"]["/Title"])[:120]
            except Exception:
                pass
        targets = {}
        for index in range(total):
            objects = list(pages.get(str(index + 1)) or [])
            if index in allowed_pages:
                objects.extend(shared)
                if sequence and isinstance(sequence.get("objects"), list):
                    start = int(sequence.get("start", 1))
                    seq_skip = bool(sequence.get("skip_first", False))
                    if not (seq_skip and index == 0):
                        offset = index - (1 if seq_skip else 0)
                        number = start + offset
                        end_num = start + total - 1 - (1 if seq_skip else 0)
                        for template in sequence["objects"]:
                            item = dict(template)
                            if "text" in item:
                                item["text"] = format_sequence_text(
                                    item["text"], number, end_num, context
                                )
                            if sequence.get("mirror_even") and (index + 1) % 2 == 0:
                                align = item.get("align")
                                if align == "left":
                                    item["align"] = "right"
                                    item["x"] = max(0.0, 1.0 - float(item.get("x", 0.06)) - float(item.get("w", 0.5)))
                                elif align == "right":
                                    item["align"] = "left"
                                    item["x"] = max(0.0, 1.0 - float(item.get("x", 0.44)) - float(item.get("w", 0.5)))
                            objects.append(item)
            if objects:
                targets[index] = objects

        if targets:
            # Build all overlay pages in one PDF in memory so fonts are embedded once.
            buffer = io.BytesIO()
            c = canvas.Canvas(buffer, pageCompression=1)
            ordered = sorted(targets.items())
            for index, objects in ordered:
                page = pdf.pages[index]
                x0, y0, x1, y1 = visible_box(page)
                raw_w, raw_h = x1 - x0, y1 - y0
                if raw_w <= 1 or raw_h <= 1:
                    c.setPageSize((1, 1))
                    c.showPage()
                    continue
                rotation = effective_rotation(page)
                c.setPageSize((raw_w, raw_h))
                c.saveState()
                if rotation:
                    apply_rotation_transform(c, raw_w, raw_h, rotation)
                    draw_w, draw_h = (raw_h, raw_w) if rotation in (90, 270) else (raw_w, raw_h)
                else:
                    draw_w, draw_h = raw_w, raw_h
                draw_objects(c, objects, draw_w, draw_h, image_cache)
                c.restoreState()
                c.showPage()
            c.save()
            buffer.seek(0)
            with pikepdf.open(buffer) as overlay_pdf:
                for pos, (index, _objects) in enumerate(ordered):
                    page = pdf.pages[index]
                    x0, y0, x1, y1 = visible_box(page)
                    if (x1 - x0) <= 1 or (y1 - y0) <= 1:
                        continue
                    rect = pikepdf.Rectangle(x0, y0, x1, y1)
                    if underlay:
                        page.add_underlay(overlay_pdf.pages[pos], rect=rect)
                    else:
                        page.add_overlay(overlay_pdf.pages[pos], rect=rect)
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
