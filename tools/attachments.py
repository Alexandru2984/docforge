#!/usr/bin/env python3
"""Extract embedded PDF attachments into individual files.

Reads JSON from stdin: {"input","output_dir"}
Writes a JSON list of extracted filenames to stdout.
"""
import json
import os
import re
import sys

import pikepdf

MAX_ATTACHMENTS = 100
MAX_FILE_BYTES = 50 * 1024 * 1024
MAX_TOTAL_BYTES = 150 * 1024 * 1024
WINDOWS_RESERVED = {
    "CON", "PRN", "AUX", "NUL",
    *(f"COM{i}" for i in range(1, 10)),
    *(f"LPT{i}" for i in range(1, 10)),
}


def safe_name(value):
    value = str(value or "attachment")
    value = re.sub(
        r"[\x00-\x1f\x7f-\x9f\u200e\u200f\u202a-\u202e\u2066-\u2069/\\:*?\"<>|]+",
        "_",
        value,
    )
    value = value.strip(". ")
    if not value:
        return "attachment"
    stem, ext = os.path.splitext(value)
    if stem.upper() in WINDOWS_RESERVED:
        stem = "_" + stem
    # Truncate by UTF-8 byte length so Linux NAME_MAX (255 bytes) is never exceeded.
    ext_bytes = ext.encode("utf-8")[:24]
    max_stem_bytes = max(1, 180 - len(ext_bytes))
    stem_bytes = stem.encode("utf-8")[:max_stem_bytes]
    stem = stem_bytes.decode("utf-8", "ignore").rstrip(". ") or "attachment"
    ext = ext_bytes.decode("utf-8", "ignore")
    return stem + ext


def read_stream_bounded(stream_obj, limit):
    # Check declared length first, then read with chunk cap to avoid FlateDecode bombs.
    try:
        data = stream_obj.read_bytes()
    except Exception:
        return None
    if len(data) > limit:
        raise ValueError("attachment exceeds size limit")
    return data


def read_bounded_bytes(filespec, limit):
    ef = filespec.get("/EF") if isinstance(filespec, pikepdf.Dictionary) else None
    stream_obj = None
    if isinstance(ef, pikepdf.Dictionary):
        stream_obj = ef.get("/UF") or ef.get("/F")
    if stream_obj is None:
        return None
    # Use raw compressed size guard when available, and bound decompressed bytes.
    buf = stream_obj.get_raw_stream_buffer()
    raw_view = memoryview(buf)
    if raw_view.nbytes > limit:
        raise ValueError("attachment stream exceeds size limit")
    import zlib
    flt = stream_obj.get("/Filter")
    is_flate = flt == pikepdf.Name("/FlateDecode") or (
        isinstance(flt, pikepdf.Array) and len(flt) == 1 and flt[0] == pikepdf.Name("/FlateDecode")
    )
    if is_flate and "/DecodeParms" not in stream_obj:
        decomp = zlib.decompressobj()
        out = decomp.decompress(raw_view.tobytes(), limit + 1)
        if len(out) > limit or decomp.unconsumed_tail:
            raise ValueError("attachment exceeds decompressed size limit")
        tail = decomp.flush()
        if len(out) + len(tail) > limit:
            raise ValueError("attachment exceeds decompressed size limit")
        return out + tail
    return read_stream_bounded(stream_obj, limit)


def write_unique_exclusive(target, filename, data):
    stem, ext = os.path.splitext(filename)
    counter = 1
    while counter <= 1000:
        name = filename if counter == 1 else f"{stem}-{counter}{ext}"
        candidate = os.path.join(target, name)
        flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL
        if hasattr(os, "O_NOFOLLOW"):
            flags |= os.O_NOFOLLOW
        try:
            fd = os.open(candidate, flags, 0o600)
        except FileExistsError:
            counter += 1
            continue
        with os.fdopen(fd, "wb") as handle:
            handle.write(data)
        return name
    raise ValueError("too many conflicting attachment names")


def iter_filespecs(pdf):
    seen = set()
    try:
        for name, attachment in pdf.attachments.items():
            yield name, attachment.obj
            objgen = getattr(attachment.obj, "objgen", (0, 0))
            if objgen != (0, 0):
                seen.add(objgen)
    except Exception:
        pass
    for page_index, page in enumerate(pdf.pages, start=1):
        try:
            annots = page.obj.get("/Annots") or []
        except Exception:
            continue
        for annot in annots:
            try:
                if str(annot.get("/Subtype", "")) != "/FileAttachment":
                    continue
                fs = annot.get("/FS")
                if not isinstance(fs, pikepdf.Dictionary):
                    continue
                objgen = getattr(fs, "objgen", (0, 0))
                if objgen != (0, 0):
                    if objgen in seen:
                        continue
                    seen.add(objgen)
                name = str(fs.get("/UF") or fs.get("/F") or f"page-{page_index}-attachment")
                yield name, fs
            except Exception:
                continue


def main():
    payload = json.load(sys.stdin)
    target = payload["output_dir"]
    os.makedirs(target, mode=0o700, exist_ok=True)
    extracted = []
    skipped = []
    total_bytes = 0
    with pikepdf.open(payload["input"]) as pdf:
        for count, (name, filespec) in enumerate(iter_filespecs(pdf), start=1):
            if count > MAX_ATTACHMENTS:
                skipped.append("attachment_limit_reached")
                break
            remaining = MAX_TOTAL_BYTES - total_bytes
            if remaining <= 0:
                skipped.append("total_size_limit_reached")
                break
            try:
                data = read_bounded_bytes(filespec, min(MAX_FILE_BYTES, remaining))
                if data is None:
                    skipped.append(safe_name(name))
                    continue
            except Exception:
                skipped.append(safe_name(name))
                continue
            total_bytes += len(data)
            filename = safe_name(name)
            written = write_unique_exclusive(target, filename, data)
            extracted.append(written)
    print(json.dumps({"ok": True, "files": extracted, "skipped": skipped}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "attachment_extract_failed",
                          "detail": str(exc)[:300]}))
        sys.exit(1)
