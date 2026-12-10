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


def clean(lines):
    result = []
    for line in lines:
        value = line.rstrip("\n\r")
        if len(value) > MAX_LINE_LENGTH:
            value = value[:MAX_LINE_LENGTH] + "…"
        result.append(value)
    return result


def main():
    if len(sys.argv) != 3:
        print(json.dumps({"error": "usage"}))
        return 2
    with open(sys.argv[1], "r", encoding="utf-8", errors="replace") as handle:
        left = clean(handle.readlines())
    with open(sys.argv[2], "r", encoding="utf-8", errors="replace") as handle:
        right = clean(handle.readlines())
    matcher = difflib.SequenceMatcher(a=left, b=right, autojunk=False)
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
                    entries.append({"type": "added", "text": line})
        elif tag == "delete":
            removed += i2 - i1
            if len(entries) < MAX_LINES:
                for line in left[i1:i2]:
                    if len(entries) >= MAX_LINES:
                        break
                    entries.append({"type": "removed", "text": line})
        else:
            changed += max(i2 - i1, j2 - j1)
            if len(entries) < MAX_LINES:
                for offset in range(max(i2 - i1, j2 - j1)):
                    if len(entries) >= MAX_LINES:
                        break
                    before = left[i1 + offset] if i1 + offset < i2 else ""
                    after = right[j1 + offset] if j1 + offset < j2 else ""
                    entries.append(
                        {"type": "changed", "before": before, "after": after}
                    )
    print(
        json.dumps(
            {
                "left_lines": len(left),
                "right_lines": len(right),
                "added": added,
                "removed": removed,
                "changed": changed,
                "identical": added == 0 and removed == 0 and changed == 0,
                "entries": entries,
                "truncated": added + removed + changed > len(entries),
            },
            ensure_ascii=False,
        )
    )
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "comparison_failed", "detail": str(exc)[:200]}))
        sys.exit(1)
