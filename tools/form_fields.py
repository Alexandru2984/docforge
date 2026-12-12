"""Resolve PDF AcroForm field properties shared by inspection and filling."""

import pikepdf

CHOICE_COMBO = 1 << 17
CHOICE_EDIT = 1 << 18
CHOICE_MULTISELECT = 1 << 21


def inherited(field, key, default=None):
    for _ in range(13):
        if key in field:
            return field[key]
        field = field.get("/Parent")
        if field is None:
            break
    return default


def field_type(field):
    return str(inherited(field, "/FT", ""))


def field_flags(field):
    try:
        return int(inherited(field, "/Ff", 0))
    except (TypeError, ValueError):
        return 0


def choice_items(field):
    items = []
    for option in inherited(field, "/Opt", []) or []:
        if isinstance(option, pikepdf.Array) and len(option) == 2:
            items.append((str(option[0]), str(option[1])))
        else:
            items.append((str(option), str(option)))
    return items


def choice_values(field):
    value = inherited(field, "/V")
    if isinstance(value, pikepdf.Array):
        return [str(item) for item in value]
    return [] if value is None else [str(value)]
