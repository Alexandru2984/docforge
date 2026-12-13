#!/usr/bin/env python3
"""Inspect, extract and edit simple existing PDF image placements.

Only direct page image XObject occurrences are handled. Shared XObjects are
replaced per occurrence by redirecting one content-stream resource name.
Transform editing is limited to the conservative pattern q cm /Image Do Q on
unrotated pages without CropBox offsets.
"""
import io
import json
import math
import os
import re
import sys

import pikepdf
from PIL import Image

import pdf_common

MAX_IMAGES = 2000


def multiply(m, n):
    a1, b1, c1, d1, e1, f1 = m
    a2, b2, c2, d2, e2, f2 = n
    return (
        a1 * a2 + b1 * c2,
        a1 * b2 + b1 * d2,
        c1 * a2 + d1 * c2,
        c1 * b2 + d1 * d2,
        e1 * a2 + f1 * c2 + e2,
        e1 * b2 + f1 * d2 + f2,
    )


def image_info(xobj):
    try:
        return {
            "width": int(xobj.get("/Width", 0) or 0),
            "height": int(xobj.get("/Height", 0) or 0),
            "filter": str(xobj.get("/Filter", "") or ""),
            "color_space": str(xobj.get("/ColorSpace", "") or ""),
        }
    except Exception:  # noqa: BLE001
        return {"width": 0, "height": 0, "filter": "", "color_space": ""}


def direct_image(page, name):
    try:
        resources = page.obj.get("/Resources")
        if resources is None:
            return None
        xobjects = resources.get("/XObject")
        if xobjects is None or name not in xobjects:
            return None
        candidate = xobjects[name]
        if str(candidate.get("/Subtype", "")) != "/Image":
            return None
        return candidate
    except Exception:  # noqa: BLE001
        return None


def scan(pdf):
    occurrences = []
    shared_counts = {}
    for page_index, page in enumerate(pdf.pages):
        try:
            instructions = list(pikepdf.parse_content_stream(page))
        except Exception:  # noqa: BLE001
            continue
        ctm = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
        stack = []
        block = {"start": 0, "cm_index": -1, "other": False}
        blocks = [block]
        for index, instruction in enumerate(instructions):
            operator = str(instruction.operator)
            operands = instruction.operands
            if operator == "q":
                stack.append((ctm, block))
                blocks.append({"start": index, "cm_index": -1, "other": False})
                block = blocks[-1]
            elif operator == "Q":
                if stack:
                    ctm, block = stack.pop()
                    blocks.pop()
            elif operator == "cm" and len(operands) == 6:
                matrix = tuple(float(value) for value in operands)
                ctm = multiply(matrix, ctm)
                block["cm_index"] = index
            elif operator == "Do" and operands:
                name = str(operands[0])
                xobj = direct_image(page, name)
                if xobj is None:
                    if blocks:
                        block["other"] = True
                    continue
                objgen = xobj.objgen
                shared_counts[objgen] = shared_counts.get(objgen, 0) + 1
                a, b, c, d, e, f = ctm
                corners = [
                    (e, f),
                    (a + e, b + f),
                    (c + e, d + f),
                    (a + c + e, b + d + f),
                ]
                xs = [point[0] for point in corners]
                ys = [point[1] for point in corners]
                rect = [min(xs), min(ys), max(xs) - min(xs), max(ys) - min(ys)]
                edit_transform = (block["cm_index"] >= 0 and not block["other"] and
                                  abs(ctm[1]) < 1e-6 and abs(ctm[2]) < 1e-6)
                occurrences.append({
                    "page": page_index,
                    "occurrence": len([item for item in occurrences
                                       if item["page"] == page_index]),
                    "name": name,
                    "objgen": list(objgen),
                    "rect": rect,
                    "matrix": list(ctm),
                    "cm_index": block["cm_index"],
                    "editable_transform": edit_transform,
                    **image_info(xobj),
                })
            elif operator not in ("q", "Q", "cm", "Do"):
                block["other"] = True
    for item in occurrences:
        item["shared"] = shared_counts.get(tuple(item["objgen"]), 0) > 1
    return occurrences[:MAX_IMAGES]


def selected_occurrence(pdf, page_index, occurrence):
    try:
        page = pdf.pages[int(page_index)]
        instructions = list(pikepdf.parse_content_stream(page))
    except Exception as exc:  # noqa: BLE001
        raise ValueError("invalid page or content stream: %s" % exc)
    seen = 0
    for index, instruction in enumerate(instructions):
        if str(instruction.operator) != "Do" or not instruction.operands:
            continue
        xobj = direct_image(page, str(instruction.operands[0]))
        if xobj is None:
            continue
        if seen == int(occurrence):
            return page, instructions, index, xobj
        seen += 1
    raise ValueError("the selected image occurrence no longer exists")


def build_image_xobject(pdf, path):
    with Image.open(path) as source:
        image = source.convert("RGB")
        buffer = io.BytesIO()
        image.save(buffer, format="JPEG", quality=90)
        data = buffer.getvalue()
        width, height = image.size
    stream = pikepdf.Stream(pdf, data)
    stream["/Type"] = pikepdf.Name("/XObject")
    stream["/Subtype"] = pikepdf.Name("/Image")
    stream["/Width"] = width
    stream["/Height"] = height
    stream["/ColorSpace"] = pikepdf.Name("/DeviceRGB")
    stream["/BitsPerComponent"] = 8
    stream["/Filter"] = pikepdf.Name("/DCTDecode")
    return pdf.make_indirect(stream)


def list_action(payload):
    with pikepdf.open(payload["input"]) as pdf:
        print(json.dumps({"ok": True, "images": scan(pdf)}))
    return 0


def extract_action(payload):
    target = payload["output_dir"]
    os.makedirs(target, exist_ok=True)
    selected = payload.get("items") or []
    files = []
    with pikepdf.open(payload["input"]) as pdf:
        occurrences = scan(pdf)
        for item in selected:
            page_index = int(item.get("page", 0))
            occurrence = int(item.get("occurrence", 0))
            match = None
            for candidate in occurrences:
                if candidate["page"] == page_index and candidate["occurrence"] == occurrence:
                    match = candidate
                    break
            if not match:
                continue
            page = pdf.pages[page_index]
            xobj = direct_image(page, match["name"])
            if xobj is None:
                continue
            try:
                image = pikepdf.PdfImage(xobj).as_pil_image()
            except Exception:  # noqa: BLE001
                continue
            stem = re.sub(r"[^A-Za-z0-9_-]+", "_", str(match["name"]).lstrip("/"))
            path = os.path.join(target, "page-%d-%s-%d.png" %
                                (page_index + 1, stem, occurrence + 1))
            image.save(path)
            files.append(os.path.basename(path))
    print(json.dumps({"ok": True, "files": files, "count": len(files)}))
    return 0


def replace_action(payload):
    page_index = int(payload["page"])
    occurrence = int(payload["occurrence"])
    image_path = payload["image"]
    with pikepdf.open(payload["input"]) as pdf:
        page, instructions, index, _xobj = selected_occurrence(pdf, page_index, occurrence)
        new_xobject = build_image_xobject(pdf, image_path)
        resources = page.obj.get("/Resources")
        if resources is None:
            page.obj["/Resources"] = pikepdf.Dictionary()
            resources = page.obj["/Resources"]
        xobjects = resources.get("/XObject")
        if xobjects is None:
            resources["/XObject"] = pikepdf.Dictionary()
            xobjects = resources["/XObject"]
        name = "/DFIMG1"
        counter = 2
        while name in xobjects:
            name = "/DFIMG%d" % counter
            counter += 1
        xobjects[name] = new_xobject
        old = instructions[index]
        instructions[index] = pikepdf.ContentStreamInstruction(
            [pikepdf.Name(name)], old.operator)
        page.obj["/Contents"] = pikepdf.Stream(pdf, pikepdf.unparse_content_stream(instructions))
        pdf.save(payload["output"], object_stream_mode=pikepdf.ObjectStreamMode.generate,
                 compress_streams=True)
    print(json.dumps({"ok": True, "outputs": [payload["output"]], "resource": name}))
    return 0


def transform_action(payload):
    page_index = int(payload["page"])
    occurrence = int(payload["occurrence"])
    with pikepdf.open(payload["input"]) as pdf:
        page, instructions, index, _xobj = selected_occurrence(pdf, page_index, occurrence)
        try:
            rotate = int(page.obj.get("/Rotate", 0) or 0) % 360
            crop = page.obj.get("/CropBox")
            media = page.obj.get("/MediaBox")
            cropped = crop is not None and media is not None and [float(v) for v in crop] != [float(v) for v in media]
        except Exception:  # noqa: BLE001
            rotate, cropped = 0, True
        if rotate or cropped:
            raise ValueError("transform editing is limited to unrotated, uncropped pages")
        # Locate the preceding cm instruction in the same simple block.
        cm_index = None
        for cursor in range(index - 1, -1, -1):
            operator = str(instructions[cursor].operator)
            if operator == "q":
                break
            if operator == "cm":
                cm_index = cursor
                break
            if operator != "Q":
                break
        if cm_index is None:
            raise ValueError("this image placement is read-only")
        x = float(payload.get("x", 0))
        y = float(payload.get("y", 0))
        width = max(1.0, float(payload.get("w", 100)))
        height = max(1.0, float(payload.get("h", 100)))
        rotation = float(payload.get("rotation", 0) or 0)
        radians = math.radians(rotation)
        a = width * math.cos(radians)
        b = width * math.sin(radians)
        c = -height * math.sin(radians)
        d = height * math.cos(radians)
        cx = x + width / 2.0
        cy = y + height / 2.0
        e = cx - (a + c) / 2.0
        f = cy - (b + d) / 2.0
        instructions[cm_index] = pikepdf.ContentStreamInstruction(
            [a, b, c, d, e, f], pikepdf.Operator("cm"))
        page.obj["/Contents"] = pikepdf.Stream(pdf, pikepdf.unparse_content_stream(instructions))
        pdf.save(payload["output"], object_stream_mode=pikepdf.ObjectStreamMode.generate,
                 compress_streams=True)
    print(json.dumps({"ok": True, "outputs": [payload["output"]]}))
    return 0


def main():
    with open(sys.argv[1], "r", encoding="utf-8") as handle:
        payload = json.load(handle)
    action = str(payload.get("action") or "list")
    if action == "list":
        return list_action(payload)
    if action == "extract":
        return extract_action(payload)
    if action == "replace":
        return replace_action(payload)
    if action == "transform":
        return transform_action(payload)
    raise ValueError("unsupported image action")


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        print(json.dumps({"ok": False, "error": "image_edit_failed",
                          "detail": str(exc)[:400]}))
        sys.exit(1)
