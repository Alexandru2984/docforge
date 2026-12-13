"""Detection and genuine replacement of supported PDF text lines.

The helper is intentionally conservative. It edits text-showing operators in
place and never covers original text with a rectangle.

Supported:
  * simple fonts with widths and a ToUnicode map or a known single-byte
    encoding;
  * Type0 /Identity-H fonts with an existing ToUnicode map and widths (only
    characters already present in the embedded subset can be typed);
  * one or more uniform text-showing operators on the same baseline inside a
    BT/ET block (Tj and TJ);
  * horizontal and rotated text; character spacing, word spacing, horizontal
    scaling and text rise are included in geometry.

Unsupported: vertical writing, non-Identity CMaps, custom simple encodings
without ToUnicode, mixed fonts/sizes on one line, and characters missing from
the original font subset. These stay read-only with an explicit reason.
"""

import argparse
from decimal import Decimal
import math
import re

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


def _utf16(hex_text):
    try:
        return bytes.fromhex(hex_text).decode("utf-16-be", "replace")
    except Exception:  # noqa: BLE001
        return ""


def parse_tounicode(font):
    stream = font.get("/ToUnicode")
    if stream is None:
        return {}
    try:
        text = stream.read_bytes().decode("latin-1")
    except Exception:  # noqa: BLE001
        return {}
    mapping = {}
    for block in re.findall(r"beginbfchar(.*?)endbfchar", text, re.S):
        for source, target in re.findall(
            r"<([0-9A-Fa-f]+)>\s*<([0-9A-Fa-f]+)>", block
        ):
            mapping[int(source, 16)] = _utf16(target)
    for block in re.findall(r"beginbfrange(.*?)endbfrange", text, re.S):
        pattern = re.compile(
            r"<([0-9A-Fa-f]+)>\s*<([0-9A-Fa-f]+)>\s*(\[(.*?)\]|<([0-9A-Fa-f]+)>)",
            re.S,
        )
        for match in pattern.finditer(block):
            start = int(match.group(1), 16)
            end = int(match.group(2), 16)
            if match.group(5):
                base = _utf16(match.group(5))
                if not base:
                    continue
                for offset, code in enumerate(range(start, end + 1)):
                    if offset == 0:
                        mapping[code] = base
                    else:
                        mapping[code] = base[:-1] + chr(ord(base[-1]) + offset)
            else:
                targets = re.findall(r"<([0-9A-Fa-f]+)>", match.group(4) or "")
                for offset, target in enumerate(targets):
                    mapping[start + offset] = _utf16(target)
    return mapping


def simple_encoding_map(font, codec):
    mapping = {}
    encoding = font.get("/Encoding")
    if isinstance(encoding, pikepdf.Dictionary) and "/Differences" in encoding:
        # A custom glyph-name encoding without ToUnicode cannot be mapped
        # reliably; leave it empty so the caller marks the run unsupported.
        return mapping
    for code in range(256):
        try:
            mapping[code] = bytes([code]).decode(codec)
        except Exception:  # noqa: BLE001
            continue
    return mapping


def type0_info(font):
    base = str(font.get("/BaseFont", ""))
    encoding = font.get("/Encoding")
    if not isinstance(encoding, pikepdf.Name) or str(encoding) != "/Identity-H":
        return {
            "supported": False,
            "reason": "Only Identity-H composite fonts are editable",
            "base": base,
            "encoding": str(encoding),
        }
    code_to_unicode = parse_tounicode(font)
    if not code_to_unicode:
        return {
            "supported": False,
            "reason": "The composite font has no ToUnicode mapping",
            "base": base,
            "encoding": "Identity-H",
        }
    descendants = font.get("/DescendantFonts")
    if descendants is None or len(descendants) == 0:
        return {"supported": False, "reason": "Missing CID font", "base": base}
    descendant = descendants[0]
    default_width = float(descendant.get("/DW", 1000))
    widths = {}
    w_array = descendant.get("/W")
    if w_array is not None:
        try:
            values = list(w_array)
            index = 0
            while index < len(values):
                first = int(values[index])
                second = values[index + 1]
                if isinstance(second, pikepdf.Array):
                    for offset, width in enumerate(second):
                        widths[first + offset] = float(width)
                    index += 2
                else:
                    last = int(second)
                    width = float(values[index + 2])
                    for code in range(first, last + 1):
                        widths[code] = width
                    index += 3
        except Exception:  # noqa: BLE001
            widths = {}
    unicode_to_code = {}
    for code, text in code_to_unicode.items():
        if len(text) == 1 and text not in unicode_to_code:
            unicode_to_code[text] = code
    return {
        "supported": True,
        "kind": "type0",
        "base": base,
        "encoding": "Identity-H",
        "code_to_unicode": code_to_unicode,
        "unicode_to_code": unicode_to_code,
        "widths": widths,
        "default_width": default_width,
        "code_bytes": 2,
        "reason": "",
    }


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
        return type0_info(font)
    base = str(font.get("/BaseFont", ""))
    encoding = font.get("/Encoding")
    encoding_name = "/StandardEncoding"
    if isinstance(encoding, pikepdf.Name):
        encoding_name = str(encoding)
    elif isinstance(encoding, pikepdf.Dictionary) and "/BaseEncoding" in encoding:
        encoding_name = str(encoding.get("/BaseEncoding"))
    codec = ENCODINGS.get(encoding_name)
    if codec is None:
        codec = "latin-1"
    code_to_unicode = parse_tounicode(font)
    if not code_to_unicode:
        code_to_unicode = simple_encoding_map(font, codec)
    if isinstance(encoding, pikepdf.Dictionary) and "/Differences" in encoding and not parse_tounicode(font):
        return {
            "supported": False,
            "reason": "Custom font encoding has no ToUnicode mapping",
            "base": base,
            "encoding": encoding_name,
            "code_to_unicode": code_to_unicode,
            "code_bytes": 1,
        }
    first = int(font.get("/FirstChar", 0))
    widths = None
    if "/Widths" in font:
        try:
            widths = [float(value) for value in font.get("/Widths")]
        except Exception:  # noqa: BLE001
            widths = None
    if widths is None and "Helvetica" not in base:
        return {
            "supported": False,
            "reason": "The font does not expose glyph widths",
            "base": base,
            "encoding": encoding_name,
            "code_to_unicode": code_to_unicode,
            "code_bytes": 1,
        }
    unicode_to_code = {}
    for code, text in code_to_unicode.items():
        if len(text) == 1 and text not in unicode_to_code:
            unicode_to_code[text] = code
    return {
        "supported": True,
        "kind": "simple",
        "base": base,
        "encoding": encoding_name,
        "codec": codec,
        "code_to_unicode": code_to_unicode,
        "unicode_to_code": unicode_to_code,
        "first": first,
        "widths": widths,
        "code_bytes": 1,
        "reason": "",
    }


def glyph_width(info, code):
    if info.get("kind") == "type0":
        return float(info.get("widths", {}).get(code, info.get("default_width", 1000)))
    if info.get("widths") is not None:
        index = code - info.get("first", 0)
        widths = info["widths"]
        if 0 <= index < len(widths):
            return widths[index]
        return 500.0
    character = info.get("code_to_unicode", {}).get(code, "")
    return float(HELVETICA_WIDTHS.get(character, 500))


def decode_codes(raw, info):
    data = bytes(raw)
    codes = []
    if info.get("code_bytes", 1) == 2:
        for index in range(0, len(data) - 1, 2):
            codes.append(data[index] * 256 + data[index + 1])
    else:
        codes = list(data)
    text = "".join(info.get("code_to_unicode", {}).get(code, "\ufffd") for code in codes)
    return codes, text


def encode_string(text, info):
    mapping = info.get("unicode_to_code", {})
    data = bytearray()
    for character in text:
        code = mapping.get(character)
        if code is None:
            raise pdf_common.HelperError(
                "The original font cannot represent this character: %s. "
                "Use an overlay text object or the flowing document for "
                "characters outside the embedded font subset." % character
            )
        if info.get("code_bytes", 1) == 2:
            data += code.to_bytes(2, "big")
        else:
            data.append(code & 0xFF)
    return bytes(data)


def _advance(codes, info, font_size, char_spacing, word_spacing, hscale,
             kern=0.0):
    width = sum(glyph_width(info, code) / 1000.0 * font_size for code in codes)
    width += char_spacing * len(codes)
    if info.get("kind", "simple") == "simple":
        width += word_spacing * codes.count(32)
    width += kern / 1000.0 * font_size
    return width * hscale


def _show_parts(instruction, info):
    operator = str(instruction.operator)
    operands = instruction.operands
    if operator == "TJ":
        parts = []
        kern = 0.0
        for item in operands[0]:
            try:
                raw = item.as_bytes()
            except Exception:  # noqa: BLE001
                kern -= float(item)
                continue
            codes, text = decode_codes(raw, info)
            parts.append((codes, text))
        return parts, kern
    if operator == '"':
        item = operands[2]
    else:
        item = operands[0]
    raw = item.as_bytes()
    codes, text = decode_codes(raw, info)
    return [(codes, text)], 0.0


def _replacement_show(instruction, data, state):
    info, font_size, char_spacing, word_spacing, hscale, old_advance = state
    codes, _ = decode_codes(data, info)
    new_advance = _advance(codes, info, font_size, char_spacing, word_spacing, hscale)
    difference = new_advance - old_advance
    operators = []
    operator = str(instruction.operator)
    if operator == '"':
        operators.extend([
            ([instruction.operands[0]], pikepdf.Operator("Tw")),
            ([instruction.operands[1]], pikepdf.Operator("Tc")),
        ])
    if operator in ("'", '"'):
        operators.append(([], pikepdf.Operator("T*")))
    if abs(difference) < 1e-8:
        operators.append(([pikepdf.String(data)], pikepdf.Operator("Tj")))
    else:
        scale = hscale * font_size
        if not math.isfinite(difference) or not math.isfinite(scale) or abs(scale) < 1e-8:
            raise pdf_common.HelperError("Cannot preserve text positioning for this run")
        adjustment = Decimal(str(round(difference * 1000 / scale, 8)))
        operators.append(([pikepdf.Array([pikepdf.String(data), adjustment])],
                          pikepdf.Operator("TJ")))
    return operators


def scan_page(page, page_index, states=None, instructions=None):
    if instructions is None:
        instructions = list(pikepdf.parse_content_stream(page))
    ctm_stack = []
    ctm = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
    tm = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
    tlm = tm
    leading = 0.0
    char_spacing = 0.0
    word_spacing = 0.0
    hscale = 1.0
    rise = 0.0
    font_name = None
    font_size = 12.0
    info = None
    block_start = -1
    events = []
    blocks = []

    def finish_block():
        nonlocal events
        if events:
            blocks.append((block_start, events))
        events = []

    for index, instruction in enumerate(instructions):
        operator = str(instruction.operator)
        operands = instruction.operands
        if operator == "q":
            ctm_stack.append((ctm, leading, char_spacing, word_spacing, hscale, rise,
                              font_name, font_size, info))
        elif operator == "Q":
            if ctm_stack:
                (ctm, leading, char_spacing, word_spacing, hscale, rise,
                 font_name, font_size, info) = ctm_stack.pop()
        elif operator == "cm" and len(operands) == 6:
            matrix = tuple(float(value) for value in operands)
            ctm = multiply(matrix, ctm)
        elif operator == "BT":
            tm = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
            tlm = tm
            block_start = index
            events = []
        elif operator == "ET":
            finish_block()
            block_start = -1
        elif operator == "Tf" and len(operands) == 2:
            font_name = operands[0]
            font_size = float(operands[1])
            info = font_info(page, font_name)
        elif operator == "TL" and operands:
            leading = float(operands[0])
        elif operator == "Tc" and operands:
            char_spacing = float(operands[0])
        elif operator == "Tw" and operands:
            word_spacing = float(operands[0])
        elif operator == "Tz" and operands:
            hscale = float(operands[0]) / 100.0
        elif operator == "Ts" and operands:
            rise = float(operands[0])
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
            if operator == '"':
                word_spacing, char_spacing = float(operands[0]), float(operands[1])
            if operator in ("'", '"'):
                tlm = multiply(translation(0.0, -leading), tlm)
                tm = tlm
            if info is None:
                parts, kern = [([], "")], 0.0
            else:
                parts, kern = _show_parts(instruction, info)
            text = "".join(part[1] for part in parts)
            codes = [code for part in parts for code in part[0]]
            advance = _advance(codes, info, font_size, char_spacing, word_spacing,
                               hscale, kern) if info else 0.0
            if states is not None:
                states[index] = (info, font_size, char_spacing, word_spacing, hscale, advance)
            matrix = multiply(tm, ctm)
            start = map_point(matrix, 0.0, rise)
            end = map_point(matrix, advance, rise)
            oriented_start = pdf_common.user_to_oriented(page, start[0], start[1])
            oriented_end = pdf_common.user_to_oriented(page, end[0], end[1])
            dx = oriented_end[0] - oriented_start[0]
            dy = oriented_end[1] - oriented_start[1]
            length = math.hypot(dx, dy)
            if length < 0.01:
                dx, dy, length = 1.0, 0.0, 1.0
            scale = vector_length(matrix, 0.0, 1.0) * font_size
            if scale <= 0:
                scale = font_size
            ascent = scale * 0.75
            descent = scale * 0.22
            nx, ny = -dy / length, dx / length
            corners = [
                (oriented_start[0] + nx * ascent, oriented_start[1] + ny * ascent),
                (oriented_end[0] + nx * ascent, oriented_end[1] + ny * ascent),
                (oriented_end[0] - nx * descent, oriented_end[1] - ny * descent),
                (oriented_start[0] - nx * descent, oriented_start[1] - ny * descent),
            ]
            xs = [point[0] for point in corners]
            ys = [point[1] for point in corners]
            events.append(
                {
                    "instruction": index,
                    "block": block_start,
                    "text": text,
                    "rect": [min(xs), min(ys), max(xs) - min(xs), max(ys) - min(ys)],
                    "rotation": math.degrees(math.atan2(dy, dx)),
                    "baseline": oriented_start,
                    "direction": [dx / length, dy / length],
                    "font_name": str(font_name),
                    "font": info.get("base", "") if info else "",
                    "encoding": info.get("encoding", "") if info else "",
                    "size": font_size,
                    "supported": bool(info and info.get("supported")),
                    "reason": (info.get("reason", "") if info else "The font resource is missing"),
                }
            )
            tm = multiply(translation(advance, 0.0), tm)
    finish_block()

    runs = []
    for _block, block_events in blocks:
        # Cluster events into visual lines by rotation and perpendicular
        # baseline offset. Mixed fonts/sizes on one line remain one read-only
        # run rather than allowing a dangerous partial replacement.
        groups = []
        for event in block_events:
            angle = event["rotation"]
            radians = math.radians(angle)
            nx, ny = -math.sin(radians), math.cos(radians)
            offset = nx * event["baseline"][0] + ny * event["baseline"][1]
            placed = False
            for group in groups:
                if abs(group["angle"] - angle) < 0.8 and abs(group["offset"] - offset) < max(1.5, event["size"] * 0.35):
                    group["events"].append(event)
                    placed = True
                    break
            if not placed:
                groups.append({"angle": angle, "offset": offset, "events": [event]})
        for group in groups:
            members = group["events"]
            text = "".join(member["text"] for member in members)
            rects = [member["rect"] for member in members]
            x0 = min(rect[0] for rect in rects)
            y0 = min(rect[1] for rect in rects)
            x1 = max(rect[0] + rect[2] for rect in rects)
            y1 = max(rect[1] + rect[3] for rect in rects)
            first = members[0]
            uniform = all(
                member["font_name"] == first["font_name"]
                and abs(member["size"] - first["size"]) < 0.01
                for member in members
            )
            supported = uniform and all(member["supported"] for member in members) and bool(text.strip())
            reason = ""
            if not uniform:
                reason = "The line mixes fonts or font sizes; it is read-only"
            elif not all(member["supported"] for member in members):
                reason = next(
                    member["reason"] for member in members if not member["supported"]
                )
            elif not text.strip():
                reason = "The text run is empty"
            runs.append(
                {
                    "instruction": first["instruction"],
                    "instructions": [member["instruction"] for member in members],
                    "block": _block,
                    "text": text,
                    "rect": [x0, y0, x1 - x0, y1 - y0],
                    "rotation": group["angle"],
                    "font": first["font"],
                    "encoding": first["encoding"],
                    "size": first["size"],
                    "runs": len(members),
                    "editable": supported,
                    "reason": reason,
                }
            )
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
        states = {}
        runs = scan_page(page, page_index, states, instructions)
        replacements_by_index = {}
        for replacement in page_replacements:
            instruction_list = replacement.get("instructions")
            legacy = instruction_list is None
            if legacy:
                instruction_list = [int(replacement["instruction"])]
            instruction_list = [int(value) for value in instruction_list]
            run = None
            for candidate in runs:
                if candidate["instructions"] == instruction_list:
                    run = candidate
                    break
            if run is None and legacy:
                # Older drafts identified the complete line by its first instruction.
                for candidate in runs:
                    if candidate["instruction"] == instruction_list[0]:
                        run = candidate
                        break
            if not run:
                raise pdf_common.HelperError("The text run is no longer available")
            if run["text"] != replacement.get("old", run["text"]):
                raise pdf_common.HelperError(
                    "The document text changed since the draft was saved"
                )
            if not run["editable"]:
                raise pdf_common.HelperError(run["reason"] or "The run is not editable")
            first, *rest = run["instructions"]
            data = encode_string(replacement["new"], states[first][0])
            for index in (first, *rest):
                if index in replacements_by_index:
                    raise pdf_common.HelperError("A text run was selected more than once")
                replacements_by_index[index] = _replacement_show(
                    instructions[index], data if index == first else b"", states[index])
        rebuilt = []
        for index, instruction in enumerate(instructions):
            if index in replacements_by_index:
                rebuilt.extend(replacements_by_index[index])
            else:
                rebuilt.append((list(instruction.operands), instruction.operator))
        new_stream = pikepdf.unparse_content_stream(rebuilt)
        page.Contents = pdf.make_stream(new_stream)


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
            indexes = [args.page] if args.page >= 0 else list(range(len(pdf.pages)))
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
