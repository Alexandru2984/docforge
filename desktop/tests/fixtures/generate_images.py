#!/usr/bin/env python3
"""Create a synthetic PDF with direct image XObject placements."""
import io
import sys

import pikepdf
from PIL import Image, ImageDraw


def jpeg_bytes(color, accent):
    image = Image.new("RGB", (200, 100), color)
    draw = ImageDraw.Draw(image)
    draw.rectangle([20, 20, 80, 80], fill=accent)
    buffer = io.BytesIO()
    image.save(buffer, format="JPEG", quality=95)
    return buffer.getvalue()


def add_image(pdf, data):
    stream = pikepdf.Stream(pdf, data)
    stream["/Type"] = pikepdf.Name("/XObject")
    stream["/Subtype"] = pikepdf.Name("/Image")
    stream["/Width"] = 200
    stream["/Height"] = 100
    stream["/ColorSpace"] = pikepdf.Name("/DeviceRGB")
    stream["/BitsPerComponent"] = 8
    stream["/Filter"] = pikepdf.Name("/DCTDecode")
    return pdf.make_indirect(stream)


def main(path):
    pdf = pikepdf.Pdf.new()
    page = pdf.add_blank_page(page_size=(595, 842))
    image = add_image(pdf, jpeg_bytes("red", "blue"))
    page.obj["/Resources"] = pikepdf.Dictionary(
        {"/XObject": pikepdf.Dictionary({"/Im1": image})})
    page.obj["/Contents"] = pikepdf.Stream(
        pdf, b"q 200 0 0 100 100 600 cm /Im1 Do Q\n")
    pdf.save(path)

    shared = pikepdf.Pdf.new()
    shared_page = shared.add_blank_page(page_size=(595, 842))
    shared_image = add_image(shared, jpeg_bytes("red", "blue"))
    shared_page.obj["/Resources"] = pikepdf.Dictionary(
        {"/XObject": pikepdf.Dictionary({"/Im1": shared_image})})
    shared_page.obj["/Contents"] = pikepdf.Stream(
        shared,
        b"q 150 0 0 80 60 650 cm /Im1 Do Q\n"
        b"q 150 0 0 80 300 650 cm /Im1 Do Q\n")
    shared.save(path + ".shared.pdf")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: generate_images.py <output.pdf>")
    main(sys.argv[1])
