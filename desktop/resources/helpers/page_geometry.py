"""Geometry shared by helpers that work in the visible PDF page area."""


def visible_box(page):
    media = [float(value) for value in page.mediabox]
    crop = [float(value) for value in page.cropbox]
    box = (
        max(media[0], crop[0]), max(media[1], crop[1]),
        min(media[2], crop[2]), min(media[3], crop[3]),
    )
    if box[2] <= box[0] or box[3] <= box[1]:
        raise ValueError("page has no visible area")
    return box
