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
import json
import math
import os
import re
import subprocess
import sys
import tempfile
import unicodedata
import warnings

import pikepdf
from PIL import Image, ImageDraw
from reportlab.lib.utils import ImageReader
from reportlab.pdfgen import canvas
from page_geometry import effective_rotation, visible_box

MAX_PIXELS = 40_000_000
MAX_SIDE = 8000
Image.MAX_IMAGE_PIXELS = MAX_PIXELS
warnings.simplefilter("error", Image.DecompressionBombWarning)


def _finite_unit(value, name):
    number = float(value)
    if not math.isfinite(number):
        raise ValueError(f"invalid {name}")
    return number


def _normalize_text(value):
    normalized = unicodedata.normalize("NFKC", value or "")
    # Collapse PDF line breaks, soft hyphens and repeated whitespace so
    # wrapped or ligature-encoded terms are still caught during verification.
    normalized = normalized.replace("\u00ad", "")
    normalized = re.sub(r"-\s*\n\s*", "", normalized)
    return re.sub(r"\s+", " ", normalized).lower()


def _scale_for_page(width_pt, height_pt, dpi):
    longest_pt = max(width_pt, height_pt)
    if longest_pt <= 0:
        raise ValueError("invalid page dimensions")
    target_px = int(math.ceil(longest_pt * dpi / 72.0))
    scale = min(target_px, MAX_SIDE)
    est_w = width_pt * scale / longest_pt
    est_h = height_pt * scale / longest_pt
    if est_w * est_h > MAX_PIXELS:
        factor = math.sqrt(MAX_PIXELS / max(1.0, est_w * est_h))
        scale = max(64, int(scale * factor))
    return max(64, scale)


def render_page(source, page_number, scale_to, prefix):
    subprocess.run(
        [
            "pdftoppm",
            "-f",
            str(page_number),
            "-l",
            str(page_number),
            "-scale-to",
            str(scale_to),
            "-cropbox",
            "-png",
            "-singlefile",
            "--",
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


def _strip_widget_and_file_annots(page):
    if "/Annots" not in page.obj:
        return
    kept = pikepdf.Array()
    try:
        annots = page.obj["/Annots"]
    except Exception:
        del page.obj["/Annots"]
        return
    for annot in annots:
        try:
            subtype = str(annot.get("/Subtype", ""))
            # File attachments and form widgets can carry indirect references
            # back to redacted content or embedded files.
            if subtype in ("/FileAttachment", "/Widget"):
                continue
            kept.append(annot)
        except Exception:
            continue
    if len(kept):
        page.obj["/Annots"] = kept
    else:
        del page.obj["/Annots"]


def sanitize_document(pdf):
    if "/Info" in pdf.trailer:
        del pdf.trailer["/Info"]
    for key in (
        "/Metadata",
        "/PieceInfo",
        "/OpenAction",
        "/AA",
        "/Names",
        "/AF",
        "/Outlines",
        "/OCProperties",
        "/Threads",
        "/AcroForm",
        "/StructTreeRoot",
        "/Dests",
        "/Collection",
        "/URI",
    ):
        try:
            if key in pdf.Root:
                del pdf.Root[key]
        except Exception:
            pass
    for page in pdf.pages:
        for key in ("/Metadata", "/PieceInfo", "/Thumb", "/AA"):
            try:
                if key in page.obj:
                    del page.obj[key]
            except Exception:
                pass
        _strip_widget_and_file_annots(page)


def _collect_residual_strings(pdf):
    chunks = []
    try:
        if "/Info" in pdf.trailer:
            for value in pdf.trailer["/Info"].values():
                chunks.append(str(value))
    except Exception:
        pass
    try:
        if "/Metadata" in pdf.Root:
            stream = pdf.Root["/Metadata"]
            chunks.append(stream.read_bytes()[:1_000_000].decode("utf-8", "ignore"))
    except Exception:
        pass
    visited = set()
    budget = [2000]

    def walk_outline(node):
        if budget[0] <= 0 or node is None:
            return
        objgen = getattr(node, "objgen", (0, 0))
        if objgen != (0, 0):
            if objgen in visited:
                return
            visited.add(objgen)
        budget[0] -= 1
        title = node.get("/Title")
        if title is not None:
            chunks.append(str(title))
        child = node.get("/First")
        while child is not None and budget[0] > 0:
            walk_outline(child)
            child = child.get("/Next")

    try:
        if "/Outlines" in pdf.Root:
            walk_outline(pdf.Root["/Outlines"])
    except Exception:
        pass
    for page in pdf.pages:
        try:
            for annot in page.obj.get("/Annots") or []:
                for key in ("/Contents", "/RC", "/T"):
                    if key in annot:
                        chunks.append(str(annot[key]))
                if "/A" in annot and "/URI" in annot["/A"]:
                    chunks.append(str(annot["/A"]["/URI"]))
        except Exception:
            continue
    return "\n".join(chunks)


def _group_redactions(redactions, total):
    grouped = {}
    for entry in redactions:
        if not isinstance(entry, dict):
            raise ValueError("invalid redaction entry")
        raw_page = entry.get("page")
        if isinstance(raw_page, bool) or not isinstance(raw_page, (int, float)):
            raise ValueError("invalid redaction page")
        page_num = int(raw_page)
        if page_num != raw_page or page_num < 1 or page_num > total:
            raise ValueError("redaction page out of range")
        rects = entry.get("rects")
        if not isinstance(rects, list) or not rects:
            raise ValueError("redaction entry has no areas")
        bucket = grouped.setdefault(page_num - 1, [])
        for rect in rects:
            if not isinstance(rect, dict):
                raise ValueError("invalid redaction rectangle")
            x = _finite_unit(rect.get("x", 0), "x")
            y = _finite_unit(rect.get("y", 0), "y")
            w = _finite_unit(rect.get("w", 0), "w")
            h = _finite_unit(rect.get("h", 0), "h")
            if w <= 0 or h <= 0:
                raise ValueError("redaction rectangle must have positive size")
            if x < -0.001 or y < -0.001 or x > 1.001 or y > 1.001:
                raise ValueError("redaction rectangle out of bounds")
            x = max(0.0, min(1.0, x))
            y = max(0.0, min(1.0, y))
            w = max(0.0, min(1.0 - x, w))
            h = max(0.0, min(1.0 - y, h))
            if w <= 0 or h <= 0:
                raise ValueError("redaction rectangle collapsed out of bounds")
            bucket.append((x, y, w, h))
    if not grouped:
        raise ValueError("no valid redaction areas")
    return grouped


def main():
    payload = json.load(sys.stdin)
    source = payload["input"]
    output = payload["output"]
    redactions = payload.get("pages") or []
    raw_dpi = payload.get("dpi", 200)
    if raw_dpi is None:
        raw_dpi = 200
    dpi = int(raw_dpi)
    dpi = max(72, min(400, dpi))
    terms = [str(t).strip() for t in payload.get("terms") or [] if str(t).strip()]
    sanitize = payload.get("sanitize", True)
    if not isinstance(sanitize, bool):
        raise ValueError("sanitize must be a boolean")

    out_dir = os.path.dirname(os.path.abspath(output)) or "."
    workdir = tempfile.mkdtemp(prefix="docforge-redact-", dir=out_dir)
    generated = {}
    try:
        with pikepdf.open(source) as pdf:
            total = len(pdf.pages)
            grouped = _group_redactions(redactions, total)
            for index, rects in sorted(grouped.items()):
                page = pdf.pages[index]
                x0, y0, x1, y1 = visible_box(page)
                unit = _finite_unit(page.obj.get("/UserUnit", 1), "UserUnit")
                if unit <= 0 or unit > 75000:
                    raise ValueError("invalid page unit")
                width, height = (x1 - x0) * unit, (y1 - y0) * unit
                rotation = effective_rotation(page)
                if rotation in (90, 270):
                    width, height = height, width
                scale_to = _scale_for_page(width, height, dpi)
                prefix = os.path.join(workdir, f"page-{index + 1}")
                png = render_page(source, index + 1, scale_to, prefix)
                with Image.open(png) as rendered:
                    if rendered.width * rendered.height > MAX_PIXELS:
                        raise ValueError("rendered page exceeds pixel limit")
                    image = rendered.convert("RGB")
                draw = ImageDraw.Draw(image)
                iw, ih = image.size
                for x, y, w, h in rects:
                    # Floor top-left and ceil bottom-right so no edge pixel escapes.
                    box_px = (
                        max(0, math.floor(x * iw)),
                        max(0, math.floor(y * ih)),
                        min(iw, math.ceil((x + w) * iw)),
                        min(ih, math.ceil((y + h) * ih)),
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
            if sanitize:
                sanitize_document(new_pdf)
            new_pdf.save(
                output,
                object_stream_mode=pikepdf.ObjectStreamMode.generate,
                compress_streams=True,
            )
    finally:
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
                ["pdftotext", "--", output, "-"],
                check=True,
                stdout=subprocess.PIPE,
                stderr=subprocess.DEVNULL,
                timeout=120,
                text=True,
                errors="ignore",
            ).stdout
            with pikepdf.open(output) as check_pdf:
                residual = _collect_residual_strings(check_pdf)
            haystack = _normalize_text(text + "\n" + residual)
            found = [term for term in terms if _normalize_text(term) in haystack]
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
