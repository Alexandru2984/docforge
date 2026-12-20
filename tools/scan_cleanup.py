#!/usr/bin/env python3
"""Scan cleanup: contrast normalization, border trim, grayscale/binarize and optional OCR."""
import json
import os
import subprocess
import sys
import tempfile
import warnings

import img2pdf
from PIL import Image, ImageChops, ImageOps

MAX_PAGES = 100
MAX_SIDE = 2600
MAX_PIXELS = 25_000_000
Image.MAX_IMAGE_PIXELS = MAX_PIXELS
warnings.simplefilter("error", Image.DecompressionBombWarning)


def trim_white_margin(image, threshold=245, pad=16):
    gray = image.convert("L")
    bg = Image.new("L", gray.size, 255)
    diff = ImageChops.difference(gray, bg).point(lambda p: 255 if p > (255 - threshold) else 0)
    bbox = diff.getbbox()
    if not bbox:
        return image
    x0 = max(0, bbox[0] - pad)
    y0 = max(0, bbox[1] - pad)
    x1 = min(image.width, bbox[2] + pad)
    y1 = min(image.height, bbox[3] + pad)
    if (x1 - x0) < 32 or (y1 - y0) < 32:
        return image
    return image.crop((x0, y0, x1, y1))


def clean_image(path, out_path, mode, auto_crop):
    with Image.open(path) as opened:
        image = ImageOps.exif_transpose(opened)
        if image.width * image.height > MAX_PIXELS:
            raise ValueError("page image exceeds pixel limit")
        if mode == "bw":
            work = ImageOps.autocontrast(image.convert("L"), cutoff=1)
            work = work.point(lambda p: 255 if p > 180 else 0, mode="1").convert("L")
        elif mode == "grayscale":
            work = ImageOps.autocontrast(image.convert("L"), cutoff=1)
        else:
            work = ImageOps.autocontrast(image.convert("RGB"), cutoff=1)
        if auto_crop:
            work = trim_white_margin(work)
        work.save(out_path, "JPEG", quality=88, optimize=True)


def main():
    payload = json.load(sys.stdin)
    source = payload["input"]
    output = payload["output"]
    mode = str(payload.get("mode", "grayscale")).lower()
    if mode not in ("color", "grayscale", "bw"):
        raise ValueError("mode must be color, grayscale or bw")
    auto_crop = bool(payload.get("auto_crop", False))
    run_ocr = bool(payload.get("ocr", False))
    dpi = max(100, min(300, int(payload.get("dpi", 200) or 200)))
    is_image = bool(payload.get("is_image", False))

    with tempfile.TemporaryDirectory(prefix="docforge-scan-") as workdir:
        cleaned = []
        if is_image:
            out_img = os.path.join(workdir, "page-001.jpg")
            clean_image(source, out_img, mode, auto_crop)
            cleaned.append(out_img)
        else:
            prefix = os.path.join(workdir, "src")
            scale = min(MAX_SIDE, max(900, int(11.7 * dpi)))
            subprocess.run(
                [
                    "pdftoppm", "-f", "1", "-l", str(MAX_PAGES),
                    "-scale-to", str(scale), "-png", "--", source, prefix,
                ],
                check=True,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.PIPE,
                timeout=180,
            )
            src_pages = sorted(
                os.path.join(workdir, f)
                for f in os.listdir(workdir)
                if f.startswith("src-") and f.endswith(".png")
            )
            if not src_pages:
                raise ValueError("no pages could be rendered")
            for idx, page_path in enumerate(src_pages, start=1):
                out_img = os.path.join(workdir, f"clean-{idx:03d}.jpg")
                clean_image(page_path, out_img, mode, auto_crop)
                cleaned.append(out_img)

        assembled = os.path.join(workdir, "assembled.pdf")
        with open(assembled, "wb") as handle:
            handle.write(img2pdf.convert(cleaned))

        if run_ocr:
            subprocess.run(
                [
                    "ocrmypdf", "--skip-text", "--deskew", "--rotate-pages",
                    "--language", "ron+eng", "--optimize", "1", "--jobs", "1",
                    "--", assembled, output,
                ],
                check=True,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.PIPE,
                timeout=420,
            )
        else:
            os.replace(assembled, output)

    print(json.dumps({
        "ok": True,
        "pages": len(cleaned),
        "mode": mode,
        "auto_crop": auto_crop,
        "ocr": run_ocr,
    }))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "scan_cleanup_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
