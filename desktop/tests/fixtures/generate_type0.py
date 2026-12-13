#!/usr/bin/env python3
"""Create a synthetic Type0/Identity-H text PDF for native-text tests.

The font is not embedded; the test only needs a valid CID font resource with
widths and a ToUnicode map so text detection/replacement can be verified through
independent extraction. Synthetic text only.
"""
import sys

import pikepdf
from pikepdf import Array, Dictionary, Name, String


def main(path):
    text = "Unicode composite ăâîșț exemplu"
    codes = list(range(1, len(text) + 1))
    mapping = {code: character for code, character in zip(codes, text)}
    pdf = pikepdf.Pdf.new()

    descriptor = pdf.make_indirect(Dictionary({
        "/Type": Name.FontDescriptor,
        "/FontName": Name.DocForgeTestType0,
        "/Flags": 4,
        "/FontBBox": Array([-200, -300, 1200, 1000]),
        "/ItalicAngle": 0,
        "/Ascent": 900,
        "/Descent": -250,
        "/CapHeight": 700,
        "/StemV": 80,
    }))
    widths = Array([500 for _ in codes])
    cidfont = pdf.make_indirect(Dictionary({
        "/Type": Name.Font,
        "/Subtype": Name.CIDFontType2,
        "/BaseFont": Name.DocForgeTestType0,
        "/CIDSystemInfo": Dictionary({
            "/Registry": String(b"Adobe"),
            "/Ordering": String(b"Identity"),
            "/Supplement": 0,
        }),
        "/FontDescriptor": descriptor,
        "/DW": 1000,
        "/W": Array([codes[0], widths]),
        "/CIDToGIDMap": Name.Identity,
    }))
    cmap_lines = [
        "/CIDInit /ProcSet findresource begin",
        "12 dict begin",
        "begincmap",
        "/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def",
        "/CMapName /Adobe-Identity-UCS def",
        "/CMapType 2 def",
        "1 begincodespacerange",
        "<0000> <FFFF>",
        "endcodespacerange",
        "%d beginbfchar" % len(mapping),
    ]
    for code, character in mapping.items():
        target = character.encode("utf-16-be").hex().upper()
        cmap_lines.append("<%04X> <%s>" % (code, target))
    cmap_lines += [
        "endbfchar",
        "endcmap",
        "CMapName currentdict /CMap defineresource pop",
        "end",
        "end",
    ]
    tounicode = pdf.make_stream(("\n".join(cmap_lines) + "\n").encode("latin-1"))
    type0 = pdf.make_indirect(Dictionary({
        "/Type": Name.Font,
        "/Subtype": Name.Type0,
        "/BaseFont": Name.DocForgeTestType0,
        "/Encoding": Name("/Identity-H"),
        "/DescendantFonts": Array([cidfont]),
        "/ToUnicode": tounicode,
    }))
    page = pdf.add_blank_page(page_size=(595, 842))
    page.Resources = Dictionary({"/Font": Dictionary({"/F1": type0})})
    encoded = "".join("%04X" % code for code in codes)
    stream = ("BT /F1 20 Tf 60 700 Td <%s> Tj ET\n" % encoded).encode("ascii")
    page.Contents = pdf.make_stream(stream)
    pdf.save(path)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: generate_type0.py <output.pdf>")
    main(sys.argv[1])
