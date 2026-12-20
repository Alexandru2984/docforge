#!/usr/bin/env python3
"""Generate a square thumbnail from a raster image."""
import sys

from PIL import Image, ImageOps

Image.MAX_IMAGE_PIXELS = 50_000_000


def main():
    if len(sys.argv) < 4:
        return 2
    source, output, size = sys.argv[1], sys.argv[2], int(sys.argv[3])
    size = max(32, min(1024, size))
    with Image.open(source) as opened:
        image = ImageOps.exif_transpose(opened)
        if image.mode in ("RGBA", "LA") or ("transparency" in image.info):
            rgba = image.convert("RGBA")
            bg = Image.new("RGB", rgba.size, "white")
            bg.paste(rgba, mask=rgba.split()[3])
            image = bg
        else:
            image = image.convert("RGB")
        image.thumbnail((size, size), Image.Resampling.LANCZOS)
        canvas = Image.new("RGB", (size, size), "white")
        canvas.paste(
            image,
            ((size - image.width) // 2, (size - image.height) // 2),
        )
        canvas.save(output, "PNG", optimize=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
