"""Compose a PDF from a multi-source page plan.

Each plan entry is either a source page (optionally rotated and cropped) or a
new blank page. Source documents are never modified and all pages keep their
original content and fonts.
"""

import argparse
import os

import pikepdf

import pdf_common


def load_sources(plan):
    cache = {}
    for entry in plan.get("pages", []):
        path = entry.get("source")
        if path and path not in cache:
            if not os.path.exists(path):
                raise pdf_common.HelperError("A source document is missing: %s" % path)
            cache[path] = pikepdf.Pdf.open(path)
    return cache


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("plan")
    args = parser.parse_args()
    try:
        plan = pdf_common.load_plan(args.plan)
        output = plan["output"]
        entries = plan.get("pages") or []
        if not entries:
            raise pdf_common.HelperError("The page plan is empty")
        sources = load_sources(plan)
        result = pikepdf.Pdf.new()

        for entry in entries:
            blank = entry.get("blank")
            if blank:
                size = blank if isinstance(blank, (list, tuple)) else entry.get("size") or [595, 842]
                width = pdf_common.finite_number(size[0], 595.0)
                height = pdf_common.finite_number(size[1], 842.0)
                if width < 36 or height < 36 or width > 14400 or height > 14400:
                    raise pdf_common.HelperError("Invalid blank page dimensions")
                result.add_blank_page(page_size=(width, height))
                continue

            source_path = entry.get("source")
            if not source_path or source_path not in sources:
                raise pdf_common.HelperError("A page entry has no source document")
            source = sources[source_path]
            index = int(entry.get("page", -1))
            if index < 0 or index >= len(source.pages):
                raise pdf_common.HelperError("A page entry refers to a missing page")
            page = source.pages[index]
            original_rotation = pdf_common.page_rotation(page)
            rotate = int(entry.get("rotate", entry.get("rotation", 0)) or 0)
            if rotate % 90 != 0:
                raise pdf_common.HelperError("Rotation must be a multiple of 90 degrees")
            final_rotation = (original_rotation + rotate) % 360
            crop = entry.get("crop")
            if crop:
                margins = [pdf_common.finite_number(value, 0.0) for value in crop]
                crop_box = pdf_common.display_crop_to_user_crop(
                    page, margins[0], margins[1], margins[2], margins[3],
                    rotation=final_rotation,
                )
                media = pdf_common.media_box(page)
                crop_box = pdf_common.clamp_crop(crop_box, media)
                page.cropbox = pikepdf.Rectangle(
                    crop_box.x0, crop_box.y0, crop_box.x1, crop_box.y1
                )
            if rotate:
                page.obj[pikepdf.Name("/Rotate")] = final_rotation
            result.pages.append(page)

        result.save(output)
        result.close()
        for source in sources.values():
            source.close()
        pdf_common.emit({"ok": True, "output": output, "pages": len(entries)})
    except pdf_common.HelperError as exc:
        pdf_common.fail(exc.message, exc.code)
    except Exception as exc:  # noqa: BLE001
        pdf_common.fail(str(exc))


if __name__ == "__main__":
    main()
