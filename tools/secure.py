#!/usr/bin/env python3
"""Metadata, sanitization, encryption and form operations.

Subcommands read a JSON object from stdin and write a JSON result to stdout.
Passwords are only accepted through stdin, never through argv.
"""
import json
import os
import secrets
import sys

import pikepdf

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
    if text.startswith("D:"):
        return text
    digits = "".join(ch for ch in text if ch.isdigit())
    if len(digits) >= 14:
        return "D:" + digits[:14] + "Z"
    return None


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


def sanitize(payload):
    with open_pdf(payload["input"]) as pdf:
        try:
            pdf.docinfo.clear()
        except Exception:
            pass
        for key in ("/Metadata", "/PieceInfo", "/OpenAction", "/AA", "/AF",
                    "/Names", "/Perms", "/Outlines"):
            try:
                if key in pdf.Root:
                    del pdf.Root[key]
            except Exception:
                pass
        if payload.get("remove_forms", True):
            try:
                if "/AcroForm" in pdf.Root:
                    del pdf.Root["/AcroForm"]
            except Exception:
                pass
        if payload.get("remove_annotations", False):
            for page in pdf.pages:
                try:
                    if "/Annots" in page.obj:
                        del page.obj["/Annots"]
                except Exception:
                    pass
        for page in pdf.pages:
            for key in ("/Metadata", "/PieceInfo"):
                try:
                    if key in page.obj:
                        del page.obj[key]
                except Exception:
                    pass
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
        extract=bool(payload.get("allow_copy", False)),
        modify_annotation=False,
        modify_assembly=False,
        modify_form=False,
        modify_other=False,
        print_lowres=bool(payload.get("allow_print", True)),
        print_highres=bool(payload.get("allow_print", True)),
    )
    with open_pdf(payload["input"]) as pdf:
        pdf.save(
            payload["output"],
            encryption=pikepdf.Encryption(
                owner=owner,
                user=user,
                R=6,
                allow=permissions,
                aes=True,
                metadata=False,
            ),
            object_stream_mode=pikepdf.ObjectStreamMode.generate,
            compress_streams=True,
        )
    return {"ok": True, "algorithm": "AES-256"}


def decrypt(payload):
    password = str(payload.get("password") or "")
    if not password:
        raise ValueError("password required")
    with pikepdf.open(payload["input"], password=password) as pdf:
        if "/Encrypt" in pdf.trailer:
            del pdf.trailer["/Encrypt"]
        save(pdf, payload["output"])
    return {"ok": True}


def fill_forms(payload):
    values = payload.get("values") or {}
    if not isinstance(values, dict):
        raise ValueError("values must be an object")
    with open_pdf(payload["input"]) as pdf:
        acro = pdf.Root.get("/AcroForm")
        if acro is None:
            raise ValueError("document has no form fields")
        acro["/NeedAppearances"] = True
        found = 0

        def walk(fields, prefix=""):
            nonlocal found
            for field in fields:
                try:
                    name = str(field.get("/T", ""))
                    full = (prefix + "." + name) if prefix and name else name
                    if full in values:
                        value = values[full]
                        ft = str(field.get("/FT", ""))
                        if ft == "/Btn":
                            field["/V"] = pikepdf.Name(str(value))
                        else:
                            field["/V"] = pikepdf.String(str(value))
                        found += 1
                    kids = field.get("/Kids")
                    if kids is not None:
                        walk(kids, full)
                except Exception:
                    continue

        walk(acro.get("/Fields", []))
        save(pdf, payload["output"])
    return {"ok": True, "fields_filled": found}


COMMANDS = {
    "metadata_set": metadata_set,
    "sanitize": sanitize,
    "encrypt": encrypt,
    "decrypt": decrypt,
    "fill_forms": fill_forms,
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
