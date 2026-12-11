#!/usr/bin/env python3
"""Replace a PDF outline/bookmark tree with validated destinations."""
import json
import sys

import pikepdf

MAX_NODES = 500


def build_tree(pdf, nodes, page_count, parent):
    counter = [0]
    first = None
    last = None
    previous = None
    total = 0

    def walk(items, owner, depth):
        nonlocal first, last, previous, total
        local_first = None
        local_last = None
        local_prev = None
        count = 0
        for node in items:
            if depth > 8:
                raise ValueError("outline nesting is too deep")
            if not isinstance(node, dict):
                raise ValueError("invalid outline node")
            title = str(node.get("title", "")).strip()
            page_number = int(node.get("page", 0))
            if not title:
                raise ValueError("outline title is required")
            if page_number < 1 or page_number > page_count:
                raise ValueError("outline destination page is out of range")
            counter[0] += 1
            if counter[0] > MAX_NODES:
                raise ValueError("outline exceeds the node limit")
            item = pdf.make_indirect(
                pikepdf.Dictionary(
                    {
                        "/Title": title[:500],
                        "/Parent": owner,
                        "/Dest": [pdf.pages[page_number - 1].obj, "/Fit"],
                    }
                )
            )
            if local_prev is not None:
                local_prev["/Next"] = item
                item["/Prev"] = local_prev
            if local_first is None:
                local_first = item
            local_last = item
            local_prev = item
            children = node.get("children") or []
            if children:
                child_first, child_last, child_count = walk(
                    children, item, depth + 1
                )
                item["/First"] = child_first
                item["/Last"] = child_last
                item["/Count"] = child_count
            count += 1
        return local_first, local_last, count

    first, last, total = walk(nodes, parent, 0)
    return first, last, total


def main():
    payload = json.load(sys.stdin)
    nodes = payload.get("outline")
    if not isinstance(nodes, list) or not nodes or len(nodes) > MAX_NODES:
        raise ValueError("provide a non-empty outline")
    with pikepdf.open(payload["input"]) as pdf:
        root = pdf.make_indirect(pikepdf.Dictionary({"/Type": "/Outlines"}))
        first, last, count = build_tree(pdf, nodes, len(pdf.pages), root)
        if first is None:
            raise ValueError("outline is empty")
        root["/First"] = first
        root["/Last"] = last
        root["/Count"] = count
        pdf.Root["/Outlines"] = root
        pdf.save(
            payload["output"],
            object_stream_mode=pikepdf.ObjectStreamMode.generate,
            compress_streams=True,
        )
    print(json.dumps({"ok": True, "nodes": count}))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(json.dumps({"error": "outline_failed", "detail": str(exc)[:300]}))
        sys.exit(1)
