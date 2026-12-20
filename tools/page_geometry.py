"""Geometry shared by helpers that work in the visible PDF page area."""
import math


def _finite(value, name="coordinate"):
    number = float(value)
    if not math.isfinite(number):
        raise ValueError(f"non-finite {name}")
    return number


def normalize_rect(values):
    x0, y0, x1, y1 = (_finite(v) for v in values)
    return (min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1))


def visible_box(page):
    media = normalize_rect(page.mediabox)
    crop = normalize_rect(page.cropbox)
    box = (
        max(media[0], crop[0]), max(media[1], crop[1]),
        min(media[2], crop[2]), min(media[3], crop[3]),
    )
    if box[2] <= box[0] or box[3] <= box[1]:
        raise ValueError("page has no visible area")
    return box


def effective_rotation(page):
    """Resolve /Rotate including inheritance from ancestor /Pages nodes."""
    raw = getattr(page, "Rotate", None)
    if raw is None:
        node = page.obj
        seen = set()
        while node is not None:
            objgen = getattr(node, "objgen", (0, 0))
            if objgen != (0, 0):
                if objgen in seen:
                    break
                seen.add(objgen)
            if "/Rotate" in node:
                raw = node["/Rotate"]
                break
            node = node.get("/Parent")
    try:
        angle = int(raw or 0) % 360
    except Exception:
        raise ValueError("invalid page rotation")
    if angle not in (0, 90, 180, 270):
        raise ValueError("unsupported page rotation")
    return angle


def visible_page_size(page):
    """Return (width, height) in points after accounting for /UserUnit and /Rotate."""
    x0, y0, x1, y1 = visible_box(page)
    unit = _finite(page.obj.get("/UserUnit", 1), "UserUnit")
    if unit <= 0 or unit > 75000:
        raise ValueError("invalid page unit")
    width, height = (x1 - x0) * unit, (y1 - y0) * unit
    rotation = effective_rotation(page)
    if rotation in (90, 270):
        width, height = height, width
    return width, height, rotation
