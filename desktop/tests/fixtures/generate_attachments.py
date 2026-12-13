#!/usr/bin/env python3
"""Create a synthetic PDF containing one embedded attachment."""
import sys

import pikepdf


def main(path):
    pdf = pikepdf.Pdf.new()
    pdf.add_blank_page(page_size=(300, 200))
    pdf.attachments["note.txt"] = pikepdf.AttachedFileSpec(
        pdf, b"DocForge attachment content", filename="note.txt",
        mime_type="text/plain"
    )
    pdf.save(path)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: generate_attachments.py <output.pdf>")
    main(sys.argv[1])
