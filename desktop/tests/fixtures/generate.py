#!/usr/bin/env python3
"""Generate small synthetic PDF fixtures for DocForge Desktop tests.

Only the standard library is used. The produced documents intentionally cover
mixed page sizes, CropBox offsets, non-zero MediaBox origins and page rotation
so geometry regressions can be detected without relying on real documents.

Usage: generate.py <output-directory>
"""
import os
import sys


def pdf_string(value):
    return "(" + value.replace("\\", "\\\\").replace("(", "\\(").replace(")", "\\)") + ")"


def build_pdf(path, pages, title="DocForge desktop fixture",
              font_base="Helvetica", form=False):
    """pages: list of dicts with width,height,text and optional keys:
    media_x, media_y, crop (x0,y0,x1,y1), rotate, font_size.
    """
    objects = []

    def add(body):
        objects.append(body)
        return len(objects)

    catalog = add("<< /Type /Catalog /Pages 2 0 R >>")
    pages_obj = add("<< /Type /Pages /Kids [] /Count 0 >>")
    font = add("<< /Type /Font /Subtype /Type1 /BaseFont /%s "
               "/Encoding /WinAnsiEncoding >>" % font_base)
    info = add("<< /Title %s /Producer (DocForge Desktop Fixtures) "
               "/Creator (DocForge Desktop Fixtures) >>" % pdf_string(title))

    kids = []
    for spec in pages:
        width = float(spec.get("width", 595))
        height = float(spec.get("height", 842))
        media_x = float(spec.get("media_x", 0))
        media_y = float(spec.get("media_y", 0))
        text = spec.get("text", "Synthetic page")
        size = float(spec.get("font_size", 24))
        # Place text relative to a sensible visible origin.
        tx = float(spec.get("text_x", 60))
        ty = float(spec.get("text_y", max(60.0, height - 100.0)))
        if "stream" in spec:
            stream = spec["stream"]
        else:
            stream = ("BT /F1 %g Tf %g %g Td %s Tj ET\n"
                      % (size, tx, ty, pdf_string(text)))
            # Add a second line so mulit-line selection has something to cover.
            stream += ("BT /F1 %g Tf %g %g Td %s Tj ET\n"
                       % (size * 0.6, tx, ty - size * 1.6,
                          pdf_string("Second line of synthetic text")))
        content = add("<< /Length %d >>\nstream\n%sendstream"
                      % (len(stream.encode("latin-1")), stream))
        extra = ""
        if "crop" in spec:
            x0, y0, x1, y1 = spec["crop"]
            extra += " /CropBox [%g %g %g %g]" % (x0, y0, x1, y1)
        if spec.get("rotate"):
            extra += " /Rotate %d" % int(spec["rotate"])
        page = add(
            "<< /Type /Page /Parent 2 0 R /MediaBox [%g %g %g %g]%s "
            "/Resources << /Font << /F1 %d 0 R >> >> /Contents %d 0 R >>"
            % (media_x, media_y, media_x + width, media_y + height, extra,
               font, content))
        kids.append(page)

    widget = None
    if form and kids:
        widget = add("<< /Type /Annot /Subtype /Widget /FT /Tx /T (Name) "
                     "/Rect [100 700 300 730] /P %d 0 R /F 4 "
                     "/DA (/Helv 12 Tf 0 g) /V (Existing value) >>" % kids[0])
        page_body = objects[kids[0] - 1]
        objects[kids[0] - 1] = page_body[:-2] + "/Annots [%d 0 R] >>" % widget
    objects[pages_obj - 1] = ("<< /Type /Pages /Kids [%s] /Count %d >>"
                              % (" ".join("%d 0 R" % k for k in kids), len(kids)))
    if widget:
        objects[catalog - 1] = (
            "<< /Type /Catalog /Pages 2 0 R /AcroForm << /Fields [%d 0 R] >> >>"
            % widget)
    else:
        objects[catalog - 1] = "<< /Type /Catalog /Pages 2 0 R >>"

    data = bytearray(b"%PDF-1.7\n%\xe2\xe3\xcf\xd3\n")
    offsets = [0]
    for index, body in enumerate(objects, start=1):
        offsets.append(len(data))
        data += ("%d 0 obj\n%s\nendobj\n" % (index, body)).encode("latin-1")
    xref_at = len(data)
    data += ("xref\n0 %d\n" % (len(objects) + 1)).encode("ascii")
    data += b"0000000000 65535 f \n"
    for offset in offsets[1:]:
        data += ("%010d 00000 n \n" % offset).encode("ascii")
    data += ("trailer\n<< /Size %d /Root %d 0 R /Info %d 0 R >>\n"
             "startxref\n%d\n%%%%EOF\n"
             % (len(objects) + 1, catalog, info, xref_at)).encode("ascii")
    with open(path, "wb") as handle:
        handle.write(data)


def main(outdir):
    os.makedirs(outdir, exist_ok=True)
    build_pdf(os.path.join(outdir, "simple.pdf"), [
        {"text": "Page one heading", "width": 595, "height": 842},
        {"text": "Page two heading", "width": 595, "height": 842},
        {"text": "Page three heading", "width": 595, "height": 842},
    ], title="Simple fixture")

    build_pdf(os.path.join(outdir, "mixed.pdf"), [
        {"text": "Portrait A4", "width": 595, "height": 842},
        {"text": "Landscape A5", "width": 595, "height": 420},
        {"text": "Tiny page", "width": 300, "height": 300, "font_size": 12,
         "text_x": 20, "text_y": 200},
    ], title="Mixed page sizes")

    build_pdf(os.path.join(outdir, "rotated.pdf"), [
        {"text": "Rotated ninety", "width": 595, "height": 842, "rotate": 90},
        {"text": "Rotated one eighty", "width": 595, "height": 842,
         "rotate": 180},
        {"text": "Rotated two seventy", "width": 595, "height": 842,
         "rotate": 270},
    ], title="Rotated pages")

    build_pdf(os.path.join(outdir, "cropped.pdf"), [
        {"text": "Crop offset page", "width": 595, "height": 842,
         "crop": (40, 60, 520, 780), "text_x": 80, "text_y": 700},
        {"text": "Non zero origin", "media_x": 20, "media_y": 30,
         "width": 595, "height": 842, "media_x_origin": True,
         "text_x": 80, "text_y": 700},
    ], title="Crop and origin fixture")

    build_pdf(os.path.join(outdir, "simple-unsupported.pdf"), [
        {"text": "Unsupported font heading", "width": 595, "height": 842},
    ], title="Unsupported font fixture", font_base="Times-Roman")

    build_pdf(os.path.join(outdir, "multirun.pdf"), [
        {"width": 595, "height": 842,
         "stream": ("BT /F1 20 Tf 60 700 Td (Multi ) Tj (run heading) Tj ET\n"
                    "BT /F1 20 Tf 60 640 Td (Mixed ) Tj /F1 12 Tf "
                    "(font sizes) Tj ET\n")},
    ], title="Multi-run text fixture")

    build_pdf(os.path.join(outdir, "positioned-text.pdf"), [
        {"stream": ("BT /F1 14 Tf 0.8 Tc 85 Tz 60 610 Td (Old) Tj "
                    "60 Ts (Position marker) Tj ET\n")},
    ], title="Independent text positions")

    build_pdf(os.path.join(outdir, "table.pdf"), [
        {"width": 595, "height": 842,
         "stream": ("BT /F1 12 Tf 60 720 Td (Name    Amount    Note) Tj ET\n"
                    "BT /F1 12 Tf 60 700 Td (Alpha   10.50    first) Tj ET\n"
                    "BT /F1 12 Tf 60 680 Td (Beta    20.25    second) Tj ET\n"
                    "BT /F1 12 Tf 60 660 Td (Gamma   30.75    =SUM) Tj ET\n")},
    ], title="Table extraction fixture")

    build_pdf(os.path.join(outdir, "blank.pdf"), [
        {"width": 595, "height": 842, "stream": " "},
    ], title="Blank page fixture")

    build_pdf(os.path.join(outdir, "blank-mixed.pdf"), [
        {"width": 595, "height": 842, "stream": " "},
        {"text": "Text after blank", "width": 595, "height": 842},
    ], title="Mixed blank page fixture")

    build_pdf(os.path.join(outdir, "form.pdf"), [
        {"text": "Form fixture page", "width": 595, "height": 842},
    ], title="Form and widget fixture", form=True)

    build_pdf(os.path.join(outdir, "two-source-a.pdf"), [
        {"text": "Source A page 1", "width": 595, "height": 842},
        {"text": "Source A page 2", "width": 595, "height": 842},
    ], title="Source A")
    build_pdf(os.path.join(outdir, "two-source-b.pdf"), [
        {"text": "Source B page 1", "width": 420, "height": 595},
        {"text": "Source B page 2", "width": 420, "height": 595},
        {"text": "Source B page 3", "width": 420, "height": 595},
    ], title="Source B")
    print(outdir)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("usage: generate.py <output-directory>", file=sys.stderr)
        sys.exit(2)
    main(sys.argv[1])
