#!/usr/bin/env python3
"""Irreversible area redaction by rasterizing affected pages.

Reads JSON from stdin:
{
  "input": "...", "output": "...",
  "pages": [{"page": 1, "rects": [{"x":0.1,"y":0.1,"w":0.3,"h":0.05}]}],
  "dpi": 200,
  "sanitize": true,
  "terms": ["optional", "secret", "strings"]
}
Coordinates are normalized to the visible page, origin top-left.
"""
import io
import json
import os
import subprocess
import sys
import tempfile

import pikepdf
from PIL import Image, ImageDraw
from reportlab.lib.utils import ImageReader
from reportlab.pdfgen import canvas
from page_geometry import visible_box

Image.MAX_IMAGE_PIXELS = 50_000_000


def render_page(source, page_number, dpi, prefix):
    subprocess.run(
        [
            "pdftoppm",
            "-f",
            str(page_number),
            "-l",
            str(page_number),
            "-r",
            str(dpi),
            "-cropbox",
            "-png",
            "-singlefile",
            source,
            prefix,
        ],
        check=True,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
        timeout=120,
    )
    return prefix + ".png"


def page_pdf(image_path, width, height, output_path):
    image = ImageReader(image_path)
    c = canvas.Canvas(output_path, pagesize=(width, height), pageCompression=1)
    c.drawImage(image, 0, 0, width=width, height=height,
                preserveAspectRatio=False, mask="auto")
    c.showPage()
    c.save()


def sanitize_document(pdf):
    try:
        pdf.docinfo.clear()
    except Exception:
        pass
    for key in ("/Metadata", "/PieceInfo", "/OpenAction", "/AA", "/Names", "/AF"):
        try:
            if key in pdf.Root:
                del pdf.Root[key]
        except Exception:
            pass
    for page in pdf.pages:
        for key in ("/Metadata", "/PieceInfo"):
            try:
                if key in page.obj:
                    del page.obj[key]
            except Exception:
                pass


def main():
    payload = json.load(sys.stdin)
    source = payload["input"]
    output = payload["output"]
    redactions = payload.get("pages") or []
    dpi = int(payload.get("dpi", 200) or 200)
    dpi = max(72, min(400, dpi))
    terms = [str(t).strip() for t in payload.get("terms") or [] if str(t).strip()]

    workdir = tempfile.mkdtemp(prefix="docforge-redact-", dir=os.path.dirname(output))
    generated = {}
    try:
        with pikepdf.open(source) as pdf:
            total = len(pdf.pages)
            for entry in redactions:
                try:
                    index = int(entry.get("page")) - 1
                except Exception:
                    continue
                rects = entry.get("rects") or []
                if index < 0 or index >= total or not rects:
                    continue
                page = pdf.pages[index]
                x0, y0, x1, y1 = visible_box(page)
                unit = float(page.obj.get("/UserUnit", 1))
                if unit <= 0:
                    raise ValueError("invalid page unit")
                width, height = (x1 - x0) * unit, (y1 - y0) * unit
                rotation = int(page.obj.get("/Rotate", 0)) % 360
                if rotation not in (0, 90, 180, 270):
                    raise ValueError("unsupported page rotation")
                if rotation in (90, 270):
                    width, height = height, width
                prefix = os.path.join(workdir, f"page-{index + 1}")
                png = render_page(source, index + 1, dpi, prefix)
                with Image.open(png) as rendered:
                    image = rendered.convert("RGB")
                draw = ImageDraw.Draw(image)
                iw, ih = image.size
                for rect in rects:
                    x = max(0.0, min(1.0, float(rect.get("x", 0))))
                    y = max(0.0, min(1.0, float(rect.get("y", 0))))
                    w = max(0.0, min(1.0 - x, float(rect.get("w", 0))))
                    h = max(0.0, min(1.0 - y, float(rect.get("h", 0))))
                    if w <= 0 or h <= 0:
                        continue
                    box_px = (
                        int(x * iw),
                        int(y * ih),
                        int((x + w) * iw),
                        int((y + h) * ih),
                    )
                    draw.rectangle(box_px, fill=(0, 0, 0))
                image.save(png)
                page_path = os.path.join(workdir, f"redacted-{index}.pdf")
                page_pdf(png, width, height, page_path)
                generated[index] = page_path

            new_pdf = pikepdf.Pdf.new()
            for index in range(total):
                if index in generated:
                    with pikepdf.open(generated[index]) as replacement:
                        new_pdf.pages.append(replacement.pages[0])
                else:
                    new_pdf.pages.append(pdf.pages[index])
            if payload.get("sanitize", True):
                sanitize_document(new_pdf)
            new_pdf.save(
                output,
                object_stream_mode=pikepdf.ObjectStreamMode.generate,
                compress_streams=True,
            )
    finally:
        for path in generated.values():
            try:
                os.unlink(path)
            except OSError:
                pass
        for name in os.listdir(workdir):
            try:
                os.unlink(os.path.join(workdir, name))
            except OSError:
                pass
        try:
            os.rmdir(workdir)
        except OSError:
            pass

    verification = {"text_checked": False, "terms_found": []}
    if terms:
        try:
            text = subprocess.run(
                ["pdftotext", output, "-"],
                check=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.DEVNULL,
                timeout=120,
                text=True,
                errors="ignore",
            ).stdout
            lowered = text.lower()
            found = [term for term in terms if term.lower() in lowered]
            verification["text_checked"] = True
            verification["terms_found"] = found
            if found:
                raise RuntimeError("redaction verification failed")
        except subprocess.SubprocessError as exc:
            raise RuntimeError("redaction text verification could not complete") from exc

    print(
        json.dumps(
            {
                "ok": True,
                "pages_redacted": len(generated),
                "verification": verification,
                "output_size": os.path.getsize(output),
            }
        )
    )
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "redaction_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
