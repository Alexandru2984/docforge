#!/usr/bin/env python3
"""Smart PDF splitting: by bookmark level or target file size."""
import json
import os
import re
import sys

import pikepdf

MAX_OUTPUTS = 100


def safe_stem(title, fallback):
    clean = re.sub(r"[\x00-\x1f\x7f-\x9f/\\:*?\"<>|;]+", "_", str(title or "").strip())
    clean = re.sub(r"\s+", " ", clean).strip(". ")
    encoded = clean.encode("utf-8")[:100].decode("utf-8", "ignore").rstrip(". ")
    return encoded or fallback


def page_map(pdf):
    return {page.obj.objgen: idx for idx, page in enumerate(pdf.pages, start=1)}


def resolve_page(item, pages):
    dest = item.get("/Dest")
    if dest is None:
        action = item.get("/A")
        if isinstance(action, pikepdf.Dictionary) and str(action.get("/S", "")) == "/GoTo":
            dest = action.get("/D")
    if isinstance(dest, pikepdf.Array) and len(dest) > 0 and isinstance(dest[0], pikepdf.Object):
        return pages.get(dest[0].objgen)
    return None


def collect_bookmarks(outlines, pages, target_level=1):
    results = []
    visited = set()
    budget = [2000]

    def walk(node, level):
        item = node.get("/First")
        while item is not None and budget[0] > 0:
            objgen = getattr(item, "objgen", (0, 0))
            if objgen != (0, 0):
                if objgen in visited:
                    break
                visited.add(objgen)
            budget[0] -= 1
            page_num = resolve_page(item, pages)
            if level <= target_level and page_num is not None:
                results.append((page_num, str(item.get("/Title", "")).strip()))
            if level < target_level:
                walk(item, level + 1)
            item = item.get("/Next")

    if outlines is not None:
        walk(outlines, 1)
    # Deduplicate by start page, preserving order.
    dedup = {}
    for page_num, title in sorted(results, key=lambda pair: pair[0]):
        if page_num not in dedup:
            dedup[page_num] = title
    return sorted(dedup.items(), key=lambda pair: pair[0])


def write_range(src_pdf, start_page, end_page, out_path):
    with pikepdf.Pdf.new() as out:
        for page_num in range(start_page, end_page + 1):
            out.pages.append(src_pdf.pages[page_num - 1])
        out.save(
            out_path,
            object_stream_mode=pikepdf.ObjectStreamMode.generate,
            compress_streams=True,
        )
    return os.path.getsize(out_path)


def split_bookmarks(payload):
    source = payload["input"]
    output_dir = payload["output_dir"]
    level = max(1, min(2, int(payload.get("level", 1) or 1)))
    os.makedirs(output_dir, mode=0o700, exist_ok=True)
    files = []
    with pikepdf.open(source) as pdf:
        total = len(pdf.pages)
        if total == 0:
            raise ValueError("document has no pages")
        marks = collect_bookmarks(pdf.Root.get("/Outlines"), page_map(pdf), level)
        if not marks:
            raise ValueError("document has no bookmarks with valid page destinations")
        ranges = []
        if marks[0][0] > 1:
            ranges.append((1, marks[0][0] - 1, "Cover"))
        for idx, (start, title) in enumerate(marks):
            end = (marks[idx + 1][0] - 1) if idx + 1 < len(marks) else total
            if start <= end:
                ranges.append((start, end, title))
        if len(ranges) > MAX_OUTPUTS:
            raise ValueError("bookmark split would exceed 100 output files")
        used = set()
        for idx, (start, end, title) in enumerate(ranges, start=1):
            stem = safe_stem(title, f"section-{idx:02d}")
            name = f"{idx:02d}-{stem}.pdf"
            counter = 2
            while name.lower() in used:
                name = f"{idx:02d}-{stem}-{counter}.pdf"
                counter += 1
            used.add(name.lower())
            out_path = os.path.join(output_dir, name)
            write_range(pdf, start, end, out_path)
            files.append({"path": out_path, "name": name, "pages": f"{start}-{end}"})
    return {"ok": True, "mode": "bookmarks", "parts": len(files), "files": files}


def split_size(payload):
    source = payload["input"]
    output_dir = payload["output_dir"]
    target_bytes = int(payload.get("target_bytes", 10 * 1024 * 1024))
    target_bytes = max(64 * 1024, min(200 * 1024 * 1024, target_bytes))
    os.makedirs(output_dir, mode=0o700, exist_ok=True)
    files = []
    oversized_pages = []
    with pikepdf.open(source) as pdf:
        total = len(pdf.pages)
        if total == 0:
            raise ValueError("document has no pages")
        start = 1
        part = 1
        while start <= total:
            if part > MAX_OUTPUTS:
                raise ValueError("size split would exceed 100 output files")
            low, high = start, total
            best_end = start
            probe_path = os.path.join(output_dir, f".probe-{part}.pdf")
            while low <= high:
                mid = (low + high) // 2
                size = write_range(pdf, start, mid, probe_path)
                if size <= target_bytes:
                    best_end = mid
                    low = mid + 1
                else:
                    high = mid - 1
            if os.path.exists(probe_path):
                os.unlink(probe_path)
            name = f"part-{part:02d}.pdf"
            out_path = os.path.join(output_dir, name)
            actual = write_range(pdf, start, best_end, out_path)
            if best_end == start and actual > target_bytes:
                oversized_pages.append(start)
            files.append({
                "path": out_path,
                "name": name,
                "pages": f"{start}-{best_end}" if best_end > start else str(start),
                "size_bytes": actual,
            })
            start = best_end + 1
            part += 1
    return {
        "ok": True,
        "mode": "size",
        "target_bytes": target_bytes,
        "parts": len(files),
        "oversized_pages": oversized_pages,
        "files": files,
    }


def main():
    if len(sys.argv) != 2 or sys.argv[1] not in ("bookmarks", "size"):
        print(json.dumps({"error": "usage"}))
        return 2
    payload = json.load(sys.stdin)
    result = split_bookmarks(payload) if sys.argv[1] == "bookmarks" else split_size(payload)
    print(json.dumps(result, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "split_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
