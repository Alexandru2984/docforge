#!/usr/bin/env python3
"""Create a synthetic multi-field AcroForm for fill/flatten acceptance tests."""
import sys

import pikepdf
from pikepdf import Array, Dictionary, Name, String


def widget(pdf, page, name, field_type, rect, *, flags=0, value=None, options=None):
    field = Dictionary(
        Type=Name.Annot,
        Subtype=Name.Widget,
        FT=Name("/" + field_type),
        T=String(name),
        Rect=rect,
        F=4,
        P=page.obj,
        DA=String("/Helv 12 Tf 0 g"),
    )
    if flags:
        field["/Ff"] = flags
    if value is not None:
        field["/V"] = value
    if options is not None:
        field["/Opt"] = Array([String(item) for item in options])
    return pdf.make_indirect(field)


def main(path):
    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=(595, 842))
    fields = [
        widget(pdf, page, "Name", "Tx", [60, 700, 320, 724]),
        widget(pdf, page, "Country", "Ch", [60, 660, 320, 684], flags=1 << 17,
               value=String("Romania"), options=["Romania", "Germany"]),
        widget(pdf, page, "Subscribe", "Btn", [60, 620, 84, 644],
               value=Name("/Off")),
        widget(pdf, page, "Locked", "Tx", [60, 580, 320, 604], flags=1,
               value=String("Locked value")),
        widget(pdf, page, "Needed", "Tx", [60, 540, 320, 564], flags=2,
               value=String("")),
    ]
    page.obj["/Annots"] = Array(fields)
    pdf.Root["/AcroForm"] = Dictionary(Fields=Array(fields))
    pdf.save(path)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: generate_forms.py <output.pdf>")
    main(sys.argv[1])
