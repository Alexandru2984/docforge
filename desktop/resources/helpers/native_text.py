"""Detection and genuine replacement of simple PDF text runs.

Supported subset:
  * simple (non-Type0) fonts with a known single-byte encoding;
  * one text-showing operator inside a BT/ET block;
  * horizontal text after applying the page rotation (no skewed matrices).

Unsupported runs are reported with a reason and can still be covered with a
visual overlay, but they are never edited silently.
"""

import argparse
import math

import pikepdf

import pdf_common


HELVETICA_WIDTHS = {
    " ": 278, "!": 278, '"': 355, "#": 556, "$": 556, "%": 889, "&": 667,
    "'": 191, "(": 333, ")": 333, "*": 389, "+": 584, ",": 278, "-": 333,
    ".": 278, "/": 278, "0": 556, "1": 556, "2": 556, "3": 556, "4": 556,
    "5": 556, "6": 556, "7": 556, "8": 556, "9": 556, ":": 278, ";": 278,
    "<": 584, "=": 584, ">": 584, "?": 556, "@": 1015, "A": 667, "B": 667,
    "C": 722, "D": 722, "E": 667, "F": 611, "G": 778, "H": 722, "I": 278,
    "J": 500, "K": 667, "L": 556, "M": 833, "N": 722, "O": 778, "P": 667,
    "Q": 778, "R": 722, "S": 667, "T": 611, "U": 722, "V": 667, "W": 944,
    "X": 667, "Y": 667, "Z": 611, "[": 278, "\\": 278, "]": 278, "^": 469,
    "_": 556, "`": 333, "a": 556, "b": 556, "c": 500, "d": 556, "e": 556,
    "f": 278, "g": 556, "h": 556, "i": 222, "j": 222, "k": 500, "l": 222,
    "m": 833, "n": 556, "o": 556, "p": 556, "q": 556, "r": 333, "s": 500,
    "t": 278, "u": 556, "v": 500, "w": 722, "x": 500, "y": 500, "z": 500,
    "{": 334, "|": 260, "}": 334, "~": 584,
}

ENCODINGS = {
    "/WinAnsiEncoding": "cp1252",
    "/MacRomanEncoding": "mac_roman",
    "/StandardEncoding": "latin-1",
}


def multiply(left, right):
    a1, b1, c1, d1, e1, f1 = left
    a2, b2, c2, d2, e2, f2 = right
    return (
        a1 * a2 + b1 * c2,
        a1 * b2 + b1 * d2,
        c1 * a2 + d1 * c2,
        c1 * b2 + d1 * d2,
        e1 * a2 + f1 * c2 + e2,
        e1 * b2 + f1 * d2 + f2,
    )


def translation(tx, ty):
    return (1.0, 0.0, 0.0, 1.0, tx, ty)


def map_point(matrix, x, y):
    a, b, c, d, e, f = matrix
    return a * x + c * y + e, b * x + d * y + f


def vector_length(matrix, x, y):
    a, b, c, d, _e, _f = matrix
    vx = a * x + c * y
    vy = b * x + d * y
    return math.hypot(vx, vy)


def font_info(page, name):
    resources = page.get("/Resources")
    if resources is None:
        return None
    fonts = resources.get("/Font")
    if fonts is None or name not in fonts:
        return None
    font = fonts[name]
    subtype = str(font.get("/Subtype", ""))
    if subtype == "/Type0":
        return {"supported": False, "reason": "Composite fonts are not editable"}
    base = str(font.get("/BaseFont", ""))
    encoding = font.get("/Encoding")
    encoding_name = "/StandardEncoding"
    if isinstance(encoding, pikepdf.Name):
        encoding_name = str(encoding)
    elif encoding is not None and "/BaseEncoding" in encoding:
        encoding_name = str(encoding.get("/BaseEncoding"))
    codec = ENCODINGS.get(encoding_name)
    widths = None
    first = int(font.get("/FirstChar", 0))
    if "/Widths" in font:
        widths = [float(value) for value in font.get("/Widths")]
    if widths is None and "Helvetica" not in base:
        return {
            "supported": False,
            "reason": "The font does not expose glyph widths",
            "base": base,
        }
    return {
        "supported": True,
        "base": base,
        "encoding": encoding_name,
        "codec": codec,
        "first": first,
        "widths": widths,
        "reason": "",
    }


def glyph_width(info, code):
    if info.get("widths") is not None:
        index = code - info.get("first", 0)
        widths = info["widths"]
        if 0 <= index < len(widths):
            return widths[index]
        return 500.0
    character = bytes([code]).decode("latin-1")
    return float(HELVETICA_WIDTHS.get(character, 500))


def decode_string(data, info):
    codec = info.get("codec") or "latin-1"
    try:
        return bytes(data).decode(codec)
    except UnicodeDecodeError:
        return bytes(data).decode("latin-1", "replace")


def encode_string(text, info):
    codec = info.get("codec")
    if codec is None:
        # StandardEncoding is close enough to latin-1 for ASCII replacement.
        codec = "latin-1"
    try:
        data = text.encode(codec)
    except UnicodeEncodeError as exc:
        raise pdf_common.HelperError(
            "The original font cannot represent this character: %s. "
            "Use an overlay text object for Unicode text."
            % exc.object[exc.start:exc.end]
        ) from exc
    if any(byte > 255 for byte in data):
        raise pdf_common.HelperError("The replacement text is not representable")
    return data


def scan_page(page, page_index):
    runs = []
    instructions = list(pikepdf.parse_content_stream(page))
    ctm_stack = []
    ctm = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
    tm = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
    tlm = tm
    leading = 0.0
    font_name = None
    font_size = 12.0
    info = None
    block_show_count = 0
    block_start = -1

    for index, instruction in enumerate(instructions):
        operator = str(instruction.operator)
        operands = instruction.operands
        if operator == "q":
            ctm_stack.append(ctm)
            block_show_count = 0 if block_start < 0 else block_show_count
        elif operator == "Q":
            if ctm_stack:
                ctm = ctm_stack.pop()
        elif operator == "cm" and len(operands) == 6:
            matrix = tuple(float(value) for value in operands)
            ctm = multiply(matrix, ctm)
        elif operator == "BT":
            tm = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
            tlm = tm
            block_show_count = 0
            block_start = index
        elif operator == "ET":
            block_start = -1
            block_show_count = 0
        elif operator == "Tf" and len(operands) == 2:
            font_name = operands[0]
            font_size = float(operands[1])
            info = font_info(page, font_name)
        elif operator == "TL" and operands:
            leading = float(operands[0])
        elif operator == "Tm" and len(operands) == 6:
            tm = tuple(float(value) for value in operands)
            tlm = tm
        elif operator in ("Td", "TD") and len(operands) == 2:
            tx, ty = float(operands[0]), float(operands[1])
            tlm = multiply(translation(tx, ty), tlm)
            tm = tlm
            if operator == "TD":
                leading = -ty
        elif operator == "T*":
            tlm = multiply(translation(0.0, -leading), tlm)
            tm = tlm
        elif operator in ("Tj", "TJ", "'", '"'):
            if operator in ("'", '"'):
                tlm = multiply(translation(0.0, -leading), tlm)
                tm = tlm
            pieces = []
            adjustments = 0.0
            if operator == "TJ":
                for item in operands[0]:
                    try:
                        raw = item.as_bytes()
                    except Exception:  # noqa: BLE001 - numeric kerning adjustment
                        adjustments -= float(item)
                        continue
                    pieces.append(decode_string(raw, info) if info else raw.decode("latin-1"))
                    for byte in raw:
                        adjustments += glyph_width(info, byte) if info else 500
            else:
                item = operands[0]
                raw = item.as_bytes()
                pieces.append(decode_string(raw, info) if info else raw.decode("latin-1"))
                if info:
                    for byte in raw:
                        adjustments += glyph_width(info, byte)
            text = "".join(pieces)
            advance = adjustments / 1000.0 * font_size
            matrix = multiply(tm, ctm)
            start_x, start_y = map_point(matrix, 0.0, 0.0)
            end_x, end_y = map_point(matrix, advance, 0.0)
            scale = vector_length(matrix, 0.0, 1.0) * font_size
            if scale <= 0:
                scale = font_size
            ascent = scale * 0.75
            descent = scale * 0.22
            x0, x1 = sorted((start_x, end_x))
            y0, y1 = sorted((start_y, end_y))
            user_rect = (x0, y0 - descent, x1, y1 + ascent)
            oriented = pdf_common.rect_to_oriented(page, *user_rect)
            base_dx = end_x - start_x
            base_dy = end_y - start_y
            oriented_dx, oriented_dy = pdf_common.user_to_oriented(
                page, start_x, start_y
            )
            oriented_ex, oriented_ey = pdf_common.user_to_oriented(
                page, start_x + base_dx, start_y + base_dy
            )
            horizontal = abs((oriented_ey - oriented_dy)) < 1.5 and abs(
                oriented_ex - oriented_dx
            ) > 0.5
            block_show_count += 1
            supported = bool(info and info.get("supported"))
            reason = ""
            if not info:
                supported = False
                reason = "The font resource is missing"
            elif not info.get("supported"):
                reason = info.get("reason", "Unsupported font")
            elif block_show_count > 1:
                supported = False
                reason = "The text block contains several text runs"
            elif not horizontal:
                supported = False
                reason = "Rotated text runs are not editable"
            elif not text.strip():
                supported = False
                reason = "The text run is empty"
            runs.append(
                {
                    "instruction": index,
                    "block": block_start,
                    "text": text,
                    "rect": [
                        oriented[0],
                        oriented[1],
                        oriented[2] - oriented[0],
                        oriented[3] - oriented[1],
                    ],
                    "font": info.get("base", "") if info else "",
                    "encoding": info.get("encoding", "") if info else "",
                    "size": font_size,
                    "editable": supported,
                    "reason": reason,
                }
            )
            # Advance the text matrix so following shows are positioned.
            tm = multiply(translation(advance, 0.0), tm)
    # A BT/ET block with several text-showing operators cannot be edited
    # without risking unrelated text, so mark the whole block unsupported.
    blocks = {}
    for run in runs:
        blocks.setdefault(run["block"], []).append(run)
    for block_runs in blocks.values():
        if len(block_runs) > 1:
            for run in block_runs:
                run["editable"] = False
                run["reason"] = "The text block contains several text runs"
    return runs


def apply_replacements(pdf, replacements):
    by_page = {}
    for replacement in replacements:
        by_page.setdefault(int(replacement["page"]), []).append(replacement)
    for page_index, page_replacements in by_page.items():
        if page_index < 0 or page_index >= len(pdf.pages):
            raise pdf_common.HelperError("Invalid page index in text replacement")
        page = pdf.pages[page_index]
        instructions = list(pikepdf.parse_content_stream(page))
        runs = {run["instruction"]: run for run in scan_page(page, page_index)}
        replacements_by_index = {}
        for replacement in page_replacements:
            index = int(replacement["instruction"])
            run = runs.get(index)
            if not run:
                raise pdf_common.HelperError("The text run is no longer available")
            if run["text"] != replacement.get("old", run["text"]):
                raise pdf_common.HelperError(
                    "The document text changed since the draft was saved"
                )
            if not run["editable"]:
                raise pdf_common.HelperError(run["reason"] or "The run is not editable")
            instruction = instructions[index]
            info = font_info(page, _font_at(page, instructions, index))
            if info is None or not info.get("supported"):
                raise pdf_common.HelperError("The font is not editable")
            new_text = replacement["new"]
            data = encode_string(new_text, info)
            if str(instruction.operator) == "TJ":
                replacements_by_index[index] = (
                    [pikepdf.Array([pikepdf.String(data)])],
                    instruction.operator,
                )
            else:
                replacements_by_index[index] = (
                    [pikepdf.String(data)],
                    instruction.operator,
                )
        rebuilt = []
        for index, instruction in enumerate(instructions):
            if index in replacements_by_index:
                rebuilt.append(replacements_by_index[index])
            else:
                rebuilt.append((list(instruction.operands), instruction.operator))
        new_stream = pikepdf.unparse_content_stream(rebuilt)
        page.Contents = pdf.make_stream(new_stream)


def _font_at(page, instructions, target):
    resources = page.get("/Resources")
    fonts = resources.get("/Font") if resources is not None else None
    name = None
    size = 12.0
    for instruction in instructions[: target + 1]:
        if str(instruction.operator) == "Tf" and len(instruction.operands) == 2:
            name = instruction.operands[0]
            size = float(instruction.operands[1])
    if name is None:
        raise pdf_common.HelperError("The text run has no font")
    return name


def main():
    parser = argparse.ArgumentParser()
    subparsers = parser.add_subparsers(dest="command", required=True)
    list_parser = subparsers.add_parser("list")
    list_parser.add_argument("source")
    list_parser.add_argument("--page", type=int, default=-1)
    replace_parser = subparsers.add_parser("replace")
    replace_parser.add_argument("plan")
    args = parser.parse_args()

    try:
        if args.command == "list":
            pdf = pikepdf.Pdf.open(args.source)
            pages = []
            indexes = (
                [args.page]
                if args.page >= 0
                else list(range(len(pdf.pages)))
            )
            for index in indexes:
                if 0 <= index < len(pdf.pages):
                    pages.append(
                        {"index": index, "runs": scan_page(pdf.pages[index], index)}
                    )
            pdf_common.emit({"ok": True, "pages": pages})
        else:
            plan = pdf_common.load_plan(args.plan)
            source = plan["source"]
            output = plan["output"]
            pdf = pikepdf.Pdf.open(source)
            apply_replacements(pdf, plan.get("replacements", []))
            pdf.save(output)
            pdf_common.emit({"ok": True, "output": output})
    except pdf_common.HelperError as exc:
        pdf_common.fail(exc.message, exc.code)
    except Exception as exc:  # noqa: BLE001
        pdf_common.fail(str(exc))


if __name__ == "__main__":
    main()
