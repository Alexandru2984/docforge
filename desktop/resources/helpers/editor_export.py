"""Flatten DocForge editor overlays into a PDF without rasterizing it.

The original page content and fonts are preserved. Overlay objects are drawn
into a vector overlay PDF (ReportLab) using the same oriented coordinates as
the preview, then placed on the matching page with pikepdf. Page rotation,
CropBox and non-zero origins are undone when converting to PDF user space so
the final placement matches the editor preview.
"""

import argparse
import math
import os

import pikepdf
from reportlab.lib.colors import Color
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas

import native_text
import pdf_common


FONT_CACHE = {}


def font_name_for(obj):
    family = (obj.get("fontFamily") or "DejaVu Sans").strip() or "DejaVu Sans"
    bold = bool(obj.get("bold"))
    italic = bool(obj.get("italic"))
    key = (family, bold, italic)
    if key in FONT_CACHE:
        return FONT_CACHE[key]
    alias = "DF_%d" % len(FONT_CACHE)
    path = pdf_common.find_font(family, bold, italic)
    if path:
        try:
            pdfmetrics.registerFont(TTFont(alias, path))
            FONT_CACHE[key] = alias
            return alias
        except Exception:  # noqa: BLE001
            pass
    # Built-in fallback: only Latin-1 text is representable. The caller gets a
    # clear error when a character cannot be encoded instead of a silent
    # substitution with different geometry.
    fallback = "Helvetica-BoldOblique" if bold and italic else (
        "Helvetica-Bold" if bold else ("Helvetica-Oblique" if italic else "Helvetica")
    )
    FONT_CACHE[key] = fallback
    return fallback


def rotate_point(point, center, angle_degrees):
    if not angle_degrees:
        return point
    angle = math.radians(angle_degrees)
    cosine = math.cos(angle)
    sine = math.sin(angle)
    dx = point[0] - center[0]
    dy = point[1] - center[1]
    return (
        center[0] + dx * cosine - dy * sine,
        center[1] + dx * sine + dy * cosine,
    )


def rect_center(rect):
    return rect[0] + rect[2] / 2.0, rect[1] + rect[3] / 2.0


def object_point(page, obj, point):
    center = rect_center(obj["rect"])
    oriented = rotate_point(point, center, float(obj.get("rotation", 0.0)))
    user_x, user_y = pdf_common.oriented_to_user(page, oriented[0], oriented[1])
    cx0, cy0, _cx1, _cy1 = pdf_common.crop_box(page)
    return user_x - cx0, user_y - cy0


def object_rect_corners(page, obj, rect=None):
    source = rect or obj["rect"]
    x, y, width, height = source
    corners = [(x, y), (x + width, y), (x + width, y + height), (x, y + height)]
    return [object_point(page, obj, corner) for corner in corners]


def color(value, default_alpha=1.0):
    components = pdf_common.color_components(value)
    if components is None:
        return None
    red, green, blue, alpha = components
    return Color(red, green, blue, alpha=alpha * default_alpha)


def apply_opacity(c, obj):
    opacity = max(0.0, min(1.0, float(obj.get("opacity", 1.0))))
    c.setFillAlpha(opacity)
    c.setStrokeAlpha(opacity)
    return opacity


def draw_text(c, page, obj):
    lines = obj.get("lines") or []
    if not lines:
        return
    fill = color(obj.get("fill"))
    border = color(obj.get("border"))
    border_width = float(obj.get("borderWidth", 0.0))
    if fill or (border and border_width > 0):
        corners = object_rect_corners(page, obj)
        path = c.beginPath()
        path.moveTo(*corners[0])
        for point in corners[1:]:
            path.lineTo(*point)
        path.close()
        if fill:
            c.setFillColor(fill)
            c.drawPath(path, stroke=border is not None and border_width > 0, fill=1)
        if border and border_width > 0:
            c.setStrokeColor(border)
            c.setLineWidth(border_width)
            c.drawPath(path, stroke=1, fill=0)
    font = font_name_for(obj)
    size = float(obj.get("pointSize", 14.0))
    text_color = color(obj.get("color")) or Color(0, 0, 0)
    c.setFillColor(text_color)
    rotation = float(obj.get("rotation", 0.0))
    center = rect_center(obj["rect"])
    for line in lines:
        baseline = float(line.get("baseline", 0.0))
        words = line.get("words") or [{"text": line.get("text", ""), "x": line.get("x", 0.0)}]
        for word in words:
            oriented = (
                obj["rect"][0] + float(word.get("x", 0.0)),
                obj["rect"][1] + baseline,
            )
            start = object_point(page, obj, oriented)
            direction = rotate_point(
                (
                    obj["rect"][0] + float(word.get("x", 0.0)) + 1.0,
                    obj["rect"][1] + baseline,
                ),
                center,
                rotation,
            )
            end = object_point(page, obj, direction)
            angle = math.degrees(math.atan2(end[1] - start[1], end[0] - start[0]))
            c.saveState()
            c.translate(start[0], start[1])
            c.rotate(angle)
            try:
                c.setFont(font, size)
                c.drawString(0, 0, str(word.get("text", "")))
            except UnicodeEncodeError as exc:
                raise pdf_common.HelperError(
                    "The selected font cannot render this text: %s" % exc
                ) from exc
            c.restoreState()

        line_width = float(line.get("width", 0.0))
        if obj.get("underline") or obj.get("strikeout"):
            x0 = obj["rect"][0] + float(line.get("x", 0.0))
            y0 = obj["rect"][1] + baseline
            x1 = x0 + line_width
            for offset, enabled in ((0.09 * size, obj.get("underline")),
                                    (-0.28 * size, obj.get("strikeout"))):
                if not enabled:
                    continue
                start = object_point(page, obj, (x0, y0 + offset))
                end = object_point(page, obj, (x1, y0 + offset))
                c.setStrokeColor(text_color)
                c.setLineWidth(max(0.5, size * 0.05))
                c.line(start[0], start[1], end[0], end[1])


def draw_shape(c, page, obj):
    shape = obj.get("type")
    fill = color(obj.get("fill"))
    border = color(obj.get("border"))
    border_width = float(obj.get("borderWidth", 0.0))
    rotation = float(obj.get("rotation", 0.0))
    center = rect_center(obj["rect"])

    if shape in ("rect", "highlight"):
        corners = object_rect_corners(page, obj)
        path = c.beginPath()
        path.moveTo(*corners[0])
        for point in corners[1:]:
            path.lineTo(*point)
        path.close()
        if fill:
            c.setFillColor(fill)
            c.drawPath(path, stroke=border_width > 0 and border is not None,
                       fill=1)
        if border_width > 0 and border:
            c.setStrokeColor(border)
            c.setLineWidth(border_width)
            c.drawPath(path, stroke=1, fill=0)
        return

    if shape == "ellipse":
        points = []
        for step in range(64):
            angle = 2.0 * math.pi * step / 64.0
            local = (
                obj["rect"][0] + obj["rect"][2] * (0.5 + 0.5 * math.cos(angle)),
                obj["rect"][1] + obj["rect"][3] * (0.5 + 0.5 * math.sin(angle)),
            )
            points.append(object_point(page, obj, local))
        path = c.beginPath()
        path.moveTo(*points[0])
        for point in points[1:]:
            path.lineTo(*point)
        path.close()
        if fill:
            c.setFillColor(fill)
            c.drawPath(path, stroke=False, fill=1)
        if border_width > 0 and border:
            c.setStrokeColor(border)
            c.setLineWidth(border_width)
            c.drawPath(path, stroke=1, fill=0)
        return

    if shape in ("line", "ink", "signature"):
        points = obj.get("points") or []
        if len(points) < 2:
            return
        mapped = [object_point(page, obj, (point[0], point[1])) for point in points]
        path = c.beginPath()
        path.moveTo(*mapped[0])
        for point in mapped[1:]:
            path.lineTo(*point)
        c.setStrokeColor(border or Color(0, 0, 0))
        c.setLineWidth(max(0.4, border_width))
        c.drawPath(path, stroke=1, fill=0)


def draw_image(c, page, obj):
    path = obj.get("imagePath") or ""
    if not path or not os.path.exists(path):
        raise pdf_common.HelperError("An overlay image is missing: %s" % path)
    rotation = float(obj.get("rotation", 0.0))
    center = rect_center(obj["rect"])
    corners = object_rect_corners(page, obj)
    # Using the mapped first edge for orientation and the mapped height for
    # size keeps the image aligned with the same rotation as the preview.
    left_top = corners[0]
    right_top = corners[1]
    left_bottom = corners[3]
    width = math.hypot(right_top[0] - left_top[0], right_top[1] - left_top[1])
    height = math.hypot(left_bottom[0] - left_top[0], left_bottom[1] - left_top[1])
    angle = math.degrees(
        math.atan2(right_top[1] - left_top[1], right_top[0] - left_top[0])
    )
    c.saveState()
    c.translate(left_top[0], left_top[1])
    c.rotate(angle)
    c.drawImage(path, 0, -height, width=width, height=height, mask="auto")
    c.restoreState()


def draw_page_objects(c, page, objects):
    for obj in objects:
        if not obj.get("visible", True):
            continue
        c.saveState()
        apply_opacity(c, obj)
        shape = obj.get("type")
        if shape in ("text", "stamp"):
            draw_text(c, page, obj)
        elif shape == "image":
            draw_image(c, page, obj)
        elif shape in ("rect", "highlight", "ellipse", "line", "ink", "signature"):
            draw_shape(c, page, obj)
        c.restoreState()


def build_overlay_pdf(source_pdf, plan, overlay_path):
    pages = plan.get("pages") or {}
    if isinstance(pages, list):
        pages_by_index = {int(entry.get("page", index)): entry for index, entry in enumerate(pages)}
    else:
        pages_by_index = {int(key): value for key, value in pages.items()}

    c = canvas.Canvas(overlay_path, pageCompression=1)
    for index, page in enumerate(source_pdf.pages):
        cx0, cy0, cx1, cy1 = pdf_common.crop_box(page)
        width = abs(cx1 - cx0)
        height = abs(cy1 - cy0)
        c.setPageSize((width, height))
        entry = pages_by_index.get(index, {})
        objects = entry.get("objects") or []
        if objects:
            draw_page_objects(c, page, objects)
        c.showPage()
    c.save()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("plan")
    args = parser.parse_args()
    try:
        plan = pdf_common.load_plan(args.plan)
        source = plan["source"]
        output = plan["output"]
        pdf = pikepdf.Pdf.open(source)
        replacements = plan.get("replacements") or []
        if replacements:
            native_text.apply_replacements(pdf, replacements)

        overlay_path = output + ".overlay.pdf"
        build_overlay_pdf(pdf, plan, overlay_path)
        overlay = pikepdf.Pdf.open(overlay_path)
        if len(overlay.pages) != len(pdf.pages):
            raise pdf_common.HelperError("The editor overlay page count is inconsistent")
        for index, page in enumerate(pdf.pages):
            cx0, cy0, cx1, cy1 = pdf_common.crop_box(page)
            form = overlay.pages[index].as_form_xobject()
            name = page.add_resource(form, pikepdf.Name("/XObject"))
            placement = (
                "q 1 0 0 1 %.6f %.6f cm /%s Do Q\n"
                % (cx0, cy0, str(name).lstrip("/"))
            ).encode("ascii")
            page.contents_add(pdf.make_stream(placement))
        pdf.save(output)
        overlay.close()
        pdf.close()
        try:
            os.remove(overlay_path)
        except OSError:
            pass
        pdf_common.emit({"ok": True, "output": output})
    except pdf_common.HelperError as exc:
        pdf_common.fail(exc.message, exc.code)
    except Exception as exc:  # noqa: BLE001
        pdf_common.fail(str(exc))


if __name__ == "__main__":
    main()
