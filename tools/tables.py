#!/usr/bin/env python3
"""Extract simple text-based tables from PDF pages into CSV or XLSX.

This is deliberately conservative: tables are detected from aligned text columns
using pdftotext -layout. Scanned pages need OCR first. The generated XLSX uses
inline strings so document-derived values are never interpreted as formulas.
"""
import csv
import json
import os
import re
import subprocess
import sys
import zipfile
from xml.sax.saxutils import escape

MAX_PAGES = 500
MAX_TABLES = 100
MAX_ROWS = 5000
MAX_COLUMNS = 80
MAX_TOTAL_CELLS = 500_000
ILLEGAL_XML_RE = re.compile(r"[\x00-\x08\x0b\x0c\x0e-\x1f\ud800-\udfff\ufffe\uffff]")
PURE_NUMBER_RE = re.compile(r"^[-+]?\d+(?:\.\d+)?$")


def split_columns(line):
    return [part.strip() for part in re.split(r"\s{2,}", line.rstrip()) if part.strip()]


def parse_tables(text, page):
    tables = []
    current = []
    blank_lines = 0
    for line in text.replace("\r\n", "\n").replace("\f", "").split("\n"):
        cells = split_columns(line)
        if len(cells) >= 2:
            blank_lines = 0
            current.append(cells)
        elif not line.strip():
            blank_lines += 1
            if current and blank_lines >= 2:
                tables.append((page, current))
                current = []
        else:
            if current:
                tables.append((page, current))
                current = []
            blank_lines = 0
    if current:
        tables.append((page, current))
    return tables


def normalize_rows(rows):
    truncated = [row[:MAX_COLUMNS] for row in rows[:MAX_ROWS]]
    width = max(len(row) for row in truncated)
    return [row + [""] * (width - len(row)) for row in truncated]


def safe_csv(value):
    text = str(value)
    if PURE_NUMBER_RE.match(text):
        return text
    if text.startswith(("\n", "\t", "\r")) or text.lstrip(" \t\r\n").startswith(
        ("=", "+", "-", "@")
    ):
        text = "'" + text
    return text


def write_csv(path, rows):
    with open(path, "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle, quoting=csv.QUOTE_MINIMAL)
        for row in rows:
            writer.writerow([safe_csv(cell) for cell in row])


def cell_xml(value, row, column):
    clean = ILLEGAL_XML_RE.sub("", str(value))
    text = escape(clean)
    return (
        f'<c r="{column}{row}" t="inlineStr"><is><t xml:space="preserve">'
        f"{text}</t></is></c>"
    )


def column_name(index):
    name = ""
    while index > 0:
        index, remainder = divmod(index - 1, 26)
        name = chr(65 + remainder) + name
    return name


def zip_write(archive, name, data):
    info = zipfile.ZipInfo(name, date_time=(2024, 1, 1, 0, 0, 0))
    info.compress_type = zipfile.ZIP_DEFLATED
    archive.writestr(info, data)


def write_xlsx(path, tables):
    content_types = [
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>',
        '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">',
        '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>',
        '<Default Extension="xml" ContentType="application/xml"/>',
        '<Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>',
        '<Override PartName="/xl/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/>',
    ]
    for index in range(1, len(tables) + 1):
        content_types.append(
            f'<Override PartName="/xl/worksheets/sheet{index}.xml" '
            'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>'
        )
    content_types.append("</Types>")

    workbook_sheets = "".join(
        f'<sheet name="Table {index}" sheetId="{index}" r:id="rId{index}"/>'
        for index in range(1, len(tables) + 1)
    )
    workbook = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" '
        'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">'
        f"<sheets>{workbook_sheets}</sheets></workbook>"
    )
    workbook_rels = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        + "".join(
            f'<Relationship Id="rId{index}" '
            'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" '
            f'Target="worksheets/sheet{index}.xml"/>'
            for index in range(1, len(tables) + 1)
        )
        + f'<Relationship Id="rId{len(tables) + 1}" '
        'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" '
        'Target="styles.xml"/></Relationships>'
    )
    styles = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
        '<fonts count="1"><font><sz val="11"/><name val="Calibri"/></font></fonts>'
        '<fills count="1"><fill><patternFill patternType="none"/></fill></fills>'
        '<borders count="1"><border/></borders>'
        '<cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs>'
        '<cellXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/></cellXfs>'
        "</styleSheet>"
    )
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as archive:
        zip_write(archive, "[Content_Types].xml", "".join(content_types))
        zip_write(archive, 
            "_rels/.rels",
            '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
            '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
            '<Relationship Id="rId1" '
            'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" '
            'Target="xl/workbook.xml"/></Relationships>',
        )
        zip_write(archive, "xl/workbook.xml", workbook)
        zip_write(archive, "xl/_rels/workbook.xml.rels", workbook_rels)
        zip_write(archive, "xl/styles.xml", styles)
        for index, rows in enumerate(tables, start=1):
            xml_rows = []
            for row_index, row in enumerate(rows, start=1):
                cells = "".join(
                    cell_xml(value, row_index, column_name(column_index))
                    for column_index, value in enumerate(row, start=1)
                )
                xml_rows.append(f'<row r="{row_index}">{cells}</row>')
            sheet = (
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                '<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
                f"<sheetData>{''.join(xml_rows)}</sheetData></worksheet>"
            )
            zip_write(archive, f"xl/worksheets/sheet{index}.xml", sheet)


def write_json(path, tables):
    payload = [
        {"table": index, "page": page, "rows": rows}
        for index, (page, rows) in enumerate(tables, start=1)
    ]
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, ensure_ascii=False, indent=2)


def _md_escape(value):
    return str(value).replace("\\", "\\\\").replace("|", "\\|").replace("\r", " ").replace("\n", " ")


def write_markdown(path, tables):
    parts = []
    for index, (page, rows) in enumerate(tables, start=1):
        parts.append(f"## Table {index} (page {page})\n")
        if not rows:
            continue
        header = [_md_escape(c) for c in rows[0]]
        parts.append("| " + " | ".join(header) + " |")
        parts.append("| " + " | ".join("---" for _ in header) + " |")
        for row in rows[1:]:
            parts.append("| " + " | ".join(_md_escape(c) for c in row) + " |")
        parts.append("")
    with open(path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(parts))


def parse_pages_spec(spec, page_count):
    selected = set()
    for raw in str(spec or "1-z").split(","):
        token = raw.strip().lower()
        if not token:
            continue
        if "-" in token:
            first_raw, last_raw = token.split("-", 1)
            first = page_count if first_raw.strip() == "z" else int(first_raw.strip())
            last = page_count if last_raw.strip() == "z" else int(last_raw.strip())
            if first < 1 or last > page_count or first > last:
                raise ValueError("page range out of bounds")
            if last - first + 1 > MAX_PAGES or len(selected) + (last - first + 1) > MAX_PAGES:
                raise ValueError("page selection exceeds the extraction limit")
            selected.update(range(first, last + 1))
        else:
            page = page_count if token == "z" else int(token)
            if page < 1 or page > page_count:
                raise ValueError("page number out of bounds")
            selected.add(page)
            if len(selected) > MAX_PAGES:
                raise ValueError("page selection exceeds the extraction limit")
    if not selected:
        raise ValueError("no valid pages selected")
    return sorted(selected)


def read_page_count(source):
    info = subprocess.run(
        ["pdfinfo", "--", source], capture_output=True, text=True, timeout=60
    )
    if info.returncode != 0:
        raise ValueError("could not inspect PDF page count")
    match = re.search(r"^Pages:\s+(\d+)\s*$", info.stdout, re.MULTILINE)
    if not match:
        raise ValueError("could not determine PDF page count")
    return int(match.group(1))


def bounded_preview(rows):
    out = []
    for row in rows[:5]:
        out.append([str(cell)[:120] for cell in row[:12]])
    return out


def main():
    payload = json.load(sys.stdin)
    source = payload["input"]
    output_dir = payload["output_dir"]
    os.makedirs(output_dir, mode=0o700, exist_ok=True)
    pages_spec = str(payload.get("pages", "1-z") or "1-z")
    format_name = str(payload.get("format", "csv")).lower()
    if format_name not in ("csv", "xlsx", "json", "md"):
        raise ValueError("format must be csv, xlsx, json or md")
    min_rows = max(2, min(50, int(payload.get("min_rows", 2))))
    min_columns = max(2, min(30, int(payload.get("min_columns", 2))))

    page_count = read_page_count(source)
    selected = parse_pages_spec(pages_spec, page_count)

    # Run pdftotext once instead of spawning a process per page.
    result = subprocess.run(
        [
            "pdftotext", "-layout", "-f", str(selected[0]),
            "-l", str(selected[-1]), "--", source, "-",
        ],
        capture_output=True,
        text=True,
        timeout=180,
    )
    if result.returncode != 0:
        raise ValueError("pdftotext failed while extracting tables")
    all_pages = result.stdout.replace("\r\n", "\n").split("\f")
    offset = selected[0]

    tables = []
    total_cells = 0
    for page in selected:
        idx = page - offset
        if idx < 0 or idx >= len(all_pages):
            continue
        for table_page, rows in parse_tables(all_pages[idx], page):
            rows = normalize_rows(rows)
            if len(rows) < min_rows or len(rows[0]) < min_columns:
                continue
            cell_count = len(rows) * len(rows[0])
            if total_cells + cell_count > MAX_TOTAL_CELLS:
                break
            total_cells += cell_count
            tables.append((table_page, rows))
            if len(tables) >= MAX_TABLES:
                break
        if len(tables) >= MAX_TABLES or total_cells >= MAX_TOTAL_CELLS:
            break
    if not tables:
        raise ValueError(
            "no tables were detected; scanned pages need OCR and irregular layouts may not be supported"
        )

    files = []
    summary = []
    if format_name == "csv":
        for index, (_page, rows) in enumerate(tables, start=1):
            path = os.path.join(output_dir, f"table-{index:03d}.csv")
            write_csv(path, rows)
            files.append(path)
    elif format_name == "xlsx":
        path = os.path.join(output_dir, "tables.xlsx")
        write_xlsx(path, [rows for _page, rows in tables])
        files.append(path)
    elif format_name == "json":
        path = os.path.join(output_dir, "tables.json")
        write_json(path, tables)
        files.append(path)
    else:
        path = os.path.join(output_dir, "tables.md")
        write_markdown(path, tables)
        files.append(path)

    for index, (page, rows) in enumerate(tables[:30], start=1):
        summary.append(
            {
                "index": index,
                "page": page,
                "rows": len(rows),
                "columns": len(rows[0]),
                "preview": bounded_preview(rows),
            }
        )
    print(
        json.dumps(
            {
                "ok": True,
                "format": format_name,
                "tables": len(tables),
                "files": files,
                "summary": summary,
            },
            ensure_ascii=False,
        )
    )
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "table_extraction_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
