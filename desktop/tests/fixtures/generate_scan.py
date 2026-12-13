#!/usr/bin/env python3
"""Create a synthetic scanned PDF for local OCR acceptance tests."""
import os
import sys

from PIL import Image, ImageDraw, ImageFont
from reportlab.lib.utils import ImageReader
from reportlab.pdfgen import canvas


def main(path):
    width, height = 2480, 3508  # A4 at 300 DPI
    image = Image.new("RGB", (width, height), "white")
    draw = ImageDraw.Draw(image)
    font_path = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    bold_path = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
    if not os.path.exists(font_path):
        raise SystemExit("DejaVu Sans is unavailable")
    title = ImageFont.truetype(bold_path, 92)
    body = ImageFont.truetype(font_path, 62)
    draw.text((220, 300), "Scanned invoice heading", fill="black", font=title)
    draw.text((220, 480), "Romanian text: factură, ăâîșț, 2026", fill="black", font=body)
    draw.text((220, 600), "Total amount: 1250.75 RON", fill="black", font=body)
    image.save(path + ".png")
    pdf = canvas.Canvas(path, pagesize=(595, 842), pageCompression=1)
    pdf.drawImage(ImageReader(path + ".png"), 0, 0, width=595, height=842,
                  preserveAspectRatio=False)
    pdf.showPage()
    pdf.save()
    os.unlink(path + ".png")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: generate_scan.py <output.pdf>")
    main(sys.argv[1])
