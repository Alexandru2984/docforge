"""Regression tests for security and correctness fixes across Python helpers."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
import zipfile

import pikepdf
from reportlab.pdfgen import canvas

TOOLS_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "tools"))


def run_tool(name, payload=None, args=None):
    cmd = [sys.executable, os.path.join(TOOLS_DIR, name), *(args or [])]
    return subprocess.run(
        cmd,
        input=json.dumps(payload) if payload is not None else None,
        text=True,
        capture_output=True,
        timeout=60,
    )


def make_pdf(path, pages=2, text_per_page=None, rotate=0):
    c = canvas.Canvas(path, pagesize=(595, 842))
    for i in range(pages):
        text = (text_per_page or [f"Secret-{i + 1} Visible-{i + 1}" for i in range(pages)])[i]
        c.drawString(72, 700, text)
        c.showPage()
    c.save()
    if rotate:
        with pikepdf.open(path, allow_overwriting_input=True) as pdf:
            for p in pdf.pages:
                p.obj["/Rotate"] = rotate
            pdf.save(path)


class PythonHelperSecurityTests(unittest.TestCase):
    def test_redact_merges_duplicate_page_entries(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "in.pdf")
            out = os.path.join(tmp, "out.pdf")
            c = canvas.Canvas(src, pagesize=(400, 400))
            c.drawString(40, 340, "ALPHA_SECRET")
            c.drawString(40, 120, "BETA_SECRET")
            c.showPage()
            c.save()

            proc = run_tool(
                "redact.py",
                {
                    "input": src,
                    "output": out,
                    "pages": [
                        {"page": 1, "rects": [{"x": 0.05, "y": 0.08, "w": 0.6, "h": 0.14}]},
                        {"page": 1, "rects": [{"x": 0.05, "y": 0.62, "w": 0.6, "h": 0.14}]},
                    ],
                    "terms": ["ALPHA_SECRET", "BETA_SECRET"],
                },
            )
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            data = json.loads(proc.stdout)
            self.assertEqual(data["pages_redacted"], 1)
            self.assertTrue(data["verification"]["text_checked"])
            self.assertEqual(data["verification"]["terms_found"], [])

    def test_redact_rejects_nan_coordinates(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "in.pdf")
            out = os.path.join(tmp, "out.pdf")
            make_pdf(src, pages=1)
            raw_payload = (
                f'{{"input": {json.dumps(src)}, "output": {json.dumps(out)}, '
                '"pages": [{"page": 1, "rects": [{"x": NaN, "y": 0.1, "w": 0.2, "h": 0.2}]}]}'
            )
            proc = subprocess.run(
                [sys.executable, os.path.join(TOOLS_DIR, "redact.py")],
                input=raw_payload,
                text=True,
                capture_output=True,
                timeout=30,
            )
            self.assertNotEqual(proc.returncode, 0)

    def test_redact_strips_outlines_and_catches_metadata_term(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "in.pdf")
            out = os.path.join(tmp, "out.pdf")
            make_pdf(src, pages=1, text_per_page=["BODY"])
            with pikepdf.open(src, allow_overwriting_input=True) as pdf:
                pdf.docinfo["/Title"] = "LEAK_IN_TITLE"
                root = pdf.make_indirect(pikepdf.Dictionary({"/Type": "/Outlines"}))
                item = pdf.make_indirect(
                    pikepdf.Dictionary({"/Title": "LEAK_IN_BOOKMARK", "/Parent": root})
                )
                root["/First"] = item
                root["/Last"] = item
                root["/Count"] = 1
                pdf.Root["/Outlines"] = root
                pdf.save(src)
            proc = run_tool(
                "redact.py",
                {
                    "input": src,
                    "output": out,
                    "pages": [{"page": 1, "rects": [{"x": 0.0, "y": 0.0, "w": 0.2, "h": 0.2}]}],
                    "sanitize": True,
                    "terms": ["LEAK_IN_TITLE", "LEAK_IN_BOOKMARK"],
                },
            )
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            with pikepdf.open(out) as check:
                self.assertNotIn("/Outlines", check.Root)

    def test_overlay_rejects_svg_data_url(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "in.pdf")
            out = os.path.join(tmp, "out.pdf")
            make_pdf(src, pages=1)
            proc = run_tool(
                "overlay.py",
                {
                    "input": src,
                    "output": out,
                    "pages": {
                        "1": [
                            {
                                "type": "image",
                                "x": 0.1,
                                "y": 0.1,
                                "w": 0.2,
                                "h": 0.2,
                                "dataUrl": "data:image/svg+xml;base64,PHN2Zz48L3N2Zz4=",
                            }
                        ]
                    },
                },
            )
            self.assertNotEqual(proc.returncode, 0)

    def test_overlay_bates_and_rotated_page(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "in.pdf")
            out = os.path.join(tmp, "out.pdf")
            make_pdf(src, pages=3, rotate=90)
            proc = run_tool(
                "overlay.py",
                {
                    "input": src,
                    "output": out,
                    "target_pages": "all",
                    "sequence": {
                        "start": 42,
                        "skip_first": True,
                        "objects": [
                            {"type": "text", "x": 0.1, "y": 0.9, "w": 0.8, "text": "DOC-{n:05d}"}
                        ],
                    },
                },
            )
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            text = subprocess.check_output(["pdftotext", out, "-"], text=True)
            self.assertIn("DOC-00042", text)
            self.assertIn("DOC-00043", text)

    def test_organize_blank_fallback_uses_mm(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "in.pdf")
            out = os.path.join(tmp, "out.pdf")
            make_pdf(src, pages=1)
            proc = run_tool(
                "organize.py",
                {"inputs": [src], "output": out, "pages": [{"input": 0, "source": 1}, {"blank": True}]},
            )
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            with pikepdf.open(out) as pdf:
                w = float(pdf.pages[1].mediabox[2])
                h = float(pdf.pages[1].mediabox[3])
                self.assertAlmostEqual(w, 595, delta=2)
                self.assertAlmostEqual(h, 842, delta=2)

    def test_attachments_safe_name_strips_bidi_and_reserved(self):
        sys.path.insert(0, TOOLS_DIR)
        import attachments

        bad = "report\u202efdp.exe"
        cleaned = attachments.safe_name(bad)
        self.assertNotIn("\u202e", cleaned)
        self.assertEqual(attachments.safe_name("CON.txt"), "_CON.txt")
        long_name = "ă" * 200 + ".pdf"
        self.assertLessEqual(len(attachments.safe_name(long_name).encode("utf-8")), 180)

    def test_tables_bounds_xml_sanitization_and_markdown(self):
        sys.path.insert(0, TOOLS_DIR)
        import tables

        with self.assertRaises(ValueError):
            tables.parse_pages_spec("1-100000000", 5)
        self.assertEqual(tables.safe_csv("-123.45"), "-123.45")
        self.assertEqual(tables.safe_csv(" =SUM(A1)"), "' =SUM(A1)")
        self.assertEqual(tables.safe_csv("\n=1+1"), "'\n=1+1")
        with tempfile.TemporaryDirectory() as tmp:
            xlsx = os.path.join(tmp, "t.xlsx")
            tables.write_xlsx(xlsx, [[["Col\x0cA", "Col\x00B"], ["1", "2"]]])
            with zipfile.ZipFile(xlsx) as zf:
                sheet = zf.read("xl/worksheets/sheet1.xml").decode("utf-8")
                self.assertNotIn("\x0c", sheet)
                self.assertNotIn("\x00", sheet)

    def test_pdfinspect_reports_linearized_and_links(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "in.pdf")
            out = os.path.join(tmp, "out.pdf")
            make_pdf(src, pages=1)
            with pikepdf.open(src) as pdf:
                link = pdf.make_indirect(
                    pikepdf.Dictionary(
                        {
                            "/Type": "/Annot",
                            "/Subtype": "/Link",
                            "/Rect": [10, 10, 100, 30],
                            "/A": pikepdf.Dictionary({"/S": "/URI", "/URI": "javascript:alert(1)"}),
                        }
                    )
                )
                pdf.pages[0].obj["/Annots"] = pikepdf.Array([link])
                pdf.save(out, linearize=True)
            proc = run_tool("pdfinspect.py", args=[out])
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            info = json.loads(proc.stdout)
            self.assertTrue(info["linearized"])
            self.assertFalse(info["has_javascript"])
            self.assertEqual(len(info["links"]), 1)
            self.assertTrue(info["links"][0]["suspicious"])
            self.assertIn("streams", info["space_breakdown"])

    def test_safe_xml_guards_entities_doctype_and_size(self):
        sys.path.insert(0, TOOLS_DIR)
        import safe_xml

        with self.assertRaises(ValueError):
            safe_xml.parse_xml("<!DOCTYPE a [<!ENTITY x 'y'>]><a/>")
        with self.assertRaises(ValueError):
            safe_xml.parse_xml("<!DOCTYPE html><html></html>")
        root = safe_xml.parse_xml("<!DOCTYPE html><html><body>ok</body></html>", strip_doctype=True)
        self.assertEqual(root.tag, "html")
        with self.assertRaises(ValueError):
            safe_xml.parse_xml("<a/>", max_bytes=2)


if __name__ == "__main__":
    unittest.main()
