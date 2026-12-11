#!/usr/bin/env python3
"""Delete selected native PDF annotations without touching page content."""
import json
import sys

import pikepdf


def main():
    payload = json.load(sys.stdin)
    items = payload.get("items")
    if not isinstance(items, list) or not items:
        raise ValueError("no annotations selected")
    if len(items) > 500:
        raise ValueError("too many annotations selected")
    with pikepdf.open(payload["input"]) as pdf:
        removed = 0
        for item in items:
            page_number = int(item.get("page", 0))
            index = int(item.get("index", -1))
            if page_number < 1 or page_number > len(pdf.pages):
                raise ValueError("annotation page is out of range")
            page = pdf.pages[page_number - 1]
            annots = page.obj.get("/Annots")
            if annots is None or index < 0 or index >= len(annots):
                raise ValueError("annotation index is out of range")
            target = annots[index]
            if str(target.get("/Subtype", "")) == "/Widget":
                raise ValueError("form widgets must be flattened, not deleted as annotations")
            del annots[index]
            removed += 1
            if len(annots) == 0:
                del page.obj["/Annots"]
        pdf.save(
            payload["output"],
            object_stream_mode=pikepdf.ObjectStreamMode.generate,
            compress_streams=True,
        )
    print(json.dumps({"ok": True, "removed": removed}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "annotation_delete_failed",
                          "detail": str(exc)[:300]}))
        sys.exit(1)
