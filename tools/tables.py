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


def split_columns(line):
    return [part.strip() for part in re.split(r"\s{2,}", line.rstrip()) if part.strip()]


def parse_tables(text, page):
    tables = []
    current = []
    blank_lines = 0
    for line in text.replace("\r\n", "\n").split("\n"):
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
    width = max(len(row) for row in rows)
    return [row + [""] * (width - len(row)) for row in rows]


def safe_csv(value):
    text = str(value)
    if text.startswith(("=", "+", "-", "@", "\t", "\r")):
        text = "'" + text
    return text


def write_csv(path, rows):
    with open(path, "w", encoding="utf-8", newline="") as handle:
        writer = csv.writer(handle, quoting=csv.QUOTE_MINIMAL)
        for row in rows:
            writer.writerow([safe_csv(cell) for cell in row])


def cell_xml(value, row, column):
    text = escape(safe_csv(value))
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


def main():
    payload = json.load(sys.stdin)
    source = payload["input"]
    output_dir = payload["output_dir"]
    os.makedirs(output_dir, mode=0o700, exist_ok=True)
    pages_spec = str(payload.get("pages", "1-z") or "1-z")
    format_name = str(payload.get("format", "csv")).lower()
    if format_name not in ("csv", "xlsx"):
        raise ValueError("format must be csv or xlsx")
    min_rows = max(2, min(50, int(payload.get("min_rows", 2))))
    min_columns = max(2, min(30, int(payload.get("min_columns", 2))))

    page_count = int(
        subprocess.run(
            ["pdfinfo", source], capture_output=True, text=True, timeout=60
        ).stdout.split("Pages:")[1].split()[0]
    )
    selected = []
    for token in pages_spec.split(","):
        token = token.strip()
        if not token:
            continue
        if "-" in token:
            first, last = token.split("-", 1)
            first = page_count if first == "z" else int(first)
            last = page_count if last == "z" else int(last)
            selected.extend(range(first, last + 1))
        else:
            selected.append(page_count if token == "z" else int(token))
    selected = sorted({page for page in selected if 1 <= page <= page_count})
    if not selected:
        raise ValueError("no valid pages selected")
    if len(selected) > MAX_PAGES:
        raise ValueError("page selection exceeds the extraction limit")

    tables = []
    for page in selected:
        result = subprocess.run(
            ["pdftotext", "-layout", "-f", str(page), "-l", str(page), source, "-"],
            capture_output=True,
            text=True,
            timeout=120,
        )
        if result.returncode != 0:
            raise ValueError("pdftotext failed for page " + str(page))
        for table_page, rows in parse_tables(result.stdout, page):
            rows = normalize_rows(rows)[:MAX_ROWS]
            if len(rows) < min_rows:
                continue
            if len(rows[0]) < min_columns:
                continue
            if len(rows[0]) > MAX_COLUMNS:
                rows = [row[:MAX_COLUMNS] for row in rows]
            tables.append((table_page, rows))
            if len(tables) >= MAX_TABLES:
                break
        if len(tables) >= MAX_TABLES:
            break
    if not tables:
        raise ValueError(
            "no tables were detected; scanned pages need OCR and irregular layouts may not be supported"
        )

    files = []
    summary = []
    if format_name == "csv":
        if len(tables) == 1:
            path = os.path.join(output_dir, "table-001.csv")
            write_csv(path, tables[0][1])
            files.append(path)
        else:
            for index, (_page, rows) in enumerate(tables, start=1):
                path = os.path.join(output_dir, f"table-{index:03d}.csv")
                write_csv(path, rows)
                files.append(path)
    else:
        path = os.path.join(output_dir, "tables.xlsx")
        write_xlsx(path, [rows for _page, rows in tables])
        files.append(path)

    for index, (page, rows) in enumerate(tables, start=1):
        summary.append(
            {
                "index": index,
                "page": page,
                "rows": len(rows),
                "columns": len(rows[0]),
                "preview": rows[:5],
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
