#!/usr/bin/env python3
"""Search PDF text and common PII patterns, returning normalized redaction boxes.

Uses `pdftotext -bbox-layout` so returned rectangles align with the visible page
area and can be reviewed by the user before irreversible redaction runs.
"""
import json
import math
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

MAX_PAGES = 100
MAX_MATCHES = 200
MAX_XML_BYTES = 16 * 1024 * 1024

EMAIL_RE = re.compile(r"\b[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}\b")
IBAN_RE = re.compile(r"\b[A-Z]{2}\d{2}(?:[\s-]?[A-Z0-9]{4}){2,7}(?:[\s-]?[A-Z0-9]{1,4})?\b")
PHONE_RE = re.compile(r"(?:\+?\d[\d\s\-()]{7,16}\d)")
CARD_RE = re.compile(r"\b(?:\d[\s-]?){13,19}\b")
CNP_RE = re.compile(r"\b[1-8]\d{12}\b")


def valid_cnp(value):
    if not CNP_RE.fullmatch(value):
        return False
    weights = [2, 7, 9, 1, 4, 6, 3, 5, 8, 2, 7, 9]
    total = sum(int(value[i]) * weights[i] for i in range(12))
    ctrl = total % 11
    if ctrl == 10:
        ctrl = 1
    return ctrl == int(value[12])


def valid_luhn(raw):
    digits = [int(ch) for ch in raw if ch.isdigit()]
    if not 13 <= len(digits) <= 19:
        return False
    total = 0
    for idx, digit in enumerate(reversed(digits)):
        if idx % 2 == 1:
            digit *= 2
            if digit > 9:
                digit -= 9
        total += digit
    return total % 10 == 0


def valid_iban(raw):
    compact = re.sub(r"[\s-]+", "", raw).upper()
    if not 15 <= len(compact) <= 34:
        return False
    if not re.fullmatch(r"[A-Z]{2}\d{2}[A-Z0-9]+", compact):
        return False
    rearranged = compact[4:] + compact[:4]
    numeric = "".join(str(ord(ch) - 55) if ch.isalpha() else ch for ch in rearranged)
    remainder = 0
    for ch in numeric:
        remainder = (remainder * 10 + int(ch)) % 97
    return remainder == 1


def _local(tag):
    return tag.split("}")[-1] if "}" in tag else tag


def _merge_boxes(boxes, pw, ph, pad=0.002):
    x0 = min(b[0] for b in boxes) / pw - pad
    y0 = min(b[1] for b in boxes) / ph - pad
    x1 = max(b[2] for b in boxes) / pw + pad
    y1 = max(b[3] for b in boxes) / ph + pad
    x0 = max(0.0, min(1.0, x0))
    y0 = max(0.0, min(1.0, y0))
    x1 = max(0.0, min(1.0, x1))
    y1 = max(0.0, min(1.0, y1))
    return {
        "x": round(x0, 5),
        "y": round(y0, 5),
        "w": round(max(0.001, x1 - x0), 5),
        "h": round(max(0.001, y1 - y0), 5),
    }


def _find_line_spans(words, patterns, terms):
    if not words:
        return []
    parts = []
    spans = []
    cursor = 0
    for word in words:
        text = word[4]
        if parts:
            parts.append(" ")
            cursor += 1
        start = cursor
        parts.append(text)
        cursor += len(text)
        spans.append((start, cursor, word))
    line = "".join(parts)
    lowered = line.lower()
    hits = []

    def add_hit(label, start, end):
        matched_words = [w for s, e, w in spans if e > start and s < end]
        if matched_words:
            hits.append((label, line[start:end][:80], matched_words))

    for term in terms:
        needle = term.lower()
        pos = 0
        while True:
            idx = lowered.find(needle, pos)
            if idx < 0:
                break
            add_hit("term", idx, idx + len(needle))
            pos = idx + len(needle)

    if "email" in patterns:
        for m in EMAIL_RE.finditer(line):
            add_hit("email", m.start(), m.end())
    if "iban" in patterns:
        for m in IBAN_RE.finditer(line):
            if valid_iban(m.group(0)):
                add_hit("iban", m.start(), m.end())
    if "cnp" in patterns:
        for m in CNP_RE.finditer(line):
            if valid_cnp(m.group(0)):
                add_hit("cnp", m.start(), m.end())
    if "card" in patterns:
        for m in CARD_RE.finditer(line):
            if valid_luhn(m.group(0)):
                add_hit("card", m.start(), m.end())
    if "phone" in patterns:
        for m in PHONE_RE.finditer(line):
            digits = sum(c.isdigit() for c in m.group(0))
            if 9 <= digits <= 15:
                add_hit("phone", m.start(), m.end())
    return hits


def main():
    payload = json.load(sys.stdin)
    source = payload["input"]
    terms = [str(t).strip() for t in (payload.get("terms") or []) if str(t).strip()][:50]
    patterns = {str(p).strip().lower() for p in (payload.get("patterns") or [])}
    allowed_patterns = {"email", "iban", "cnp", "card", "phone"}
    patterns &= allowed_patterns
    if not terms and not patterns:
        raise ValueError("provide at least one search term or PII pattern")

    proc = subprocess.run(
        ["pdftotext", "-f", "1", "-l", str(MAX_PAGES), "-bbox-layout", "--", source, "-"],
        capture_output=True,
        timeout=120,
    )
    if proc.returncode != 0:
        raise RuntimeError("pdftotext bbox extraction failed")
    raw = proc.stdout
    if len(raw) > MAX_XML_BYTES:
        raise ValueError("document text map exceeds size limit")
    xml_text = raw.decode("utf-8", "replace")
    if re.search(r"<!ENTITY", xml_text, re.IGNORECASE):
        raise ValueError("unexpected XML entity declaration in pdftotext output")
    # pdftotext -bbox-layout emits a standard <!DOCTYPE html ...> header; strip
    # any DOCTYPE preamble before parsing with ElementTree (no external DTD load).
    xml_text = re.sub(r"<!DOCTYPE[^>]*>", "", xml_text, count=1, flags=re.IGNORECASE)

    root = ET.fromstring(xml_text)
    matches = []
    page_index = 0
    for elem in root.iter():
        if _local(elem.tag) != "page":
            continue
        page_index += 1
        try:
            pw = float(elem.attrib.get("width", "0"))
            ph = float(elem.attrib.get("height", "0"))
        except ValueError:
            continue
        if not (math.isfinite(pw) and math.isfinite(ph) and pw > 0 and ph > 0):
            continue
        for line_elem in elem.iter():
            if _local(line_elem.tag) != "line":
                continue
            words = []
            for word_elem in line_elem:
                if _local(word_elem.tag) != "word":
                    continue
                text = (word_elem.text or "").strip()
                if not text:
                    continue
                try:
                    x0 = float(word_elem.attrib["xMin"])
                    y0 = float(word_elem.attrib["yMin"])
                    x1 = float(word_elem.attrib["xMax"])
                    y1 = float(word_elem.attrib["yMax"])
                except (KeyError, ValueError):
                    continue
                if all(math.isfinite(v) for v in (x0, y0, x1, y1)):
                    words.append((x0, y0, x1, y1, text))
            for label, matched, mwords in _find_line_spans(words, patterns, terms):
                if len(matches) >= MAX_MATCHES:
                    break
                rect = _merge_boxes(mwords, pw, ph)
                matches.append({
                    "page": page_index,
                    "label": label,
                    "match": matched,
                    **rect,
                })
            if len(matches) >= MAX_MATCHES:
                break
        if len(matches) >= MAX_MATCHES:
            break

    print(json.dumps({
        "ok": True,
        "pages_scanned": page_index,
        "matches": matches,
        "truncated": len(matches) >= MAX_MATCHES,
    }, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "redact_search_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
