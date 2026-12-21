#!/usr/bin/env python3
"""Read PDF structure and metadata without modifying the document.

Usage: pdfinspect.py <input.pdf> [output.json]
Writes a JSON object to stdout (or output.json). Designed to run as an isolated subprocess.
"""
import json
from itertools import islice
import os
import re
import sys

import pikepdf

_TOOL_DIR = os.path.dirname(os.path.abspath(__file__))
if _TOOL_DIR not in sys.path:
    sys.path.insert(0, _TOOL_DIR)

from form_fields import CHOICE_MULTISELECT, choice_items, choice_values, field_flags, field_type, inherited
from page_geometry import effective_rotation
from safe_xml import parse_xml

MAX_FIELDS = 500
MAX_NODES = 2000
MAX_XMP_BYTES = 1_048_576
MAX_LIST_ITEMS = 200
MAX_SIG_BYTES = 512_000


def resource_scopes(pdf):
    seen_forms = set()

    def inside(resources, depth):
        if resources is None:
            return
        yield resources
        if depth >= 8:
            return
        xobjects = resources.get("/XObject")
        if not isinstance(xobjects, pikepdf.Dictionary):
            return
        for _, item in xobjects.items():
            try:
                if str(item.get("/Subtype")) != "/Form":
                    continue
                if item.is_indirect:
                    if item.objgen in seen_forms:
                        continue
                    seen_forms.add(item.objgen)
                yield from inside(item.get("/Resources"), depth + 1)
            except Exception:
                continue

    for page in pdf.pages:
        yield from inside(page.resources, 0)


def pdf_string(value, limit=4000):
    try:
        text = str(value)
    except Exception:
        return ""
    text = "".join(
        ch for ch in text if ch in "\n\r\t" or ord(ch) >= 0x20
    )
    return text[:limit]


def button_options(field):
    options = []
    kids = field.get("/Kids")
    if kids is None:
        return options
    for kid in kids:
        try:
            ap = kid.get("/AP")
            normal = ap.get("/N") if isinstance(ap, pikepdf.Dictionary) else None
            if not isinstance(normal, pikepdf.Dictionary):
                continue
            for state in normal.keys():
                name = pdf_string(state, 120).lstrip("/")
                if name and name != "Off" and name not in options:
                    options.append(name)
        except Exception:
            continue
    return options


def collect_fields(fields, out, depth=0, prefix="", visited=None, budget=None):
    if visited is None:
        visited = set()
    if budget is None:
        budget = [MAX_NODES]
    if depth > 12 or len(out) >= MAX_FIELDS or budget[0] <= 0:
        return
    for field in fields:
        if len(out) >= MAX_FIELDS or budget[0] <= 0:
            break
        try:
            objgen = getattr(field, "objgen", (0, 0))
            if objgen != (0, 0):
                if objgen in visited:
                    continue
                visited.add(objgen)
            budget[0] -= 1
            if not isinstance(field, pikepdf.Dictionary):
                continue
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
            if ft and name and not any(
                isinstance(child, pikepdf.Dictionary) and "/T" in child for child in kids or []
            ):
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
                collect_fields(kids, out, depth + 1, full, visited, budget)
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
            if isinstance(action, pikepdf.Dictionary) and str(action.get("/S", "")) == "/GoTo":
                dest = action.get("/D")
        if isinstance(dest, pikepdf.Array) and len(dest) > 0:
            target = dest[0]
            if isinstance(target, pikepdf.Object):
                return pages.get(target.objgen)
    except Exception:
        pass
    return None


def collect_outline(outlines, pages, depth=0, visited=None, budget=None):
    if visited is None:
        visited = set()
    if budget is None:
        budget = [MAX_NODES]
    if outlines is None or depth > 12 or budget[0] <= 0:
        return []
    result = []
    item = outlines.get("/First")
    seen = 0
    while item is not None and seen < 500 and budget[0] > 0:
        try:
            objgen = getattr(item, "objgen", (0, 0))
            if objgen != (0, 0):
                if objgen in visited:
                    break
                visited.add(objgen)
            budget[0] -= 1
            entry = {
                "title": pdf_string(item.get("/Title", "Untitled"), 500),
                "page": outline_destination(item, pages),
                "children": collect_outline(item, pages, depth + 1, visited, budget),
            }
            result.append(entry)
            item = item.get("/Next")
            seen += 1
        except Exception:
            break
    return result


def _inspect_cms_signature(contents_bytes, file_size, byterange):
    info = {"covers_whole_file": False}
    try:
        nums = [int(v) for v in byterange] if byterange is not None else []
        if len(nums) == 4 and nums[0] == 0 and nums[2] + nums[3] == file_size and nums[1] >= 0 and nums[2] >= nums[1]:
            info["covers_whole_file"] = True
        elif len(nums) == 4:
            info["trailing_bytes"] = max(0, file_size - (nums[2] + nums[3]))
    except Exception:
        pass
    if not contents_bytes or len(contents_bytes) > MAX_SIG_BYTES:
        return info
    try:
        from cryptography.hazmat.primitives.serialization import pkcs7
        import datetime
        trimmed = contents_bytes.rstrip(b"\x00")
        certs = pkcs7.load_der_pkcs7_certificates(trimmed)
        if certs:
            cert = certs[0]
            info["signer_subject"] = pdf_string(cert.subject.rfc4514_string(), 400)
            info["signer_issuer"] = pdf_string(cert.issuer.rfc4514_string(), 400)
            info["self_signed"] = cert.subject == cert.issuer
            now = datetime.datetime.now(datetime.timezone.utc)
            info["valid_from"] = cert.not_valid_before_utc.isoformat()
            info["valid_until"] = cert.not_valid_after_utc.isoformat()
            info["cert_expired"] = now > cert.not_valid_after_utc
            info["cert_count"] = len(certs)
    except Exception:
        pass
    return info


def collect_signatures(fields, out, file_size, depth=0, visited=None, budget=None):
    if visited is None:
        visited = set()
    if budget is None:
        budget = [MAX_NODES]
    if depth > 12 or len(out) >= 50 or budget[0] <= 0:
        return
    for field in fields:
        if len(out) >= 50 or budget[0] <= 0:
            break
        try:
            objgen = getattr(field, "objgen", (0, 0))
            if objgen != (0, 0):
                if objgen in visited:
                    continue
                visited.add(objgen)
            budget[0] -= 1
            if not isinstance(field, pikepdf.Dictionary):
                continue
            ft = field_type(field)
            if ft == "/Sig":
                value = field.get("/V")
                if isinstance(value, pikepdf.Dictionary):
                    contents = value.get("/Contents")
                    byterange = value.get("/ByteRange")
                    raw = b""
                    try:
                        if contents is not None:
                            raw = bytes(contents)
                    except Exception:
                        raw = b""
                    entry = {
                        "field": pdf_string(field.get("/T", ""), 300),
                        "subfilter": pdf_string(value.get("/SubFilter", ""), 120),
                        "has_byterange": byterange is not None,
                        "contents_bytes": len(raw),
                        "signing_time": pdf_string(value.get("/M", ""), 120),
                        "reason": pdf_string(value.get("/Reason", ""), 500),
                        "location": pdf_string(value.get("/Location", ""), 500),
                    }
                    entry.update(_inspect_cms_signature(raw, file_size, byterange))
                    out.append(entry)
            kids = field.get("/Kids")
            if kids is not None:
                collect_signatures(kids, out, file_size, depth + 1, visited, budget)
        except Exception:
            continue


def _action_has_js(action, visited, budget):
    if not isinstance(action, pikepdf.Dictionary) or budget[0] <= 0:
        return False
    objgen = getattr(action, "objgen", (0, 0))
    if objgen != (0, 0):
        if objgen in visited:
            return False
        visited.add(objgen)
    budget[0] -= 1
    if str(action.get("/S", "")) == "/JavaScript" or "/JS" in action:
        return True
    nxt = action.get("/Next")
    if isinstance(nxt, pikepdf.Dictionary):
        return _action_has_js(nxt, visited, budget)
    if isinstance(nxt, pikepdf.Array):
        return any(_action_has_js(sub, visited, budget) for sub in nxt)
    return False


def _detect_js_and_actions(pdf):
    has_js = False
    has_open = "/OpenAction" in pdf.Root
    has_aa = "/AA" in pdf.Root
    visited = set()
    budget = [500]
    try:
        names = pdf.Root.get("/Names")
        if isinstance(names, pikepdf.Dictionary) and names.get("/JavaScript") is not None:
            has_js = True
    except Exception:
        pass
    try:
        open_action = pdf.Root.get("/OpenAction")
        if isinstance(open_action, pikepdf.Dictionary) and _action_has_js(open_action, visited, budget):
            has_js = True
    except Exception:
        pass
    try:
        aa = pdf.Root.get("/AA")
        if isinstance(aa, pikepdf.Dictionary):
            for val in aa.values():
                if _action_has_js(val, visited, budget):
                    has_js = True
                    break
    except Exception:
        pass
    try:
        for page in pdf.pages:
            if budget[0] <= 0:
                break
            page_aa = page.obj.get("/AA")
            if isinstance(page_aa, pikepdf.Dictionary):
                has_aa = True
                for val in page_aa.values():
                    if _action_has_js(val, visited, budget):
                        has_js = True
                        break
            for annot in page.obj.get("/Annots") or []:
                if budget[0] <= 0:
                    break
                if _action_has_js(annot.get("/A"), visited, budget):
                    has_js = True
                a_aa = annot.get("/AA")
                if isinstance(a_aa, pikepdf.Dictionary):
                    has_aa = True
                    for val in a_aa.values():
                        if _action_has_js(val, visited, budget):
                            has_js = True
                            break
    except Exception:
        pass
    has_xfa = False
    try:
        acro = pdf.Root.get("/AcroForm")
        if isinstance(acro, pikepdf.Dictionary) and "/XFA" in acro:
            has_xfa = True
    except Exception:
        pass
    return has_js, has_open, has_aa, has_xfa


def _compute_space_breakdown(pdf):
    breakdown = {"images": 0, "fonts": 0, "attachments": 0, "metadata": 0, "streams": 0}
    seen = set()
    try:
        if "/Metadata" in pdf.Root:
            meta = pdf.Root["/Metadata"]
            breakdown["metadata"] += memoryview(meta.get_raw_stream_buffer()).nbytes
            if meta.is_indirect:
                seen.add(meta.objgen)
    except Exception:
        pass
    try:
        for _, att in pdf.attachments.items():
            ef = att.obj.get("/EF")
            if isinstance(ef, pikepdf.Dictionary):
                for key in ("/UF", "/F"):
                    stream = ef.get(key)
                    if stream is not None and (not stream.is_indirect or stream.objgen not in seen):
                        try:
                            breakdown["attachments"] += memoryview(stream.get_raw_stream_buffer()).nbytes
                            if stream.is_indirect:
                                seen.add(stream.objgen)
                        except Exception:
                            pass
    except Exception:
        pass
    count = 0
    for obj in pdf.objects:
        count += 1
        if count > 5000:
            break
        try:
            if not isinstance(obj, pikepdf.Stream):
                continue
            if obj.is_indirect and obj.objgen in seen:
                continue
            size = memoryview(obj.get_raw_stream_buffer()).nbytes
            subtype = str(obj.get("/Subtype", ""))
            if subtype == "/Image":
                breakdown["images"] += size
            elif any(k in obj for k in ("/Length1", "/Length2", "/Length3")) or subtype in ("/Type1C", "/CIDFontType0C", "/OpenType"):
                breakdown["fonts"] += size
            elif str(obj.get("/Type", "")) == "/Metadata":
                breakdown["metadata"] += size
            else:
                breakdown["streams"] += size
            if obj.is_indirect:
                seen.add(obj.objgen)
        except Exception:
            continue
    return breakdown


def _safe_color_hex(annot):
    components = list(annot.get("/C", []))
    if len(components) == 3:
        vals = [round(255 * max(0.0, min(1.0, float(v)))) for v in components]
        return "#" + "".join(f"{v:02x}" for v in vals)
    if len(components) == 1:
        g = round(255 * max(0.0, min(1.0, float(components[0]))))
        return f"#{g:02x}{g:02x}{g:02x}"
    return None


def main():
    if len(sys.argv) not in (2, 3):
        print(json.dumps({"error": "usage"}))
        return 2
    path = sys.argv[1]
    import os
    file_size = os.path.getsize(path) if os.path.exists(path) else 0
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
        "has_open_action": False,
        "has_additional_actions": False,
        "has_xfa": False,
        "links": [],
        "space_breakdown": {},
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
            result["pdf_version"] = pdf_string(pdf.pdf_version, 20)
            for page in pdf.pages:
                try:
                    box = page.mediabox
                    width = abs(float(box[2]) - float(box[0]))
                    height = abs(float(box[3]) - float(box[1]))
                    try:
                        rotation = effective_rotation(page)
                    except Exception:
                        rotation = 0
                    boxes = {}
                    for name in ("MediaBox", "CropBox", "BleedBox", "TrimBox", "ArtBox"):
                        try:
                            value = getattr(page, name.lower(), None) if name in ("MediaBox", "CropBox") else page.obj.get("/" + name)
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
                for key, value in list(pdf.docinfo.items())[:100]:
                    result["metadata"][pdf_string(str(key).lstrip("/"), 120)] = pdf_string(value)
            except Exception:
                pass
            try:
                result["has_xmp"] = "/Metadata" in pdf.Root
            except Exception:
                pass
            try:
                for attachment_name in islice(pdf.attachments.keys(), MAX_LIST_ITEMS):
                    result["attachments"].append(pdf_string(attachment_name, 300))
            except Exception:
                pass
            has_js, has_open, has_aa, has_xfa = _detect_js_and_actions(pdf)
            result["has_javascript"] = has_js
            result["has_open_action"] = has_open
            result["has_additional_actions"] = has_aa
            result["has_xfa"] = has_xfa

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
                    if not isinstance(fonts, pikepdf.Dictionary):
                        continue
                    for _, font in fonts.items():
                        base = pdf_string(font.get("/BaseFont", "unknown"), 200)
                        if base in seen_fonts:
                            continue
                        seen_fonts.add(base)
                        descriptor = font.get("/FontDescriptor")
                        descendants = font.get("/DescendantFonts")
                        if descriptor is None and descendants:
                            descriptor = descendants[0].get("/FontDescriptor")
                        embedded = False
                        if isinstance(descriptor, pikepdf.Dictionary):
                            embedded = any(
                                key in descriptor
                                for key in ("/FontFile", "/FontFile2", "/FontFile3")
                            )
                        result["fonts"].append(
                            {
                                "base_font": base,
                                "subtype": pdf_string(font.get("/Subtype", ""), 80),
                                "embedded": embedded,
                            }
                        )
                        if len(result["fonts"]) >= MAX_LIST_ITEMS:
                            break
                    if len(result["fonts"]) >= MAX_LIST_ITEMS:
                        break
            except Exception:
                pass
            try:
                images = 0
                max_pixels = 0
                spaces = set()
                for resources in scopes:
                    colors = resources.get("/ColorSpace")
                    if isinstance(colors, pikepdf.Dictionary):
                        for _, value in colors.items():
                            try:
                                if isinstance(value, pikepdf.Array) and len(value) > 0:
                                    spaces.add(pdf_string(value[0], 80))
                                else:
                                    spaces.add(pdf_string(value, 80))
                            except Exception:
                                continue
                    xobjects = resources.get("/XObject")
                    if isinstance(xobjects, pikepdf.Dictionary):
                        for _, value in xobjects.items():
                            try:
                                if str(value.get("/Subtype")) != "/Image":
                                    continue
                                images += 1
                                pixels = int(value.get("/Width", 0)) * int(value.get("/Height", 0))
                                max_pixels = max(max_pixels, pixels)
                                space = value.get("/ColorSpace")
                                if space is not None:
                                    if isinstance(space, pikepdf.Array) and len(space) > 0:
                                        spaces.add(pdf_string(space[0], 80))
                                    else:
                                        spaces.add(pdf_string(space, 80))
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
                    for intent in islice(intents, 50):
                        try:
                            profile = intent.get("/OutputConditionIdentifier")
                            if profile is not None:
                                result["icc_profiles"].append(pdf_string(profile, 200))
                        except Exception:
                            continue
            except Exception:
                pass
            try:
                transparent = False
                for page in pdf.pages:
                    group = page.obj.get("/Group")
                    if isinstance(group, pikepdf.Dictionary) and str(group.get("/S")) == "/Transparency":
                        transparent = True
                        break
                    resources = page.obj.get("/Resources")
                    states = resources.get("/ExtGState") if isinstance(resources, pikepdf.Dictionary) else None
                    if isinstance(states, pikepdf.Dictionary):
                        for _, state in states.items():
                            try:
                                bm = state.get("/BM")
                                if (
                                    float(state.get("/ca", 1)) < 1
                                    or float(state.get("/CA", 1)) < 1
                                    or "/SMask" in state
                                    or (bm is not None and str(bm) != "/Normal")
                                ):
                                    transparent = True
                                    break
                            except Exception:
                                continue
                    if transparent:
                        break
                result["transparency"] = transparent
            except Exception:
                pass
            try:
                ocp = pdf.Root.get("/OCProperties")
                if isinstance(ocp, pikepdf.Dictionary) and ocp.get("/OCGs") is not None:
                    for group in islice(ocp["/OCGs"], MAX_LIST_ITEMS):
                        name = group.get("/Name")
                        if name is not None:
                            result["layers"].append(pdf_string(name, 200))
            except Exception:
                pass
            try:
                metadata = pdf.Root.get("/Metadata")
                if metadata is not None:
                    raw = metadata.get_raw_stream_buffer()
                    if memoryview(raw).nbytes <= MAX_XMP_BYTES:
                        xmp_bytes = metadata.read_bytes()[:MAX_XMP_BYTES]
                        xmp = xmp_bytes.decode("utf-8", "replace")
                        if not re.search(r"<!DOCTYPE|<!ENTITY", xmp, re.IGNORECASE):
                            root = parse_xml(xmp_bytes, max_bytes=MAX_XMP_BYTES)
                            part = None
                            conformance = None
                            has_pdfx = False
                            for elem in root.iter():
                                tag = elem.tag.split("}")[-1]
                                if tag == "part" and "pdfaid" in elem.tag:
                                    part = (elem.text or "").strip()
                                elif tag == "conformance" and "pdfaid" in elem.tag:
                                    conformance = (elem.text or "").strip()
                                elif tag == "GTS_PDFXVersion":
                                    has_pdfx = True
                                for attr, val in elem.attrib.items():
                                    a_name = attr.split("}")[-1]
                                    if a_name == "part" and "pdfaid" in attr:
                                        part = val.strip()
                                    elif a_name == "conformance" and "pdfaid" in attr:
                                        conformance = val.strip()
                                    elif a_name == "GTS_PDFXVersion":
                                        has_pdfx = True
                            if part or conformance:
                                result["declared_pdfa"].append(
                                    f"PDF/A-{pdf_string(part or '?', 10)}{pdf_string((conformance or '').lower(), 10)}"
                                )
                            if has_pdfx:
                                result["declared_pdfx"].append("PDF/X declared in XMP metadata")
            except Exception:
                pass
            try:
                acro = pdf.Root.get("/AcroForm")
                if isinstance(acro, pikepdf.Dictionary) and acro.get("/Fields") is not None:
                    collect_fields(acro["/Fields"], result["form_fields"])
                    collect_signatures(acro["/Fields"], result["signatures"], file_size)
            except Exception:
                pass
            try:
                count = 0
                for page_number, page in enumerate(pdf.pages, start=1):
                    annots = page.obj.get("/Annots", []) or []
                    count += len(annots)
                    for index, annot in enumerate(annots):
                        try:
                            subtype = pdf_string(str(annot.get("/Subtype", "")).lstrip("/"), 60)
                            if subtype == "Link" and len(result["links"]) < MAX_LIST_ITEMS:
                                action = annot.get("/A")
                                if isinstance(action, pikepdf.Dictionary):
                                    act_type = str(action.get("/S", "")).lstrip("/")
                                    target = ""
                                    if act_type == "URI":
                                        target = pdf_string(action.get("/URI", ""), 1000)
                                    elif act_type in ("GoToR", "Launch"):
                                        target = pdf_string(action.get("/F", ""), 500)
                                    elif act_type == "JavaScript":
                                        target = "[javascript]"
                                    if target:
                                        low = target.lower()
                                        suspicious = (
                                            act_type in ("JavaScript", "Launch")
                                            or low.startswith(("javascript:", "file:", "data:", "vbscript:"))
                                        )
                                        result["links"].append(
                                            {
                                                "page": page_number,
                                                "kind": pdf_string(act_type, 40),
                                                "target": target,
                                                "suspicious": suspicious,
                                            }
                                        )
                            if len(result["annotations"]) >= 500:
                                continue
                            rect = annot.get("/Rect")
                            result["annotations"].append(
                                {
                                    "page": page_number,
                                    "index": index,
                                    "subtype": subtype,
                                    "name": pdf_string(annot.get("/NM", "")),
                                    "title": pdf_string(annot.get("/T", "")),
                                    "contents": pdf_string(annot.get("/Contents", ""))[:4000],
                                    "widget": subtype == "Widget",
                                    "color": _safe_color_hex(annot),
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
                result["linearized"] = bool(pdf.is_linearized)
            except Exception:
                pass
            try:
                result["space_breakdown"] = _compute_space_breakdown(pdf)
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
