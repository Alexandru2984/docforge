#!/usr/bin/env python3
"""Read PDF structure and metadata without modifying the document.

Usage: pdfinspect.py <input.pdf>
Writes a JSON object to stdout. Designed to run as an isolated subprocess.
"""
import json
from itertools import islice
import sys

import pikepdf

from form_fields import CHOICE_MULTISELECT, choice_items, choice_values, field_flags, field_type, inherited

MAX_FIELDS = 500


def resource_scopes(pdf):
    seen_forms = set()

    def inside(resources, depth):
        if resources is None:
            return
        yield resources
        if depth >= 8:
            return
        for _, item in (resources.get("/XObject") or {}).items():
            if str(item.get("/Subtype")) != "/Form":
                continue
            if item.is_indirect:
                if item.objgen in seen_forms:
                    continue
                seen_forms.add(item.objgen)
            yield from inside(item.get("/Resources"), depth + 1)

    for page in pdf.pages:
        yield from inside(page.resources, 0)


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


def collect_fields(fields, out, depth=0, prefix=""):
    if depth > 12 or len(out) >= MAX_FIELDS:
        return
    for field in fields:
        try:
            name = pdf_string(field.get("/T", ""))
            full = (prefix + "." + name) if prefix and name else (name or prefix)
            ft = field_type(field)
            value = inherited(field, "/V")
            flags = field_flags(field)
            kids = field.get("/Kids")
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
            if ft and name and not any("/T" in child for child in kids or []):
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
                options = button_options(field) if ft == "/Btn" else []
                if ft == "/Ch":
                    choices = choice_items(field)
                    options = [pdf_string(label) for _, label in choices[:500]]
                    entry["choices"] = [{"value": pdf_string(key), "label": pdf_string(label)}
                                        for key, label in choices[:500]]
                    entry["selected_values"] = [pdf_string(item) for item in choice_values(field)]
                    entry["multi_select"] = bool(flags & CHOICE_MULTISELECT)
                if options:
                    entry["options"] = options
                max_length = inherited(field, "/MaxLen")
                if max_length is not None:
                    try:
                        entry["max_length"] = int(max_length)
                    except Exception:
                        pass
                default = inherited(field, "/DV")
                if default is not None and kind != "signature":
                    entry["default"] = pdf_string(default).lstrip("/")
                out.append(entry)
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
    if len(sys.argv) not in (2, 3):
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
        "images": 0,
        "max_image_pixels": 0,
        "color_spaces": [],
        "icc_profiles": [],
        "transparency": False,
        "layers": [],
        "declared_pdfa": [],
        "declared_pdfx": [],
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
                    boxes = {}
                    for name in ("MediaBox", "CropBox", "BleedBox", "TrimBox", "ArtBox"):
                        try:
                            value = page.obj.get("/" + name)
                            if value is not None:
                                boxes[name] = [round(float(item), 2) for item in value]
                        except Exception:
                            continue
                    result["pages"].append(
                        {
                            "width": round(width, 2),
                            "height": round(height, 2),
                            "rotation": rotation,
                            "boxes": boxes,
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
                for attachment_name, attachment in pdf.attachments.items():
                    item = {"name": str(attachment_name), "size": 0,
                            "mime": "", "description": ""}
                    try:
                        item["size"] = len(attachment.get_file().read_bytes())
                    except Exception:
                        pass
                    try:
                        item["mime"] = str(attachment.get("/F", "") or "")
                    except Exception:
                        pass
                    try:
                        item["description"] = str(attachment.get("/Desc", "") or "")
                    except Exception:
                        pass
                    result["attachments"].append(item)
            except Exception:
                pass
            try:
                names = pdf.Root.get("/Names")
                if names is not None and names.get("/JavaScript") is not None:
                    result["has_javascript"] = True
            except Exception:
                pass
            scopes = []
            try:
                for resources in islice(resource_scopes(pdf), 10000):
                    scopes.append(resources)
            except Exception:
                pass
            try:
                seen_fonts = set()
                for resources in scopes:
                    fonts = resources.get("/Font")
                    if fonts is None:
                        continue
                    for _, font in fonts.items():
                        base = str(font.get("/BaseFont", "unknown"))
                        if base in seen_fonts:
                            continue
                        seen_fonts.add(base)
                        descriptor = font.get("/FontDescriptor")
                        descendants = font.get("/DescendantFonts")
                        if descriptor is None and descendants:
                            descriptor = descendants[0].get("/FontDescriptor")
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
                images = 0
                max_pixels = 0
                spaces = set()
                for resources in scopes:
                    colors = resources.get("/ColorSpace")
                    if colors is not None:
                        for name, value in colors.items():
                            try:
                                if isinstance(value, pikepdf.Array) and len(value) > 0:
                                    spaces.add(str(value[0]))
                                else:
                                    spaces.add(str(value))
                            except Exception:
                                continue
                    xobjects = resources.get("/XObject")
                    if xobjects is not None:
                        for name, value in xobjects.items():
                            try:
                                if str(value.get("/Subtype")) != "/Image":
                                    continue
                                images += 1
                                pixels = int(value.get("/Width", 0)) * int(value.get("/Height", 0))
                                max_pixels = max(max_pixels, pixels)
                                space = value.get("/ColorSpace")
                                if space is not None:
                                    if isinstance(space, pikepdf.Array) and len(space) > 0:
                                        spaces.add(str(space[0]))
                                    else:
                                        spaces.add(str(space))
                            except Exception:
                                continue
                result["images"] = images
                result["max_image_pixels"] = max_pixels
                result["color_spaces"] = sorted(spaces)[:50]
            except Exception:
                pass
            try:
                intents = pdf.Root.get("/OutputIntents")
                if intents is not None:
                    for intent in intents:
                        try:
                            profile = intent.get("/OutputConditionIdentifier")
                            if profile is not None:
                                result["icc_profiles"].append(str(profile))
                        except Exception:
                            continue
            except Exception:
                pass
            try:
                for page in pdf.pages:
                    group = page.obj.get("/Group")
                    if group is not None and str(group.get("/S")) == "/Transparency":
                        result["transparency"] = True
                        break
                    resources = page.obj.get("/Resources")
                    states = resources.get("/ExtGState") if resources is not None else None
                    if states is not None:
                        for _, state in states.items():
                            try:
                                if float(state.get("/ca", 1)) < 1 or float(state.get("/CA", 1)) < 1:
                                    result["transparency"] = True
                                    break
                            except Exception:
                                continue
            except Exception:
                pass
            try:
                ocp = pdf.Root.get("/OCProperties")
                if ocp is not None and ocp.get("/OCGs") is not None:
                    for group in ocp["/OCGs"]:
                        name = group.get("/Name")
                        if name is not None:
                            result["layers"].append(pdf_string(name))
            except Exception:
                pass
            try:
                metadata = pdf.Root.get("/Metadata")
                if metadata is not None:
                    xmp = metadata.read_bytes().decode("utf-8", "replace")
                    import re
                    part = re.search(r"pdfaid:part[^>]*>([0-9]+)<", xmp)
                    conformance = re.search(r"pdfaid:conformance[^>]*>([A-Za-z0-9]+)<", xmp)
                    if part or conformance:
                        result["declared_pdfa"].append(
                            "PDF/A-" + (part.group(1) if part else "?") +
                            (conformance.group(1).lower() if conformance else "")
                        )
                    if "pdfxid:GTS_PDFXVersion" in xmp or "pdfx:GTS_PDFXVersion" in xmp:
                        result["declared_pdfx"].append("PDF/X declared in XMP metadata")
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
                            components = list(annot.get("/C", []))
                            color = (
                                "#" + "".join(f"{round(255 * max(0, min(1, float(v)))):02x}"
                                               for v in components)
                                if len(components) == 3 else None
                            )
                            result["annotations"].append(
                                {
                                    "page": page_number,
                                    "index": index,
                                    "subtype": subtype,
                                    "name": pdf_string(annot.get("/NM", "")),
                                    "title": pdf_string(annot.get("/T", "")),
                                    "contents": pdf_string(annot.get("/Contents", ""))[:4000],
                                    "widget": subtype == "Widget",
                                    "color": color,
                                    "opacity": float(annot.get("/CA", 1)),
                                    "border_width": float(annot.get("/BS", {}).get("/W", 2)),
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
    if len(sys.argv) > 2:
        with open(sys.argv[2], "w", encoding="utf-8") as handle:
            json.dump(result, handle, ensure_ascii=False)
    else:
        print(json.dumps(result, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())
