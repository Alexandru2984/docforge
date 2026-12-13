"""Create native PDF annotations while preserving existing content.

Supported additions: Square, Text note, Highlight and Underline. Existing
annotations, form widgets and unsupported subtype are left untouched.
"""

import argparse
import datetime
import io
import math
import sys
import tempfile

import pikepdf
from reportlab.lib.colors import Color
from reportlab.pdfgen import canvas

import pdf_common


def color_array(value):
    components = pdf_common.color_components(value, "#2f6bd8")
    return [components[0], components[1], components[2]]


def oriented_rect_to_user(page, rect):
    x, y, width, height = [pdf_common.finite_number(v) for v in rect]
    points = [
        pdf_common.oriented_to_user(page, x, y),
        pdf_common.oriented_to_user(page, x + width, y),
        pdf_common.oriented_to_user(page, x, y + height),
        pdf_common.oriented_to_user(page, x + width, y + height),
    ]
    xs = [point[0] for point in points]
    ys = [point[1] for point in points]
    return min(xs), min(ys), max(xs), max(ys)


def quad_points(page, rect):
    x, y, width, height = [pdf_common.finite_number(v) for v in rect]
    tl = pdf_common.oriented_to_user(page, x, y)
    tr = pdf_common.oriented_to_user(page, x + width, y)
    bl = pdf_common.oriented_to_user(page, x, y + height)
    br = pdf_common.oriented_to_user(page, x + width, y + height)
    return [tl[0], tl[1], tr[0], tr[1], bl[0], bl[1], br[0], br[1]]


def text_string(value):
    return pikepdf.String(str(value))


def annotation_rgb(annot):
    values = annot.get("/C")
    if values is None or len(values) < 3:
        return Color(0.18, 0.42, 0.85)
    try:
        return Color(
            max(0.0, min(1.0, float(values[0]))),
            max(0.0, min(1.0, float(values[1]))),
            max(0.0, min(1.0, float(values[2]))),
        )
    except Exception:  # noqa: BLE001
        return Color(0.18, 0.42, 0.85)


def build_appearance(pdf, annot):
    """Generate a deterministic appearance stream for supported annotations."""
    subtype = str(annot.get("/Subtype", ""))
    if subtype not in ("/Square", "/Text", "/Highlight", "/Underline", "/Line", "/Ink"):
        return
    rect = annot.get("/Rect")
    if rect is None or len(rect) != 4:
        return
    x0, y0, x1, y1 = [float(value) for value in rect]
    width = max(2.0, x1 - x0)
    height = max(2.0, y1 - y0)
    color = annotation_rgb(annot)
    opacity = max(0.05, min(1.0, float(annot.get("/CA", 1.0) or 1.0)))
    border = annot.get("/Border")
    border_width = 1.0
    if border is not None and len(border) >= 3:
        try:
            border_width = max(0.4, float(border[2]))
        except Exception:  # noqa: BLE001
            border_width = 1.0
    buffer = io.BytesIO()
    drawing = canvas.Canvas(buffer, pagesize=(width, height), pageCompression=1)
    drawing.setStrokeColor(color)
    drawing.setFillColor(color)
    drawing.setLineWidth(border_width)
    if subtype == "/Square":
        drawing.setFillAlpha(min(0.12, opacity))
        drawing.rect(border_width / 2, border_width / 2,
                     width - border_width, height - border_width,
                     fill=1, stroke=1)
    elif subtype == "/Text":
        drawing.setFillAlpha(opacity)
        drawing.roundRect(1, 1, width - 2, height - 2, min(4, width / 4),
                          fill=1, stroke=1)
        drawing.setFillColor(Color(1, 1, 1))
        drawing.setLineWidth(max(1.0, width * 0.09))
        center = width / 2
        drawing.line(center, height * 0.28, center, height * 0.68)
        drawing.circle(center, height * 0.18, width * 0.055, fill=1, stroke=0)
    elif subtype == "/Highlight":
        drawing.setFillAlpha(min(0.35, opacity))
        drawing.rect(0, 0, width, height, fill=1, stroke=0)
    elif subtype == "/Underline":
        drawing.setLineWidth(max(1.0, border_width))
        drawing.line(0, 1.5, width, 1.5)
    elif subtype == "/Line":
        points = annot.get("/L")
        if points is not None and len(points) == 4:
            drawing.line(float(points[0]) - x0, float(points[1]) - y0,
                         float(points[2]) - x0, float(points[3]) - y0)
        else:
            drawing.line(0, 0, width, height)
    elif subtype == "/Ink":
        paths = annot.get("/InkList")
        if paths is not None:
            for path in paths:
                if len(path) < 4:
                    continue
                drawing.saveState()
                p = drawing.beginPath()
                p.moveTo(float(path[0]) - x0, float(path[1]) - y0)
                for index in range(2, len(path) - 1, 2):
                    p.lineTo(float(path[index]) - x0, float(path[index + 1]) - y0)
                drawing.drawPath(p, stroke=1, fill=0)
                drawing.restoreState()
    drawing.showPage()
    drawing.save()
    buffer.seek(0)
    with tempfile.NamedTemporaryFile(suffix=".pdf") as temporary:
        temporary.write(buffer.read())
        temporary.flush()
        with pikepdf.open(temporary.name) as overlay:
            page = overlay.pages[0]
            contents = page.obj.get("/Contents")
            if contents is None:
                return
            try:
                data = contents.read_bytes()
            except Exception:  # noqa: BLE001
                data = b"".join(item.read_bytes() for item in contents)
            form = pikepdf.Stream(pdf, data)
            form["/Type"] = pikepdf.Name("/XObject")
            form["/Subtype"] = pikepdf.Name("/Form")
            form["/BBox"] = pikepdf.Array([0, 0, width, height])
            annot["/AP"] = pikepdf.Dictionary(
                {"/N": pdf.make_indirect(form)})


def add_annotation(pdf, page, spec):
    kind = spec.get("type", "square")
    x0, y0, x1, y1 = oriented_rect_to_user(page, spec["rect"])
    author = spec.get("author") or "DocForge"
    contents = spec.get("contents") or ""
    color = color_array(spec.get("color"))
    opacity = max(0.0, min(1.0, pdf_common.finite_number(spec.get("opacity"), 0.5)))
    now = datetime.datetime.now().strftime("D:%Y%m%d%H%M%S")

    annot = pikepdf.Dictionary(
        {
            "/Type": pikepdf.Name("/Annot"),
            "/Rect": pikepdf.Array([x0, y0, x1, y1]),
            "/C": pikepdf.Array(color),
            "/CA": opacity,
            "/Contents": text_string(contents),
            "/T": text_string(author),
            "/M": text_string(now),
            "/F": 4,
            "/Border": pikepdf.Array([0, 0, 1]),
        }
    )
    if kind == "square":
        annot["/Subtype"] = pikepdf.Name("/Square")
    elif kind == "text":
        annot["/Subtype"] = pikepdf.Name("/Text")
        annot["/Name"] = pikepdf.Name("/Comment")
        annot["/Open"] = False
        annot["/Contents"] = text_string(contents or "Note")
    elif kind in ("highlight", "underline"):
        annot["/Subtype"] = pikepdf.Name(
            "/Highlight" if kind == "highlight" else "/Underline"
        )
        annot["/QuadPoints"] = pikepdf.Array(quad_points(page, spec["rect"]))
        annot["/CA"] = opacity
    elif kind == "line":
        points = spec.get("points") or [
            [spec["rect"][0], spec["rect"][1]],
            [spec["rect"][0] + spec["rect"][2], spec["rect"][1] + spec["rect"][3]],
        ]
        converted = [pdf_common.oriented_to_user(page, p[0], p[1]) for p in points]
        annot["/Subtype"] = pikepdf.Name("/Line")
        annot["/L"] = pikepdf.Array(
            [converted[0][0], converted[0][1], converted[-1][0], converted[-1][1]]
        )
        annot["/Border"] = pikepdf.Array([0, 0, 2])
    elif kind == "ink":
        points = spec.get("points") or []
        if len(points) < 2:
            raise pdf_common.HelperError("Ink annotations require a path")
        converted = [pdf_common.oriented_to_user(page, p[0], p[1]) for p in points]
        annot["/Subtype"] = pikepdf.Name("/Ink")
        annot["/InkList"] = pikepdf.Array(
            [pikepdf.Array([coord for point in converted for coord in point])]
        )
        annot["/Border"] = pikepdf.Array([0, 0, 1.5])
    else:
        raise pdf_common.HelperError("Unsupported annotation type: %s" % kind)

    build_appearance(pdf, annot)
    annotations = page.obj.get("/Annots")
    if annotations is None:
        page.obj["/Annots"] = pdf_common.pikepdf.Array([pdf.make_indirect(annot)])
    else:
        annotations.append(pdf.make_indirect(annot))


def annotation_editable(annot):
    subtype = str(annot.get("/Subtype", ""))
    if subtype == "/Widget":
        return False, "Form widgets are not editable here"
    if subtype in ("/Link", "/Popup", "/Sig", "/Movie", "/Sound", "/FileAttachment"):
        return False, "Unsupported annotation type"
    if subtype not in ("/Square", "/Text", "/Highlight", "/Underline", "/Line", "/Ink"):
        return False, "Unsupported annotation type"
    if "/FT" in annot:
        return False, "Form fields are preserved as read-only"
    return True, ""


def annotation_color(annot):
    values = annot.get("/C")
    if values is None or len(values) < 3:
        return "#2f6bd8"
    try:
        return "#%02x%02x%02x" % (
            int(max(0.0, min(1.0, float(values[0]))) * 255),
            int(max(0.0, min(1.0, float(values[1]))) * 255),
            int(max(0.0, min(1.0, float(values[2]))) * 255),
        )
    except Exception:  # noqa: BLE001
        return "#2f6bd8"


def list_annotations(pdf):
    pages = []
    for page_index, page in enumerate(pdf.pages):
        annotations = page.obj.get("/Annots")
        entries = []
        if annotations is not None:
            for index in range(len(annotations)):
                annot = annotations[index]
                subtype = str(annot.get("/Subtype", ""))
                user_rect = annot.get("/Rect")
                oriented = [0, 0, 0, 0]
                if user_rect is not None and len(user_rect) == 4:
                    values = [float(v) for v in user_rect]
                    mapped = pdf_common.rect_to_oriented(
                        page, values[0], values[1], values[2], values[3]
                    )
                    oriented = [mapped[0], mapped[1], mapped[2] - mapped[0],
                                mapped[3] - mapped[1]]
                editable, reason = annotation_editable(annot)
                try:
                    contents = str(annot.get("/Contents", ""))
                except Exception:  # noqa: BLE001
                    contents = ""
                entries.append(
                    {
                        "index": index,
                        "subtype": subtype,
                        "rect": oriented,
                        "contents": contents,
                        "color": annotation_color(annot),
                        "opacity": float(annot.get("/CA", 1.0) or 1.0),
                        "editable": editable,
                        "reason": reason,
                    }
                )
        pages.append({"index": page_index, "annotations": entries})
    return pages


def edit_annotation(pdf, page, spec):
    annotations = page.obj.get("/Annots")
    if annotations is None:
        raise pdf_common.HelperError("The page has no annotations")
    index = int(spec.get("index", -1))
    if index < 0 or index >= len(annotations):
        raise pdf_common.HelperError("The annotation no longer exists")
    annot = annotations[index]
    editable, reason = annotation_editable(annot)
    if not editable:
        raise pdf_common.HelperError(reason)
    if spec.get("delete"):
        del annotations[index]
        return
    if "rect" in spec:
        x0, y0, x1, y1 = oriented_rect_to_user(page, spec["rect"])
        annot["/Rect"] = pikepdf.Array([x0, y0, x1, y1])
        subtype = str(annot.get("/Subtype", ""))
        if subtype in ("/Highlight", "/Underline"):
            annot["/QuadPoints"] = pikepdf.Array(quad_points(page, spec["rect"]))
    if "contents" in spec:
        annot["/Contents"] = text_string(spec["contents"])
    if "color" in spec:
        annot["/C"] = pikepdf.Array(color_array(spec["color"]))
    if "opacity" in spec:
        annot["/CA"] = max(0.0, min(1.0, float(spec["opacity"])))
    if "borderWidth" in spec:
        width = max(0.0, float(spec["borderWidth"]))
        annot["/Border"] = pikepdf.Array([0, 0, width])
    if "/AP" in annot:
        del annot["/AP"]
    build_appearance(pdf, annot)


def main():
    # Keep the original plan-file invocation working for the desktop job
    # processor, while also exposing explicit list/apply commands.
    if len(sys.argv) >= 2 and sys.argv[1] not in ("list", "apply"):
        sys.argv.insert(1, "apply")
    parser = argparse.ArgumentParser()
    subparsers = parser.add_subparsers(dest="command", required=True)
    list_parser = subparsers.add_parser("list")
    list_parser.add_argument("source")
    list_parser.add_argument("--page", type=int, default=-1)
    plan_parser = subparsers.add_parser("apply")
    plan_parser.add_argument("plan")
    args = parser.parse_args()
    try:
        if args.command == "list":
            pdf = pikepdf.Pdf.open(args.source)
            pages = list_annotations(pdf)
            if args.page >= 0:
                pages = [page for page in pages if page["index"] == args.page]
            pdf_common.emit({"ok": True, "pages": pages})
        else:
            plan = pdf_common.load_plan(args.plan)
            source = plan["source"]
            output = plan["output"]
            pdf = pikepdf.Pdf.open(source)
            for spec in plan.get("adds") or []:
                index = int(spec.get("page", 0))
                if index < 0 or index >= len(pdf.pages):
                    raise pdf_common.HelperError("Invalid annotation page index")
                add_annotation(pdf, pdf.pages[index], spec)
            for spec in plan.get("edits") or []:
                index = int(spec.get("page", 0))
                if index < 0 or index >= len(pdf.pages):
                    raise pdf_common.HelperError("Invalid annotation page index")
                edit_annotation(pdf, pdf.pages[index], spec)
            pdf.save(output)
            pdf_common.emit({"ok": True, "output": output})
    except pdf_common.HelperError as exc:
        pdf_common.fail(exc.message, exc.code)
    except Exception as exc:  # noqa: BLE001
        pdf_common.fail(str(exc))


if __name__ == "__main__":
    main()
