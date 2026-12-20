#!/usr/bin/env python3
"""Metadata, sanitization, encryption and form operations.

Subcommands read a JSON object from stdin and write a JSON result to stdout.
Passwords are only accepted through stdin, never through argv.
"""
import io
import json
import os
import re
import secrets
import sys

import pikepdf
from reportlab.lib.utils import simpleSplit
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas

from form_fields import (
    CHOICE_COMBO, CHOICE_EDIT, CHOICE_MULTISELECT, choice_items, choice_values,
    field_flags, field_type, inherited,
)

FONT_NAME = "DocForgeSans"
FONT_PATH = os.environ.get(
    "DOCFORGE_FORM_FONT", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
)
_FONT_REGISTERED = False

METADATA_KEYS = {
    "title": "/Title",
    "author": "/Author",
    "subject": "/Subject",
    "keywords": "/Keywords",
    "creator": "/Creator",
    "producer": "/Producer",
}


def open_pdf(path, password=None):
    if password:
        return pikepdf.open(path, password=password)
    return pikepdf.open(path)


def pdf_date(value):
    text = str(value or "").strip()
    if not text:
        return None
    if re.fullmatch(r"D:\d{4}(?:\d{2}(?:\d{2}(?:\d{2}(?:\d{2}(?:\d{2}(?:Z|[+-]\d{2}'\d{2}'?)?)?)?)?)?)?", text):
        return text
    digits = "".join(ch for ch in text if ch.isdigit())
    if len(digits) >= 14:
        return "D:" + digits[:14] + "Z"
    return None


def strict_bool(value, fallback):
    if value is None:
        return fallback
    if isinstance(value, bool):
        return value
    if isinstance(value, str):
        lowered = value.strip().lower()
        if lowered in ("true", "1", "yes"):
            return True
        if lowered in ("false", "0", "no"):
            return False
    raise ValueError("expected boolean parameter")


def save(pdf, output):
    pdf.save(
        output,
        object_stream_mode=pikepdf.ObjectStreamMode.generate,
        compress_streams=True,
    )


def metadata_set(payload):
    with open_pdf(payload["input"]) as pdf:
        metadata = payload.get("metadata") or {}
        for key, pdf_key in METADATA_KEYS.items():
            if key in metadata:
                value = str(metadata[key] or "").strip()
                if value:
                    pdf.docinfo[pdf_key] = value
                elif pdf_key in pdf.docinfo:
                    del pdf.docinfo[pdf_key]
        for key, pdf_key in (("creation_date", "/CreationDate"),
                             ("mod_date", "/ModDate")):
            if key in metadata:
                value = pdf_date(metadata[key])
                if value:
                    pdf.docinfo[pdf_key] = value
        # XMP can retain the old values, so it is removed when metadata is
        # explicitly edited. This is documented behaviour, not a silent change.
        if "/Metadata" in pdf.Root:
            del pdf.Root["/Metadata"]
        save(pdf, payload["output"])
    return {"ok": True}


def strip_metadata(pdf):
    if "/Info" in pdf.trailer:
        del pdf.trailer["/Info"]
    for location in [pdf.Root, *(page.obj for page in pdf.pages)]:
        for key in ("/Metadata", "/PieceInfo"):
            if key in location:
                del location[key]


def metadata_strip(payload):
    with open_pdf(payload["input"]) as pdf:
        strip_metadata(pdf)
        save(pdf, payload["output"])
    return {"ok": True}


def _strip_dangerous_actions(obj):
    if not isinstance(obj, pikepdf.Dictionary):
        return
    for key in ("/AA", "/OpenAction"):
        if key in obj:
            del obj[key]
    action = obj.get("/A")
    if isinstance(action, pikepdf.Dictionary):
        kind = str(action.get("/S", ""))
        if kind in ("/JavaScript", "/Launch", "/ImportData", "/SubmitForm", "/GoToR", "/GoToE"):
            del obj["/A"]


def sanitize(payload):
    with open_pdf(payload["input"]) as pdf:
        strip_metadata(pdf)
        for key in (
            "/OpenAction", "/AA", "/AF", "/Names", "/Perms", "/Outlines",
            "/OCProperties", "/StructTreeRoot", "/Dests", "/Threads",
            "/PageLabels", "/Collection", "/URI",
        ):
            if key in pdf.Root:
                del pdf.Root[key]
        remove_forms = strict_bool(payload.get("remove_forms"), True)
        remove_annotations = strict_bool(payload.get("remove_annotations"), False)
        if remove_forms and "/AcroForm" in pdf.Root:
            del pdf.Root["/AcroForm"]
        for page in pdf.pages:
            for key in ("/AA", "/Thumb"):
                if key in page.obj:
                    del page.obj[key]
            annots = page.obj.get("/Annots")
            if annots is None:
                continue
            kept = []
            for item in annots:
                try:
                    subtype = str(item.get("/Subtype", ""))
                except Exception:
                    continue
                if subtype == "/FileAttachment":
                    continue
                if subtype == "/Widget":
                    if remove_forms:
                        continue
                elif remove_annotations:
                    continue
                _strip_dangerous_actions(item)
                kept.append(item)
            if kept:
                page.obj["/Annots"] = pikepdf.Array(kept)
            else:
                del page.obj["/Annots"]
        save(pdf, payload["output"])
    return {"ok": True}


def encrypt(payload):
    user = str(payload.get("user_password") or "")
    owner = str(payload.get("owner_password") or "")
    if not user:
        raise ValueError("user password required")
    if not owner:
        owner = secrets.token_urlsafe(24)
    permissions = pikepdf.Permissions(
        accessibility=True,
        extract=strict_bool(payload.get("allow_copy"), False),
        modify_annotation=False,
        modify_assembly=False,
        modify_form=False,
        modify_other=False,
        print_lowres=strict_bool(payload.get("allow_print"), True),
        print_highres=strict_bool(payload.get("allow_print"), True),
    )
    encrypt_metadata = strict_bool(payload.get("encrypt_metadata"), True)
    with open_pdf(payload["input"]) as pdf:
        pdf.save(
            payload["output"],
            encryption=pikepdf.Encryption(
                owner=owner,
                user=user,
                R=6,
                allow=permissions,
                aes=True,
                metadata=encrypt_metadata,
            ),
            object_stream_mode=pikepdf.ObjectStreamMode.generate,
            compress_streams=True,
        )
    return {"ok": True, "algorithm": "AES-256", "metadata_encrypted": encrypt_metadata}


def decrypt(payload):
    password = str(payload.get("password") or "")
    if not password:
        raise ValueError("password required")
    with pikepdf.open(payload["input"], password=password) as pdf:
        if "/Encrypt" in pdf.trailer:
            del pdf.trailer["/Encrypt"]
        save(pdf, payload["output"])
    return {"ok": True}


def walk_fields(fields, prefix="", depth=0):
    if depth > 12:
        return
    for field in fields:
        try:
            name = str(field.get("/T", ""))
            full = (prefix + "." + name) if prefix and name else (name or prefix)
            if name:
                yield full, field
            kids = field.get("/Kids")
            if kids is not None:
                yield from walk_fields(kids, full, depth + 1)
        except Exception:
            continue


def _allowed_button_states(field):
    states = set()
    candidates = [field]
    kids = field.get("/Kids")
    if kids is not None:
        candidates.extend(kids)
    for item in candidates:
        try:
            ap = item.get("/AP")
            normal = ap.get("/N") if isinstance(ap, pikepdf.Dictionary) else None
            if isinstance(normal, pikepdf.Dictionary):
                for state in normal.keys():
                    name = str(state).lstrip("/")
                    if name and name != "Off":
                        states.add(name)
        except Exception:
            continue
    return states


def apply_value(field, kind, flags, value):
    if kind == "signature" or (kind == "button" and flags & 65536):
        return False
    if flags & 1:
        raise ValueError(f"field is read-only: {str(field.get('/T', ''))}")
    if kind == "checkbox" or (kind == "radio" and flags & 32768):
        text = str(value or "").strip()
        accepted = {"", "off", "false", "0", "no", "/off"}
        if isinstance(value, bool):
            text = "yes" if value else "off"
        if text.lower() in accepted:
            field["/V"] = pikepdf.Name("/Off")
        else:
            candidate = text.lstrip("/")
            if not re.fullmatch(r"[A-Za-z0-9_.:+\-]{1,64}", candidate):
                raise ValueError("invalid checkbox/radio state name")
            allowed = _allowed_button_states(field)
            if allowed and candidate not in allowed:
                if kind == "checkbox" and candidate.lower() in ("yes", "true", "1", "on"):
                    candidate = sorted(allowed)[0]
                else:
                    raise ValueError(f"invalid state '{candidate}' for {str(field.get('/T', ''))}")
            field["/V"] = pikepdf.Name("/" + candidate)
        return True
    if kind == "choice":
        multiple = bool(flags & CHOICE_MULTISELECT)
        if value is None:
            value = ""
        if not isinstance(value, (str, list)) or (isinstance(value, list) and not multiple):
            raise ValueError("choice values must be text or a supported list of options")
        requested = value if isinstance(value, list) else ([value] if value else [])
        if any(not isinstance(item, str) for item in requested):
            raise ValueError("choice values must be text")
        options = choice_items(field)
        exports = {key: i for i, (key, _) in enumerate(options)}
        indices = set()
        for item in requested:
            if item in exports:
                indices.add(exports[item])
                continue
            labels = [i for i, (_, label) in enumerate(options) if label == item]
            if len(labels) == 1:
                indices.add(labels[0])
            elif not multiple and (not options or
                                   (flags & CHOICE_COMBO and flags & CHOICE_EDIT)):
                field["/V"] = pikepdf.String(item)
                if "/I" in field:
                    del field["/I"]
                return True
            else:
                raise ValueError(
                    f"value is not a valid option for {str(field.get('/T', ''))}: {item}"
                )
        selected = sorted(indices)
        if multiple:
            field["/V"] = pikepdf.Array([pikepdf.String(options[i][0]) for i in selected])
            field["/I"] = pikepdf.Array(selected)
        else:
            field["/V"] = pikepdf.String(options[selected[0]][0] if selected else "")
            if "/I" in field:
                del field["/I"]
        if not flags & CHOICE_COMBO:
            field["/TI"] = selected[0] if selected else 0
        return True
    text = str(value if value is not None else "")
    max_length = inherited(field, "/MaxLen")
    if max_length is not None:
        try:
            limit = int(max_length)
        except Exception:
            limit = None
        if limit is not None and limit > 0 and len(text) > limit:
            raise ValueError(
                f"value exceeds maximum length for {str(field.get('/T', ''))}"
            )
    field["/V"] = pikepdf.String(text)
    return True


def ensure_form_font():
    global _FONT_REGISTERED
    if not _FONT_REGISTERED:
        pdfmetrics.registerFont(TTFont(FONT_NAME, FONT_PATH))
        _FONT_REGISTERED = True


def field_font_size(field, acro):
    obj = field
    for _ in range(8):
        da = obj.get("/DA") if obj is not None else None
        if da:
            match = re.search(r"([0-9]+(?:\.[0-9]+)?)\s+Tf", str(da))
            if match:
                return max(4.0, min(72.0, float(match.group(1))))
        obj = obj.get("/Parent")
        if obj is None:
            break
    da = acro.get("/DA")
    if da:
        match = re.search(r"([0-9]+(?:\.[0-9]+)?)\s+Tf", str(da))
        if match:
            return max(4.0, min(72.0, float(match.group(1))))
    return 10.0


def widget_boxes(field):
    kids = field.get("/Kids")
    boxes = []
    if str(field.get("/Subtype", "")) == "/Widget" and field.get("/Rect") is not None:
        boxes.append(field)
    if kids is not None:
        for kid in kids:
            if str(kid.get("/Subtype", "")) == "/Widget" and kid.get("/Rect") is not None:
                boxes.append(kid)
    return boxes


def _shared_font_resources(pdf, font_cache):
    if "resources" in font_cache:
        return font_cache["resources"]
    ensure_form_font()
    buffer = io.BytesIO()
    drawing = canvas.Canvas(buffer, pagesize=(10, 10), pageCompression=1)
    drawing.setFont(FONT_NAME, 10)
    # Include Romanian diacritics so the embedded subset stays reusable.
    drawing.drawString(0, 0, "AaĂăÂâÎîȘșȚț✓0123456789")
    drawing.showPage()
    drawing.save()
    buffer.seek(0)
    with pikepdf.open(buffer) as font_pdf:
        src_res = font_pdf.pages[0].obj.Resources
        font_cache["resources"] = pdf.copy_foreign(font_pdf.make_indirect(src_res))
    return font_cache["resources"]


def make_appearance(pdf, width, height, text, size, multiline, alignment,
                    checkbox=False, checked=False, radio=False, list_rows=None,
                    font_cache=None):
    ensure_form_font()
    width = max(4.0, abs(float(width)))
    height = max(4.0, abs(float(height)))
    buffer = io.BytesIO()
    drawing = canvas.Canvas(
        buffer, pagesize=(width, height), pageCompression=1
    )
    drawing.setFillColorRGB(1, 1, 1)
    drawing.rect(0, 0, width, height, fill=1, stroke=0)
    drawing.setStrokeColorRGB(0.55, 0.55, 0.55)
    drawing.setLineWidth(0.6)
    drawing.rect(0.3, 0.3, max(0.1, width - 0.6), max(0.1, height - 0.6),
                 fill=0, stroke=1)
    drawing.setFillColorRGB(0, 0, 0)
    if checkbox:
        if checked:
            drawing.setFont(FONT_NAME, min(size, height * 0.8))
            drawing.drawCentredString(width / 2, height / 2 - size * 0.35, "✓")
    elif radio:
        drawing.setLineWidth(1)
        drawing.circle(width / 2, height / 2, min(width, height) * 0.3, fill=0)
        if checked:
            drawing.circle(width / 2, height / 2, min(width, height) * 0.15, fill=1)
    elif list_rows is not None:
        step = size * 1.2
        drawing.setFont(FONT_NAME, size)
        for row, (label, selected) in enumerate(list_rows[:max(1, int((height - 2) / step))]):
            top = height - 1 - row * step
            if selected:
                drawing.setFillColorRGB(0.13, 0.34, 0.6)
                drawing.rect(1, top - step, width - 2, step, fill=1, stroke=0)
                drawing.setFillColorRGB(1, 1, 1)
            else:
                drawing.setFillColorRGB(0, 0, 0)
            drawing.drawString(4, top - size, label)
    else:
        drawing.setFont(FONT_NAME, size)
        usable = max(1.0, width - 8)
        bounded_text = text[:10000]
        lines = (
            simpleSplit(bounded_text, FONT_NAME, size, usable)
            if multiline
            else [bounded_text]
        )
        max_lines = max(1, int((height - 8) // max(1.0, size * 1.2)) + 1)
        lines = lines[:max_lines]
        y = height - 4 - size
        for line in lines:
            if alignment == 1:
                drawing.drawCentredString(width / 2, y, line)
            elif alignment == 2:
                drawing.drawRightString(width - 4, y, line)
            else:
                drawing.drawString(4, y, line)
            y -= size * 1.2
    drawing.showPage()
    drawing.save()
    buffer.seek(0)
    appearance = pikepdf.open(buffer)
    try:
        source = appearance.pages[0]
        content = source.obj.Contents.read_bytes()
        # Keep per-appearance resources when using new glyphs so ReportLab subset
        # mappings always match, while reusing the font cache when possible.
        resources = pdf.copy_foreign(appearance.make_indirect(source.obj.Resources))
    finally:
        appearance.close()
    stream = pdf.make_stream(content)
    stream["/Type"] = pikepdf.Name("/XObject")
    stream["/Subtype"] = pikepdf.Name("/Form")
    stream["/FormType"] = 1
    stream["/BBox"] = [0, 0, width, height]
    stream["/Resources"] = resources
    return stream


def iter_fields(fields, prefix="", depth=0):
    if depth > 12:
        return
    for field in fields:
        try:
            name = str(field.get("/T", ""))
            full = (prefix + "." + name) if prefix and name else (name or prefix)
            if name and not any("/T" in child for child in field.get("/Kids", []) or []):
                yield full, field, widget_boxes(field)
            kids = field.get("/Kids")
            if kids is not None:
                yield from iter_fields(kids, full, depth + 1)
        except Exception:
            continue


def generate_form_appearances(pdf):
    acro = pdf.Root.get("/AcroForm")
    if acro is None:
        raise ValueError("document has no form fields")
    count = 0
    seen = set()
    for full, field, boxes in iter_fields(acro.get("/Fields", [])):
        if not boxes:
            continue
        ft = field_type(field)
        flags = field_flags(field)
        if ft == "/Sig" or (ft == "/Btn" and flags & 65536):
            continue
        size = field_font_size(field, acro)
        alignment = 0
        try:
            alignment = int(inherited(field, "/Q", 0))
        except Exception:
            alignment = 0
        multiline = ft == "/Tx" and bool(flags & 4096)
        if ft == "/Btn":
            value = str(inherited(field, "/V", "") or "").lstrip("/")
            for widget in boxes:
                if widget.is_indirect:
                    if widget.objgen in seen:
                        continue
                    seen.add(widget.objgen)
                states = []
                try:
                    ap = widget.get("/AP")
                    normal = ap.get("/N") if isinstance(ap, pikepdf.Dictionary) else None
                    if isinstance(normal, pikepdf.Dictionary):
                        for state in normal.keys():
                            state_name = str(state).lstrip("/")
                            if state_name and state_name != "Off":
                                states.append(state_name)
                except Exception:
                    pass
                on_state = states[0] if states else "Yes"
                radio = bool(flags & 32768)
                selected = value == on_state or (
                    not radio and value.lower() in {"yes", "true", "1", "on"}
                )
                rect = widget.get("/Rect")
                width = abs(float(rect[2]) - float(rect[0]))
                height = abs(float(rect[3]) - float(rect[1]))
                # Always draw the ON appearance as checked so viewers toggling the
                # box later render the mark correctly.
                on_appearance = make_appearance(
                    pdf, width, height, "", size, False, 0,
                    checkbox=not radio, checked=True, radio=radio,
                )
                off = make_appearance(
                    pdf, width, height, "", size, False, 0,
                    checkbox=not radio, checked=False, radio=radio,
                )
                widget["/AP"] = {
                    "/N": {"/" + on_state: on_appearance, "/Off": off}
                }
                widget["/AS"] = pikepdf.Name("/" + on_state) if selected else pikepdf.Name("/Off")
                count += 1
        else:
            value = inherited(field, "/V")
            if isinstance(value, pikepdf.Array):
                text = ", ".join(str(item) for item in value)
            else:
                text = "" if value is None else str(value)
            list_rows = None
            if ft == "/Ch":
                items = choice_items(field)
                selected = choice_values(field)
                if flags & CHOICE_COMBO:
                    text = dict(items).get(text, text)
                else:
                    try:
                        top = max(0, int(field.get("/TI", 0)))
                    except Exception:
                        top = 0
                    list_rows = [(label, key in selected) for key, label in items[top:]]
            for widget in boxes:
                rect = widget.get("/Rect")
                width = abs(float(rect[2]) - float(rect[0]))
                height = abs(float(rect[3]) - float(rect[1]))
                widget["/AP"] = {
                    "/N": make_appearance(
                        pdf, width, height, text, size, multiline, alignment, list_rows=list_rows
                    )
                }
                count += 1
    if "/NeedAppearances" in acro:
        del acro["/NeedAppearances"]
    return count


def fill_form_values(pdf, values):
    acro = pdf.Root.get("/AcroForm")
    if acro is None:
        raise ValueError("document has no form fields")
    known = {}
    for full, field, _boxes in iter_fields(acro.get("/Fields", [])):
        if full not in known:
            known[full] = field
    unknown = [name for name in values if name not in known]
    if unknown:
        raise ValueError("unknown form fields: " + ", ".join(sorted(unknown)[:10]))

    filled = 0
    for name, value in values.items():
        field = known[name]
        kind = {
            "/Btn": "radio" if field_flags(field) & 32768 else "checkbox",
            "/Tx": "text",
            "/Ch": "choice",
            "/Sig": "signature",
        }.get(field_type(field), "unknown")
        if kind == "signature":
            raise ValueError(f"signature fields cannot be filled: {name}")
        is_empty = (
            value is None
            or (isinstance(value, str) and not value.strip())
            or (isinstance(value, list) and len(value) == 0)
            or (isinstance(value, bool) and not value)
        )
        if field_flags(field) & 2 and is_empty:
            raise ValueError(f"field is required: {name}")
        if apply_value(field, kind, field_flags(field), value):
            filled += 1
    generate_form_appearances(pdf)
    return filled


def fill_forms(payload):
    values = payload.get("values") or {}
    if not isinstance(values, dict):
        raise ValueError("values must be an object")
    with open_pdf(payload["input"]) as pdf:
        found = fill_form_values(pdf, values)
        save(pdf, payload["output"])
    return {"ok": True, "fields_filled": found}


def _has_signed_fields(acro):
    for _, field, _ in iter_fields(acro.get("/Fields", [])):
        if field_type(field) == "/Sig" and field.get("/V") is not None:
            return True
    return False


def flatten_forms(payload):
    with open_pdf(payload["input"]) as pdf:
        acro = pdf.Root.get("/AcroForm")
        if acro is None:
            raise ValueError("document has no form fields")
        if _has_signed_fields(acro) and not strict_bool(payload.get("confirm_signatures"), False):
            raise ValueError("document contains signed signature fields")
        if payload.get("values"):
            fill_form_values(pdf, payload["values"])
        else:
            generate_form_appearances(pdf)
        saved = []
        widgets = 0
        for page in pdf.pages:
            annots = page.obj.get("/Annots")
            if annots is None:
                continue
            page_widgets = []
            others = []
            for annot in annots:
                try:
                    subtype = str(annot.get("/Subtype", ""))
                except Exception:
                    continue
                if subtype == "/Widget":
                    page_widgets.append(annot)
                else:
                    others.append(annot)
            widgets += len(page_widgets)
            saved.append((page.obj, others))
            page.obj["/Annots"] = pikepdf.Array(page_widgets)
        if widgets == 0:
            raise ValueError("document has no form widgets")
        pdf.flatten_annotations()
        for page_obj, others in saved:
            if others:
                page_obj["/Annots"] = pikepdf.Array(others)
        if "/AcroForm" in pdf.Root:
            del pdf.Root["/AcroForm"]
        save(pdf, payload["output"])
    return {"ok": True, "fields_flattened": widgets}


COMMANDS = {
    "metadata_set": metadata_set,
    "metadata_strip": metadata_strip,
    "sanitize": sanitize,
    "encrypt": encrypt,
    "decrypt": decrypt,
    "fill_forms": fill_forms,
    "flatten_forms": flatten_forms,
}


def main():
    if len(sys.argv) != 2 or sys.argv[1] not in COMMANDS:
        print(json.dumps({"error": "usage"}))
        return 2
    payload = json.load(sys.stdin)
    result = COMMANDS[sys.argv[1]](payload)
    print(json.dumps(result))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "secure_operation_failed",
                          "detail": str(exc)[:300]}))
        sys.exit(1)
