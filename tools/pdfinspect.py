#!/usr/bin/env python3
"""Read PDF structure and metadata without modifying the document.

Usage: pdfinspect.py <input.pdf>
Writes a JSON object to stdout. Designed to run as an isolated subprocess.
"""
import json
import sys

import pikepdf

MAX_FIELDS = 500


def pdf_string(value):
    try:
        text = str(value)
    except Exception:
        return ""
    # Signature dictionaries contain raw CMS bytes in /Contents. Form field
    # values must never include binary payloads.
    text = "".join(
        ch for ch in text if ch in "\n\r\t" or ord(ch) >= 0x20
    )
    return text[:4000]


def field_type(field):
    obj = field
    seen = 0
    while seen < 8:
        if "/FT" in obj:
            return str(obj["/FT"])
        parent = obj.get("/Parent")
        if parent is None:
            break
        obj = parent
        seen += 1
    return ""


def button_options(field):
    options = []
    kids = field.get("/Kids")
    if kids is None:
        return options
    for kid in kids:
        try:
            normal = kid.get("/AP", {}).get("/N", {})
            for state in normal.keys():
                name = str(state).lstrip("/")
                if name and name != "Off" and name not in options:
                    options.append(name)
        except Exception:
            continue
    return options


def choice_options(field):
    options = []
    for item in field.get("/Opt", []) or []:
        try:
            if isinstance(item, pikepdf.Array) and len(item) >= 2:
                options.append(pdf_string(item[1]))
            else:
                options.append(pdf_string(item))
        except Exception:
            continue
    return options[:500]


def collect_fields(fields, out, depth=0, prefix=""):
    if depth > 12 or len(out) >= MAX_FIELDS:
        return
    for field in fields:
        try:
            name = pdf_string(field.get("/T", ""))
            full = (prefix + "." + name) if prefix and name else (name or prefix)
            ft = field_type(field)
            value = field.get("/V")
            flags = int(field.get("/Ff", 0) or 0)
            kind = "unknown"
            if ft == "/Btn":
                if flags & 65536:
                    kind = "button"
                elif flags & 32768:
                    kind = "radio"
                else:
                    kind = "checkbox"
            elif ft == "/Tx":
                kind = "text"
            elif ft == "/Ch":
                kind = "choice"
            elif ft == "/Sig":
                kind = "signature"
            if ft and name:
                if isinstance(value, pikepdf.Array):
                    text_value = ", ".join(pdf_string(item) for item in value)
                elif value is None or kind == "signature":
                    text_value = ""
                else:
                    text_value = pdf_string(value).lstrip("/")
                entry = {
                    "name": full,
                    "type": kind,
                    "value": text_value,
                    "read_only": bool(flags & 1),
                    "required": bool(flags & 2),
                    "multiline": bool(flags & 4096),
                }
                options = button_options(field) if ft == "/Btn" else (
                    choice_options(field) if ft == "/Ch" else []
                )
                if options:
                    entry["options"] = options
                max_length = field.get("/MaxLen")
                if max_length is not None:
                    try:
                        entry["max_length"] = int(max_length)
                    except Exception:
                        pass
                default = field.get("/DV")
                if default is not None and kind != "signature":
                    entry["default"] = pdf_string(default).lstrip("/")
                out.append(entry)
            kids = field.get("/Kids")
            if kids is not None:
                collect_fields(kids, out, depth + 1, full)
        except Exception:
            continue


def page_number_map(pdf):
    mapping = {}
    for index, page in enumerate(pdf.pages, start=1):
        try:
            mapping[page.obj.objgen] = index
        except Exception:
            continue
    return mapping


def outline_destination(item, pages):
    try:
        dest = item.get("/Dest")
        if dest is None:
            action = item.get("/A")
            if action is not None:
                dest = action.get("/D")
        if isinstance(dest, pikepdf.Array) and len(dest) > 0:
            target = dest[0]
            return pages.get(target.objgen)
        if isinstance(dest, pikepdf.String):
            return None
    except Exception:
        pass
    return None


def collect_outline(outlines, pages, depth=0):
    if outlines is None or depth > 12:
        return []
    result = []
    item = outlines.get("/First")
    seen = 0
    while item is not None and seen < 500:
        try:
            entry = {
                "title": pdf_string(item.get("/Title", "Untitled")),
                "page": outline_destination(item, pages),
                "children": collect_outline(item, pages, depth + 1),
            }
            result.append(entry)
            item = item.get("/Next")
            seen += 1
        except Exception:
            break
    return result


def collect_signatures(fields, out, depth=0):
    if depth > 12:
        return
    for field in fields:
        try:
            ft = field_type(field)
            if ft == "/Sig":
                value = field.get("/V")
                if value is not None:
                    contents = value.get("/Contents")
                    byterange = value.get("/ByteRange")
                    size = 0
                    try:
                        size = len(bytes(contents)) if contents is not None else 0
                    except Exception:
                        size = 0
                    out.append(
                        {
                            "field": pdf_string(field.get("/T", "")),
                            "subfilter": pdf_string(value.get("/SubFilter", "")),
                            "has_byterange": byterange is not None,
                            "contents_bytes": size,
                            "signing_time": pdf_string(value.get("/M", "")),
                            "reason": pdf_string(value.get("/Reason", "")),
                            "location": pdf_string(value.get("/Location", "")),
                        }
                    )
            kids = field.get("/Kids")
            if kids is not None:
                collect_signatures(kids, out, depth + 1)
        except Exception:
            continue


def main():
    if len(sys.argv) != 2:
        print(json.dumps({"error": "usage"}))
        return 2
    path = sys.argv[1]
    result = {
        "encrypted": False,
        "page_count": 0,
        "pages": [],
        "metadata": {},
        "has_xmp": False,
        "attachments": [],
        "fonts": [],
        "form_fields": [],
        "signatures": [],
        "has_javascript": False,
        "annotation_count": 0,
        "annotations": [],
        "outline": [],
        "linearized": False,
        "pdf_version": "",
    }
    try:
        with pikepdf.open(path) as pdf:
            result["encrypted"] = bool(pdf.is_encrypted)
            result["page_count"] = len(pdf.pages)
            result["pdf_version"] = str(pdf.pdf_version)
            for page in pdf.pages:
                try:
                    box = page.mediabox
                    width = float(box[2]) - float(box[0])
                    height = float(box[3]) - float(box[1])
                    rotation = int(page.obj.get("/Rotate", 0)) % 360
                    result["pages"].append(
                        {
                            "width": round(width, 2),
                            "height": round(height, 2),
                            "rotation": rotation,
                        }
                    )
                except Exception:
                    result["pages"].append({"width": 0, "height": 0, "rotation": 0})
            try:
                for key, value in pdf.docinfo.items():
                    result["metadata"][str(key).lstrip("/")] = pdf_string(value)
            except Exception:
                pass
            try:
                result["has_xmp"] = "/Metadata" in pdf.Root
            except Exception:
                pass
            try:
                for attachment_name in pdf.attachments.keys():
                    result["attachments"].append(str(attachment_name))
            except Exception:
                pass
            try:
                names = pdf.Root.get("/Names")
                if names is not None and names.get("/JavaScript") is not None:
                    result["has_javascript"] = True
            except Exception:
                pass
            try:
                seen_fonts = set()
                for page in pdf.pages:
                    resources = page.obj.get("/Resources")
                    if resources is None:
                        continue
                    fonts = resources.get("/Font")
                    if fonts is None:
                        continue
                    for font in fonts.values():
                        base = str(font.get("/BaseFont", "unknown"))
                        if base in seen_fonts:
                            continue
                        seen_fonts.add(base)
                        descriptor = font.get("/FontDescriptor")
                        embedded = False
                        if descriptor is not None:
                            embedded = any(
                                key in descriptor
                                for key in ("/FontFile", "/FontFile2", "/FontFile3")
                            )
                        result["fonts"].append(
                            {
                                "base_font": base,
                                "subtype": str(font.get("/Subtype", "")),
                                "embedded": embedded,
                            }
                        )
                        if len(result["fonts"]) >= 200:
                            break
                    if len(result["fonts"]) >= 200:
                        break
            except Exception:
                pass
            try:
                if "/OpenAction" in pdf.Root or "/AA" in pdf.Root:
                    result["has_javascript"] = True
            except Exception:
                pass
            try:
                acro = pdf.Root.get("/AcroForm")
                if acro is not None and acro.get("/Fields") is not None:
                    collect_fields(acro["/Fields"], result["form_fields"])
                    collect_signatures(acro["/Fields"], result["signatures"])
            except Exception:
                pass
            try:
                count = 0
                for page_number, page in enumerate(pdf.pages, start=1):
                    annots = page.obj.get("/Annots", []) or []
                    count += len(annots)
                    for index, annot in enumerate(annots):
                        if len(result["annotations"]) >= 500:
                            break
                        try:
                            subtype = str(annot.get("/Subtype", "")).lstrip("/")
                            rect = annot.get("/Rect")
                            result["annotations"].append(
                                {
                                    "page": page_number,
                                    "index": index,
                                    "subtype": subtype,
                                    "name": pdf_string(annot.get("/NM", "")),
                                    "title": pdf_string(annot.get("/T", "")),
                                    "contents": pdf_string(annot.get("/Contents", ""))[:1000],
                                    "widget": subtype == "Widget",
                                    "rect": [round(float(value), 2) for value in rect]
                                    if rect is not None
                                    else [],
                                }
                            )
                        except Exception:
                            continue
                result["annotation_count"] = count
            except Exception:
                pass
            try:
                result["outline"] = collect_outline(
                    pdf.Root.get("/Outlines"), page_number_map(pdf)
                )
            except Exception:
                result["outline"] = []
            try:
                result["linearized"] = "/Linearized" in pdf.Root
            except Exception:
                pass
    except pikepdf.PasswordError:
        result["encrypted"] = True
        result["error"] = "password_required"
    except Exception as exc:
        result["error"] = "invalid_pdf"
        result["detail"] = str(exc)[:200]
    print(json.dumps(result, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())
