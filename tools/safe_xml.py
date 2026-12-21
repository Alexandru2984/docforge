"""Safe XML parsing helper with optional defusedxml defense-in-depth."""
import re
import xml.etree.ElementTree as _stdlib_et

try:
    import defusedxml.ElementTree as _defused_et  # type: ignore[import-not-found]
    USING_DEFUSEDXML = True
except ImportError:
    _defused_et = None
    USING_DEFUSEDXML = False

ParseError = _stdlib_et.ParseError

_ENTITY_RE = re.compile(r"<!ENTITY", re.IGNORECASE)
_DOCTYPE_RE = re.compile(r"<!DOCTYPE", re.IGNORECASE)
_DOCTYPE_STRIP_RE = re.compile(r"<!DOCTYPE[^>]*>", re.IGNORECASE)


def parse_xml(data, *, max_bytes=16 * 1024 * 1024, strip_doctype=False):
    """Parse XML bytes or str with size caps and entity/DTD guards.

    Uses defusedxml.ElementTree when installed and falls back to bounded
    stdlib xml.etree.ElementTree after rejecting entity/DTD declarations.
    """
    if isinstance(data, (bytes, bytearray, memoryview)):
        raw = bytes(data)
        if len(raw) > max_bytes:
            raise ValueError("XML payload exceeds size limit")
        text = raw.decode("utf-8", "replace")
    else:
        text = str(data)
        if len(text.encode("utf-8", "replace")) > max_bytes:
            raise ValueError("XML payload exceeds size limit")

    if _ENTITY_RE.search(text):
        raise ValueError("unexpected XML entity declaration")
    if strip_doctype:
        text = _DOCTYPE_STRIP_RE.sub("", text, count=1)
    elif _DOCTYPE_RE.search(text):
        raise ValueError("unexpected XML DOCTYPE declaration")

    if _defused_et is not None:
        return _defused_et.fromstring(text, forbid_dtd=True, forbid_entities=True, forbid_external=True)
    return _stdlib_et.fromstring(text)
