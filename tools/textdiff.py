#!/usr/bin/env python3
"""Line-oriented text comparison for the document comparison tool.

Usage: textdiff.py <left.txt> <right.txt>
Outputs JSON with counts and a bounded set of changed lines.
"""
import difflib
import json
import sys

MAX_LINES = 2000
MAX_LINE_LENGTH = 500
MAX_INPUT_BYTES = 8 * 1024 * 1024
MAX_INPUT_LINES = 50_000


def excerpt(line):
    if len(line) > MAX_LINE_LENGTH:
        return line[:MAX_LINE_LENGTH] + "…"
    return line


def read_lines(path):
    lines = []
    total_bytes = 0
    truncated = False
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            total_bytes += len(line.encode("utf-8", "ignore"))
            if total_bytes > MAX_INPUT_BYTES or len(lines) >= MAX_INPUT_LINES:
                truncated = True
                break
            lines.append(line.rstrip("\n\r")[:MAX_LINE_LENGTH * 2])
    return lines, truncated


def main():
    if len(sys.argv) not in (3, 4):
        print(json.dumps({"error": "usage"}))
        return 2
    left, left_trunc = read_lines(sys.argv[1])
    right, right_trunc = read_lines(sys.argv[2])
    use_autojunk = max(len(left), len(right)) > 4000
    matcher = difflib.SequenceMatcher(a=left, b=right, autojunk=use_autojunk)
    added = removed = changed = 0
    entries = []
    for tag, i1, i2, j1, j2 in matcher.get_opcodes():
        if tag == "equal":
            continue
        if tag == "insert":
            added += j2 - j1
            if len(entries) < MAX_LINES:
                for line in right[j1:j2]:
                    if len(entries) >= MAX_LINES:
                        break
                    entries.append({"type": "added", "text": excerpt(line)})
        elif tag == "delete":
            removed += i2 - i1
            if len(entries) < MAX_LINES:
                for line in left[i1:i2]:
                    if len(entries) >= MAX_LINES:
                        break
                    entries.append({"type": "removed", "text": excerpt(line)})
        else:
            changed += max(i2 - i1, j2 - j1)
            if len(entries) < MAX_LINES:
                for offset in range(max(i2 - i1, j2 - j1)):
                    if len(entries) >= MAX_LINES:
                        break
                    before = left[i1 + offset] if i1 + offset < i2 else ""
                    after = right[j1 + offset] if j1 + offset < j2 else ""
                    entries.append(
                        {"type": "changed", "before": excerpt(before), "after": excerpt(after)}
                    )
    result = {
        "left_lines": len(left),
        "right_lines": len(right),
        "added": added,
        "removed": removed,
        "changed": changed,
        "identical": added == 0 and removed == 0 and changed == 0 and not (left_trunc or right_trunc),
        "entries": entries,
        "truncated": added + removed + changed > len(entries) or left_trunc or right_trunc,
    }
    if len(sys.argv) == 4:
        with open(sys.argv[3], "w", encoding="utf-8") as handle:
            json.dump(result, handle, ensure_ascii=False)
    else:
        print(json.dumps(result, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "comparison_failed", "detail": str(exc)[:200]}))
        sys.exit(1)
