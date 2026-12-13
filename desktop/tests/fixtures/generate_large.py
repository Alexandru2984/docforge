#!/usr/bin/env python3
"""Generate a bounded synthetic PDF for performance measurements."""
import random
import sys

from PIL import Image
from reportlab.lib.utils import ImageReader

from reportlab.pdfgen import canvas


def main(path, pages=200, images=False):
    pdf = canvas.Canvas(path, pagesize=(595, 842), pageCompression=1)
    rng = random.Random(202606)
    for page in range(pages):
        if images:
            size = (960, 720)
            image = Image.frombytes("L", size, rng.randbytes(size[0] * size[1]))
            pdf.drawImage(ImageReader(image), 38, 250, width=520, height=390)
        pdf.setFont("Helvetica-Bold", 18)
        pdf.drawString(60, 780, "Synthetic performance page %d" % (page + 1))
        pdf.setFont("Helvetica", 11)
        for line in range(24):
            pdf.drawString(60, 740 - line * 22,
                           "Line %d: representative local document text for timing." % (line + 1))
        pdf.showPage()
    pdf.save()


if __name__ == "__main__":
    main(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 200, "--images" in sys.argv)
