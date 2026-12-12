"""Resolve PDF AcroForm field properties shared by inspection and filling."""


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
