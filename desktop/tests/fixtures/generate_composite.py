#!/usr/bin/env python3
"""Create a synthetic Type0/TrueType text PDF for native-text acceptance tests.

Requires the project helper environment (reportlab). Only synthetic text is used.
"""
import os
import sys

from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas


def main(path):
    candidates = [
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    ]
    font_path = next((candidate for candidate in candidates if os.path.exists(candidate)), None)
    if font_path is None:
        raise SystemExit("DejaVu Sans is not available")
    pdfmetrics.registerFont(TTFont("DocForgeComposite", font_path))
    pdf = canvas.Canvas(path, pagesize=(595, 842), pageCompression=1)
    pdf.setFont("DocForgeComposite", 20)
    pdf.drawString(60, 700, "Unicode composite ăâîșț exemplu")
    pdf.setFont("DocForgeComposite", 14)
    pdf.drawString(60, 660, "Second composite line")
    pdf.showPage()
    pdf.save()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: generate_composite.py <output.pdf>")
    main(sys.argv[1])
