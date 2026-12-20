#!/usr/bin/env python3
"""Reconstruct an editable DOCX from a PDF using local LibreOffice.

Modes:
  text   — text-first paragraphs with page breaks (no layout/image guarantee)
  layout — LibreOffice PDF import, best-effort visual reconstruction
  ocr    — OCR first, then text-first reconstruction

This helper never embeds page screenshots as the document content. Layout mode
uses LibreOffice's Writer PDF import and is explicitly best-effort.
"""
import html
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile

MAX_PAGES = 500
MAX_DOCX_XML_BYTES = 50 * 1024 * 1024

HARDENED_XCU = """<?xml version="1.0" encoding="UTF-8"?>
<oor:items xmlns:oor="http://openoffice.org/2001/registry" xmlns:xs="http://www.w3.org/2001/XMLSchema" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance">
  <item oor:path="/org.openoffice.Office.Common/Security/Scripting">
    <prop oor:name="MacroSecurityLevel" oor:op="fuse"><value>3</value></prop>
    <prop oor:name="DisableMacrosExecution" oor:op="fuse"><value>true</value></prop>
  </item>
  <item oor:path="/org.openoffice.Office.Writer/Content/Update">
    <prop oor:name="Link" oor:op="fuse"><value>0</value></prop>
  </item>
  <item oor:path="/org.openoffice.Office.Calc/Content/Update">
    <prop oor:name="Link" oor:op="fuse"><value>0</value></prop>
  </item>
</oor:items>
"""


def write_hardened_profile(profile_dir):
    user_dir = os.path.join(profile_dir, "user")
    os.makedirs(user_dir, mode=0o700, exist_ok=True)
    with open(os.path.join(user_dir, "registrymodifications.xcu"), "w", encoding="utf-8") as handle:
        handle.write(HARDENED_XCU)


def run(argv, timeout=600):
    result = subprocess.run(
        argv, capture_output=True, text=True, timeout=timeout
    )
    if result.returncode != 0:
        raise RuntimeError(
            (result.stderr or result.stdout or "conversion failed")[:300]
        )
    return result


def extract_pages(path, pages_spec):
    result = run(["pdftotext", "-layout", "--", path, "-"], timeout=240)
    pages = result.stdout.replace("\r\n", "\n").split("\f")
    if pages and not pages[-1].strip():
        pages.pop()
    if not pages:
        raise ValueError("the PDF has no extractable text; use OCR mode")
    if pages_spec:
        selected = []
        count = len(pages)
        for token in pages_spec.split(","):
            token = token.strip().lower()
            if not token:
                continue
            if "-" in token:
                first_raw, last_raw = token.split("-", 1)
                first = count if first_raw.strip() == "z" else int(first_raw.strip())
                last = count if last_raw.strip() == "z" else int(last_raw.strip())
                if first < 1 or last > count or first > last:
                    raise ValueError("page range out of bounds")
                if len(selected) + (last - first + 1) > MAX_PAGES:
                    raise ValueError("page selection exceeds the conversion limit")
                selected.extend(range(first, last + 1))
            else:
                page = count if token == "z" else int(token)
                if page < 1 or page > count:
                    raise ValueError("page number out of bounds")
                selected.append(page)
                if len(selected) > MAX_PAGES:
                    raise ValueError("page selection exceeds the conversion limit")
        pages = [pages[index - 1] for index in selected]
    if len(pages) > MAX_PAGES:
        raise ValueError("page selection exceeds the conversion limit")
    return pages


def text_mode_html(pages):
    body = []
    for index, page in enumerate(pages, start=1):
        if index > 1:
            body.append('<p style="page-break-before: always"></p>')
        lines = page.split("\n")
        nonempty = [line.rstrip() for line in lines if line.strip()]
        if not nonempty:
            body.append("<p>&nbsp;</p>")
            continue
        for line in nonempty:
            body.append(f"<p>{html.escape(line)}</p>")
    return (
        "<!doctype html><html><head><meta charset='utf-8'>"
        "<style>body{font-family:'DejaVu Sans',Arial,sans-serif;"
        "font-size:11pt;line-height:1.35;}p{margin:0 0 4pt 0;}</style>"
        "</head><body>" + "".join(body) + "</body></html>"
    )


def convert_html(html_path, output_dir, profile):
    uri = Path(profile).resolve().as_uri()
    run(
        [
            "soffice", "--headless", "--norestore", "--nolockcheck", "--nodefault",
            "--nofirststartwizard", f"-env:UserInstallation={uri}",
            "--convert-to", "docx:MS Word 2007 XML", "--outdir", output_dir,
            html_path,
        ],
        timeout=300,
    )


def convert_layout(pdf_path, output_dir, profile):
    uri = Path(profile).resolve().as_uri()
    run(
        [
            "soffice", "--headless", "--norestore", "--nolockcheck", "--nodefault",
            "--nofirststartwizard", f"-env:UserInstallation={uri}",
            "--infilter=writer_pdf_import",
            "--convert-to", "docx:MS Word 2007 XML", "--outdir", output_dir,
            pdf_path,
        ],
        timeout=600,
    )


def validate_docx(path):
    if not os.path.exists(path) or os.path.getsize(path) < 1000:
        raise ValueError("LibreOffice did not produce a DOCX file")
    with zipfile.ZipFile(path) as archive:
        infos = {info.filename: info for info in archive.infolist()}
        if "word/document.xml" not in infos or "[Content_Types].xml" not in infos:
            raise ValueError("the generated file is not a valid DOCX package")
        doc_info = infos["word/document.xml"]
        if doc_info.file_size > MAX_DOCX_XML_BYTES:
            raise ValueError("the generated DOCX XML exceeds the size limit")
        raw = archive.read("word/document.xml")
        xml = raw.decode("utf-8", "replace")
        if re.search(r"<!DOCTYPE|<!ENTITY", xml, re.IGNORECASE):
            raise ValueError("unexpected XML declaration in DOCX")
        root = ET.fromstring(raw)
        has_content = any(
            (elem.text or "").strip()
            for elem in root.iter()
            if elem.tag.endswith("}t")
        )
        if not has_content:
            raise ValueError("the generated DOCX contains no usable text")


def main():
    payload = json.load(sys.stdin)
    mode = str(payload.get("mode", "text"))
    if mode not in ("text", "layout", "ocr"):
        raise ValueError("unsupported conversion mode")
    source = payload["input"]
    output = payload["output"]
    with tempfile.TemporaryDirectory(prefix="docforge-docx-") as work:
        profile = os.path.join(work, "profile")
        write_hardened_profile(profile)
        source_path = source
        if mode == "ocr":
            ocr_path = os.path.join(work, "ocr.pdf")
            run(
                [
                    "ocrmypdf", "--skip-text", "--optimize", "1", "--jobs", "1",
                    "--language", "ron+eng", source, ocr_path,
                ],
                timeout=600,
            )
            source_path = ocr_path
        out_dir = os.path.join(work, "out")
        os.makedirs(out_dir, mode=0o700)
        if mode == "layout":
            convert_layout(source_path, out_dir, profile)
        else:
            pages = extract_pages(source_path, str(payload.get("pages", "")))
            html_path = os.path.join(work, "document.html")
            with open(html_path, "w", encoding="utf-8") as handle:
                handle.write(text_mode_html(pages))
            convert_html(html_path, out_dir, profile)
        produced = [
            os.path.join(out_dir, name)
            for name in os.listdir(out_dir)
            if name.lower().endswith(".docx")
        ]
        if not produced:
            raise ValueError("LibreOffice did not produce a DOCX file")
        validate_docx(produced[0])
        shutil.copyfile(produced[0], output)
        validate_docx(output)
        print(json.dumps({"ok": True, "mode": mode}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "pdf_to_docx_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
