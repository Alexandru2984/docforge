#!/usr/bin/env python3
"""Bounded raster comparison for two PDFs.

Renders pages at low resolution, compares pixels with a configurable tolerance
and writes machine-readable and HTML reports. This is a visual difference aid,
not a semantic-equivalence or pixel-perfect certification.
"""
import html
import json
import math
import os
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageStat
import pikepdf

from page_geometry import effective_rotation, visible_box

MAX_PAGES = 40
DPI = 72
# Limit the rendered page area to keep browser/CI memory bounded.
MAX_PIXELS = 3_000_000
Image.MAX_IMAGE_PIXELS = MAX_PIXELS


def dimensions(page):
    x0, y0, x1, y1 = visible_box(page)
    unit = float(page.obj.get("/UserUnit", 1))
    if not math.isfinite(unit) or unit <= 0:
        raise ValueError("invalid page unit")
    width, height = (x1 - x0) * unit, (y1 - y0) * unit
    if effective_rotation(page) in (90, 270):
        width, height = height, width
    return width, height


def render(path, page, directory, size):
    prefix = os.path.join(directory, f"p{page}")
    longest = max(size)
    scaling = ["-scale-to", str(math.isqrt(MAX_PIXELS))] if longest > math.isqrt(MAX_PIXELS) else []
    result = subprocess.run(
        [
            "pdftoppm", "-f", str(page), "-l", str(page), "-r", str(DPI),
            "-cropbox", *scaling, "-png", "-singlefile", "--", path, prefix,
        ],
        capture_output=True,
        text=True,
        timeout=120,
    )
    image_path = prefix + ".png"
    if result.returncode != 0 or not os.path.exists(image_path):
        raise ValueError("page rendering failed")
    with Image.open(image_path) as image:
        if image.width * image.height > MAX_PIXELS:
            raise ValueError("rendered page exceeds the comparison limit")
        return image.convert("RGB")


def compare_page(left, right, tolerance, size_changed):
    if left.size != right.size:
        # Pad on white canvas preserving aspect ratio so rotated pages don't distort.
        canvas_w = max(left.width, right.width)
        canvas_h = max(left.height, right.height)
        l_pad = Image.new("RGB", (canvas_w, canvas_h), (255, 255, 255))
        r_pad = Image.new("RGB", (canvas_w, canvas_h), (255, 255, 255))
        l_pad.paste(left, (0, 0))
        r_pad.paste(right, (0, 0))
        left, right = l_pad, r_pad
    red, green, blue = ImageChops.difference(left, right).split()
    diff = ImageChops.lighter(ImageChops.lighter(red, green), blue)
    threshold = int(tolerance * 255 / 100)
    mask = diff.point(lambda value: 255 if value > threshold else 0)
    bbox = mask.getbbox()
    changed = ImageStat.Stat(mask).sum[0] / 255
    total = max(1, left.width * left.height)
    percent = round(changed * 100 / total, 3)
    changed_mask = mask.point(lambda value: 1 if value else 0)
    cells = []
    if bbox:
        columns, rows = 8, 8
        for row in range(rows):
            for column in range(columns):
                x0 = int(column * left.width / columns)
                x1 = int((column + 1) * left.width / columns)
                y0 = int(row * left.height / rows)
                y1 = int((row + 1) * left.height / rows)
                cell = changed_mask.crop((x0, y0, x1, y1))
                if ImageStat.Stat(cell).sum[0] > 0:
                    cells.append(
                        [
                            round(x0 / left.width, 4),
                            round(y0 / left.height, 4),
                            round((x1 - x0) / left.width, 4),
                            round((y1 - y0) / left.height, 4),
                        ]
                    )
    return {
        "status": "changed" if bbox or size_changed else "unchanged",
        "dimensions_changed": size_changed,
        "difference_percent": percent,
        "regions": cells[:64],
        "bounding_box": [
            round(bbox[0] / left.width, 4),
            round(bbox[1] / left.height, 4),
            round((bbox[2] - bbox[0]) / left.width, 4),
            round((bbox[3] - bbox[1]) / left.height, 4),
        ]
        if bbox
        else [],
    }


def write_html(path, left_name, right_name, pages, summary, tolerance):
    rows = "".join(
        f"<tr><td>{page['page']}</td><td>{page['status']}"
        f"{' (page dimensions)' if page.get('dimensions_changed') else ''}</td>"
        f"<td>{page.get('difference_percent', 0)}%</td></tr>"
        for page in pages
    )
    coverage = (
        f"<p>Partial comparison. Only the first {len(pages)} of "
        f"{max(summary['left_pages'], summary['right_pages'])} pages were checked.</p>"
        if summary["truncated"] else ""
    )
    document = f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; style-src 'unsafe-inline'">
<title>DocForge visual comparison</title>
<style>
body{{font-family:system-ui,sans-serif;max-width:900px;margin:2rem auto;padding:0 1rem;color:#1c1917}}
h1{{font-size:1.5rem}}table{{border-collapse:collapse;width:100%;margin-top:1rem}}
th,td{{border:1px solid #d6d3d1;padding:.5rem;text-align:left}}
th{{background:#f5f5f4}}.muted{{color:#57534e;font-size:.9rem}}
</style></head><body>
<h1>DocForge visual comparison</h1>
<p><strong>Left:</strong> {html.escape(left_name)}<br>
<strong>Right:</strong> {html.escape(right_name)}</p>
<p class="muted">Tolerance: {tolerance}% · Added: {summary['added']} ·
Removed: {summary['removed']} · Changed: {summary['changed']} ·
Unchanged: {summary['unchanged']}</p>
{coverage}
<table><thead><tr><th>Page</th><th>Status</th><th>Pixel difference</th></tr></thead>
<tbody>{rows}</tbody></table>
<p class="muted">Low-resolution raster comparison. It does not prove semantic
equivalence; text and structural differences are reported separately.</p>
</body></html>
"""
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(document)


def main():
    payload = json.load(sys.stdin)
    left = payload["left_pdf"]
    right = payload["right_pdf"]
    raw_tol = float(payload.get("tolerance", 3))
    if not math.isfinite(raw_tol):
        raise ValueError("tolerance must be a finite number")
    tolerance = max(0.0, min(100.0, raw_tol))
    pages = []
    with (tempfile.TemporaryDirectory(prefix="docforge-visual-") as directory,
          pikepdf.open(left) as left_pdf, pikepdf.open(right) as right_pdf):
        left_pages = len(left_pdf.pages)
        right_pages = len(right_pdf.pages)
        for number in range(1, min(MAX_PAGES, max(left_pages, right_pages)) + 1):
            if number > left_pages:
                pages.append({"page": number, "status": "added", "regions": []})
            elif number > right_pages:
                pages.append({"page": number, "status": "removed", "regions": []})
            else:
                left_size = dimensions(left_pdf.pages[number - 1])
                right_size = dimensions(right_pdf.pages[number - 1])
                left_image = render(left, number, directory, left_size)
                right_image = render(right, number, directory, right_size)
                size_changed = any(abs(a - b) > 0.01 for a, b in zip(left_size, right_size))
                entry = compare_page(left_image, right_image, tolerance, size_changed)
                entry["page"] = number
                pages.append(entry)
    summary = {
        "added": sum(page["status"] == "added" for page in pages),
        "removed": sum(page["status"] == "removed" for page in pages),
        "changed": sum(page["status"] == "changed" for page in pages),
        "unchanged": sum(page["status"] == "unchanged" for page in pages),
        "truncated": max(left_pages, right_pages) > MAX_PAGES,
        "tolerance": tolerance,
        "left_pages": left_pages,
        "right_pages": right_pages,
    }
    result = {"pages": pages, "summary": summary}
    with open(payload["json_output"], "w", encoding="utf-8") as handle:
        json.dump(result, handle, ensure_ascii=False)
    write_html(
        payload["html_output"],
        payload.get("left_name", "left.pdf"),
        payload.get("right_name", "right.pdf"),
        pages,
        summary,
        tolerance,
    )
    print(json.dumps({"ok": True, "summary": summary}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "visual_compare_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
