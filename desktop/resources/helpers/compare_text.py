#!/usr/bin/env python3
"""Local text comparison of two PDFs with JSON and HTML reports."""
import difflib
import html
import json
import os
import subprocess
import sys

MAX_LINES = 4000
MAX_LINE_LENGTH = 600


def pages(path):
    result = subprocess.run(["pdftotext", "-layout", path, "-"],
                            capture_output=True, text=True, timeout=300)
    if result.returncode != 0:
        raise RuntimeError("pdftotext failed")
    data = result.stdout.replace("\r\n", "\n").split("\f")
    if data and not data[-1].strip():
        data.pop()
    return data


def lines(text):
    return [line.rstrip() for line in text.split("\n")]


def main():
    with open(sys.argv[1], "r", encoding="utf-8") as handle:
        plan = json.load(handle)
    left_pages = pages(plan["left_pdf"])
    right_pages = pages(plan["right_pdf"])
    left_lines = []
    right_lines = []
    for page in left_pages:
        left_lines.extend(lines(page))
    for page in right_pages:
        right_lines.extend(lines(page))
    matcher = difflib.SequenceMatcher(a=left_lines, b=right_lines, autojunk=False)
    added = removed = changed = 0
    entries = []
    changed_pages = set()
    for tag, i1, i2, j1, j2 in matcher.get_opcodes():
        if tag == "equal":
            continue
        if tag == "insert":
            added += j2 - j1
            for line in right_lines[j1:j2]:
                if len(entries) < MAX_LINES:
                    entries.append({"type": "added", "text": line[:MAX_LINE_LENGTH]})
        elif tag == "delete":
            removed += i2 - i1
            for line in left_lines[i1:i2]:
                if len(entries) < MAX_LINES:
                    entries.append({"type": "removed", "text": line[:MAX_LINE_LENGTH]})
        else:
            changed += max(i2 - i1, j2 - j1)
            for offset in range(max(i2 - i1, j2 - j1)):
                if len(entries) >= MAX_LINES:
                    break
                before = left_lines[i1 + offset] if i1 + offset < i2 else ""
                after = right_lines[j1 + offset] if j1 + offset < j2 else ""
                entries.append({"type": "changed",
                                "before": before[:MAX_LINE_LENGTH],
                                "after": after[:MAX_LINE_LENGTH]})
        # Approximate page mapping by line index across non-empty pages.
        page_cursor = 0
        for page_index, page in enumerate(left_pages):
            count = max(1, len(lines(page)))
            if i1 < page_cursor + count:
                changed_pages.add(page_index + 1)
                break
            page_cursor += count
    result = {
        "ok": True,
        "left_pages": len(left_pages),
        "right_pages": len(right_pages),
        "left_lines": len(left_lines),
        "right_lines": len(right_lines),
        "added": added,
        "removed": removed,
        "changed": changed,
        "identical": added == 0 and removed == 0 and changed == 0,
        "entries": entries,
        "changed_pages": sorted(changed_pages),
        "truncated": added + removed + changed > len(entries),
    }
    json_output = plan.get("json_output")
    html_output = plan.get("html_output")
    if json_output:
        with open(json_output, "w", encoding="utf-8") as handle:
            json.dump(result, handle, ensure_ascii=False, indent=2)
    if html_output:
        rows = []
        for entry in entries:
            if entry["type"] == "changed":
                body = ("<span class='removed'>%s</span><br><span class='added'>%s</span>"
                        % (html.escape(entry["before"]), html.escape(entry["after"])))
            else:
                body = html.escape(entry.get("text", ""))
            rows.append("<tr><td>%s</td><td>%s</td></tr>"
                        % (entry["type"], body))
        document = (
            "<!doctype html><meta charset='utf-8'><title>Text comparison</title>"
            "<style>body{font-family:DejaVu Sans,sans-serif;margin:24px}"
            "table{border-collapse:collapse;width:100%%}td{border-bottom:1px solid #ddd;"
            "padding:3px 6px;vertical-align:top}.added{background:#d9f5df}"
            ".removed{background:#fbdada}</style>"
            "<h1>Text comparison</h1><p>Added: %d · Removed: %d · Changed: %d</p>"
            "<table>%s</table>" % (added, removed, changed, "".join(rows))
        )
        with open(html_output, "w", encoding="utf-8") as handle:
            handle.write(document)
    sys.stdout.write(json.dumps(result, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": "comparison_failed",
                          "detail": str(exc)[:300]}))
        sys.exit(1)
