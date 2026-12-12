"""Shared helpers for DocForge Desktop PDF helper scripts.

All coordinates in the application are "oriented page coordinates": points
measured from the top-left of the page as displayed, after applying CropBox and
the page /Rotate value. PDF content streams use unrotated user space with a
bottom-left origin.
"""

import json
import math
import os
import subprocess
import sys

import pikepdf


class HelperError(Exception):
    def __init__(self, message, code="helper_failed"):
        super().__init__(message)
        self.message = message
        self.code = code


def emit(payload, status=0):
    sys.stdout.write(json.dumps(payload, ensure_ascii=False))
    sys.stdout.write("\n")
    sys.stdout.flush()
    sys.exit(status)


def fail(message, code="helper_failed"):
    emit({"ok": False, "error": message, "code": code}, 2)


def load_plan(path):
    try:
        with open(path, "r", encoding="utf-8") as handle:
            return json.load(handle)
    except Exception as exc:  # noqa: BLE001 - surfaced to the application
        raise HelperError("Cannot read the editor plan: %s" % exc) from exc


def page_rotation(page):
    try:
        return int(page.get("/Rotate", 0)) % 360
    except Exception:  # noqa: BLE001
        return 0


def box(page, name):
    value = page.get(name)
    if value is None:
        value = page.get("/MediaBox")
    return tuple(float(v) for v in value)


def crop_box(page):
    return box(page, "/CropBox")


def media_box(page):
    return box(page, "/MediaBox")


def oriented_size(page):
    x0, y0, x1, y1 = crop_box(page)
    width = abs(x1 - x0)
    height = abs(y1 - y0)
    if page_rotation(page) in (90, 270):
        return height, width
    return width, height


def user_to_oriented(page, x, y):
    cx0, cy0, cx1, cy1 = crop_box(page)
    rotation = page_rotation(page)
    if rotation == 90:
        return y - cy0, x - cx0
    if rotation == 180:
        return cx1 - x, y - cy0
    if rotation == 270:
        return cy1 - y, cx1 - x
    return x - cx0, cy1 - y


def oriented_to_user(page, ox, oy):
    cx0, cy0, cx1, cy1 = crop_box(page)
    rotation = page_rotation(page)
    if rotation == 90:
        return cx0 + oy, cy0 + ox
    if rotation == 180:
        return cx1 - ox, cy0 + oy
    if rotation == 270:
        return cx1 - oy, cy1 - ox
    return cx0 + ox, cy1 - oy


def rect_to_oriented(page, x0, y0, x1, y1):
    points = [
        user_to_oriented(page, x0, y0),
        user_to_oriented(page, x1, y0),
        user_to_oriented(page, x0, y1),
        user_to_oriented(page, x1, y1),
    ]
    xs = [point[0] for point in points]
    ys = [point[1] for point in points]
    return min(xs), min(ys), max(xs), max(ys)


def oriented_crop_rect(page):
    width, height = oriented_size(page)
    return 0.0, 0.0, width, height


def display_crop_to_user_crop(page, left, top, right, bottom, rotation=None):
    """Map display-space crop margins to an unrotated CropBox."""
    cx0, cy0, cx1, cy1 = crop_box(page)
    if rotation is None:
        rotation = page_rotation(page)
    rotation = int(rotation) % 360
    if rotation == 90:
        return cx0 + top, cy0 + left, cx1 - bottom, cy1 - right
    if rotation == 180:
        return cx0 + right, cy0 + bottom, cx1 - left, cy1 - top
    if rotation == 270:
        return cx0 + bottom, cy0 + right, cx1 - top, cy1 - left
    return cx0 + left, cy0 + bottom, cx1 - right, cy1 - top


def clamp_crop(crop, media):
    x0, y0, x1, y1 = crop
    mx0, my0, mx1, my1 = media
    x0, x1 = sorted((x0, x1))
    y0, y1 = sorted((y0, y1))
    mx0, mx1 = sorted((mx0, mx1))
    my0, my1 = sorted((my0, my1))
    x0 = max(mx0, min(x0, mx1))
    x1 = max(mx0, min(x1, mx1))
    y0 = max(my0, min(y0, my1))
    y1 = max(my0, min(y1, my1))
    if x1 - x0 < 8 or y1 - y0 < 8:
        raise HelperError("The crop area is too small")
    return QRectLike(x0, y0, x1, y1)


class QRectLike:
    def __init__(self, x0, y0, x1, y1):
        self.x0 = x0
        self.y0 = y0
        self.x1 = x1
        self.y1 = y1


def find_font(family, bold=False, italic=False):
    style = ""
    if bold and italic:
        style = "Bold Italic"
    elif bold:
        style = "Bold"
    elif italic:
        style = "Italic"
    pattern = family
    if style:
        pattern = "%s:style=%s" % (family, style)
    if family == "DejaVu Sans":
        suffix = ""
        if bold and italic:
            suffix = "-BoldOblique"
        elif bold:
            suffix = "-Bold"
        elif italic:
            suffix = "-Oblique"
        candidate = "/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf" % suffix
        if os.path.exists(candidate):
            return candidate
    try:
        result = subprocess.run(
            ["fc-match", "-f", "%{file}", pattern],
            capture_output=True,
            text=True,
            timeout=5,
        )
        path = result.stdout.strip()
        if path and os.path.exists(path):
            return path
    except Exception:  # noqa: BLE001
        pass
    return None


def color_components(value, default=None):
    if not value:
        if default is None:
            return None
        return color_components(default)
    text = str(value)
    if text.startswith("#") and len(text) in (7, 9):
        red = int(text[1:3], 16) / 255.0
        green = int(text[3:5], 16) / 255.0
        blue = int(text[5:7], 16) / 255.0
        alpha = int(text[7:9], 16) / 255.0 if len(text) == 9 else 1.0
        return red, green, blue, alpha
    return 0, 0, 0, 1.0


def finite_number(value, fallback=0.0):
    try:
        number = float(value)
        if math.isfinite(number):
            return number
    except Exception:  # noqa: BLE001
        pass
    return fallback
