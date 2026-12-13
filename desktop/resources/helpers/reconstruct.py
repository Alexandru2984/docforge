#!/usr/bin/env python3
"""Approximate PDF-to-flowing-HTML reconstruction with heading detection.

Uses Poppler's word bounding boxes. It does not preserve exact layout, images,
fonts or complex tables; callers must present it as an approximate import.
"""
import html
import json
import os
import statistics
import subprocess
import sys
import xml.etree.ElementTree as ET

MAX_PAGES = 250
NS = {"x": "http://www.w3.org/1999/xhtml"}


def run_bbox(source):
    result = subprocess.run(
        ["pdftotext", "-bbox-layout", source, "-"],
        capture_output=True, text=True, timeout=300,
    )
    if result.returncode != 0:
        raise RuntimeError((result.stderr or "pdftotext failed")[:300])
    return result.stdout


def line_text(line):
    words = []
    for word in line.findall("x:word", NS):
        words.append((word.text or "").strip())
    return " ".join(word for word in words if word)


def line_size(line):
    heights = []
    for word in line.findall("x:word", NS):
        try:
            heights.append(float(word.get("yMax")) - float(word.get("yMin")))
        except (TypeError, ValueError):
            pass
    return statistics.median(heights) if heights else 0.0


def parse_pages(source):
    root = ET.fromstring(run_bbox(source))
    pages = []
    for page in root.findall(".//x:page", NS):
        blocks = []
        for block in page.findall(".//x:block", NS):
            lines = []
            for line in block.findall("x:line", NS):
                text = line_text(line)
                if text:
                    lines.append({"text": text, "size": line_size(line),
                                  "y": float(line.get("yMin", 0) or 0),
                                  "x": float(line.get("xMin", 0) or 0)})
            if lines:
                blocks.append(lines)
        pages.append({"width": float(page.get("width", 595) or 595),
                      "height": float(page.get("height", 842) or 842),
                      "blocks": blocks})
    return pages


def reconstruct(pages):
    all_sizes = [line["size"] for page in pages for block in page["blocks"]
                 for line in block if line["size"] > 0]
    body = statistics.median(all_sizes) if all_sizes else 10.0
    warnings = ["Images, exact fonts, columns and complex tables are not preserved."]
    headings = 0
    paragraphs = 0
    body_parts = []
    for index, page in enumerate(pages, start=1):
        if index > 1:
            body_parts.append("<div style='page-break-before:always'></div>")
        for block in page["blocks"]:
            lines = sorted(block, key=lambda item: item["y"])
            if not lines:
                continue
            text = " ".join(line["text"] for line in lines)
            size = statistics.median([line["size"] for line in lines]) or body
            short = len(text) < 140
            if size >= body * 1.55 and short:
                body_parts.append("<h1>%s</h1>" % html.escape(text))
                headings += 1
            elif size >= body * 1.22 and short:
                body_parts.append("<h2>%s</h2>" % html.escape(text))
                headings += 1
            else:
                body_parts.append("<p>%s</p>" % html.escape(text))
                paragraphs += 1
    if not all_sizes:
        warnings.append("No extractable text was found.")
    if headings == 0:
        warnings.append("No heading candidates were detected; all text is paragraphs.")
    return "<html><body>" + "".join(body_parts) + "</body></html>", headings, paragraphs, warnings


def main():
    with open(sys.argv[1], "r", encoding="utf-8") as handle:
        payload = json.load(handle)
    source = payload["input"]
    pages = parse_pages(source)
    if len(pages) > MAX_PAGES:
        pages = pages[:MAX_PAGES]
    document, headings, paragraphs, warnings = reconstruct(pages)
    print(json.dumps({"ok": True, "html": document, "pages": len(pages),
                      "headings": headings, "paragraphs": paragraphs,
                      "warnings": warnings}, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": "reconstruction_failed",
                          "detail": str(exc)[:300]}))
        sys.exit(1)
