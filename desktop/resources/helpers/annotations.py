"""Create native PDF annotations while preserving existing content.

Supported additions: Square, Text note, Highlight and Underline. Existing
annotations, form widgets and unsupported subtype are left untouched.
"""

import argparse
import datetime
import math
import sys

import pikepdf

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
    if subtype not in ("/Square", "/Text", "/Highlight", "/Underline", "/Line"):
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
    # Existing appearance streams may still show the old geometry/content.
    # Removing them lets conforming readers regenerate a simple appearance.
    if "/AP" in annot:
        del annot["/AP"]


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
