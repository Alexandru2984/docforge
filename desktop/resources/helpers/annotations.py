"""Create native PDF annotations while preserving existing content.

Supported additions: Square, Text note, Highlight and Underline. Existing
annotations, form widgets and unsupported subtype are left untouched.
"""

import argparse
import datetime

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


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("plan")
    args = parser.parse_args()
    try:
        plan = pdf_common.load_plan(args.plan)
        source = plan["source"]
        output = plan["output"]
        pdf = pikepdf.Pdf.open(source)
        for spec in plan.get("adds") or []:
            index = int(spec.get("page", 0))
            if index < 0 or index >= len(pdf.pages):
                raise pdf_common.HelperError("Invalid annotation page index")
            add_annotation(pdf, pdf.pages[index], spec)
        pdf.save(output)
        pdf_common.emit({"ok": True, "output": output})
    except pdf_common.HelperError as exc:
        pdf_common.fail(exc.message, exc.code)
    except Exception as exc:  # noqa: BLE001
        pdf_common.fail(str(exc))


if __name__ == "__main__":
    main()
