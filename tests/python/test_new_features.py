"""Tests for smart splitting, PII bbox search, and scan cleanup helpers."""
import json
import os
import subprocess
import sys
import tempfile
import unittest

import pikepdf
from reportlab.pdfgen import canvas

TOOLS_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "tools"))


def run_tool(name, payload, args=None):
    return subprocess.run(
        [sys.executable, os.path.join(TOOLS_DIR, name), *(args or [])],
        input=json.dumps(payload),
        text=True,
        capture_output=True,
        timeout=60,
    )


def make_cnp(prefix12):
    weights = [2, 7, 9, 1, 4, 6, 3, 5, 8, 2, 7, 9]
    ctrl = sum(int(prefix12[i]) * weights[i] for i in range(12)) % 11
    return prefix12 + str(1 if ctrl == 10 else ctrl)


class NewBackendFeatureTests(unittest.TestCase):
    def test_split_bookmarks_creates_titled_parts(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "book.pdf")
            outdir = os.path.join(tmp, "out")
            c = canvas.Canvas(src, pagesize=(400, 400))
            for i in range(4):
                c.drawString(50, 300, f"Page {i + 1}")
                c.showPage()
            c.save()
            with pikepdf.open(src, allow_overwriting_input=True) as pdf:
                root = pdf.make_indirect(pikepdf.Dictionary({"/Type": "/Outlines"}))
                ch1 = pdf.make_indirect(pikepdf.Dictionary({
                    "/Title": "Chapter 1: Intro",
                    "/Parent": root,
                    "/Dest": [pdf.pages[0].obj, "/Fit"],
                }))
                ch2 = pdf.make_indirect(pikepdf.Dictionary({
                    "/Title": "Chapter 2: Details",
                    "/Parent": root,
                    "/Prev": ch1,
                    "/Dest": [pdf.pages[2].obj, "/Fit"],
                }))
                ch1["/Next"] = ch2
                root["/First"] = ch1
                root["/Last"] = ch2
                root["/Count"] = 2
                pdf.Root["/Outlines"] = root
                pdf.save(src)
            proc = run_tool("split_smart.py", {"input": src, "output_dir": outdir, "level": 1}, ["bookmarks"])
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            data = json.loads(proc.stdout)
            self.assertEqual(data["parts"], 2)
            self.assertTrue(all(os.path.exists(item["path"]) for item in data["files"]))

    def test_split_size_splits_pdf(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "multi.pdf")
            outdir = os.path.join(tmp, "out")
            c = canvas.Canvas(src, pagesize=(400, 400))
            for i in range(6):
                c.drawString(40, 300, f"Section {i + 1} " + ("x" * 200))
                c.showPage()
            c.save()
            proc = run_tool(
                "split_smart.py",
                {"input": src, "output_dir": outdir, "target_bytes": 64 * 1024},
                ["size"],
            )
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            data = json.loads(proc.stdout)
            self.assertGreaterEqual(data["parts"], 1)
            total_pages = 0
            for item in data["files"]:
                with pikepdf.open(item["path"]) as part:
                    total_pages += len(part.pages)
            self.assertEqual(total_pages, 6)

    def test_pii_search_detects_cnp_email_iban_and_term(self):
        sys.path.insert(0, TOOLS_DIR)
        import pii_search

        valid_cnp = make_cnp("190010112345")
        self.assertTrue(pii_search.valid_cnp(valid_cnp))
        self.assertFalse(pii_search.valid_cnp(valid_cnp[:-1] + str((int(valid_cnp[-1]) + 1) % 10)))
        self.assertTrue(pii_search.valid_iban("RO49 AAAA 1B31 0075 9384 0000"))
        self.assertFalse(pii_search.valid_iban("RO00 AAAA 1B31 0075 9384 0000"))
        self.assertTrue(pii_search.valid_luhn("4532 0151 1283 0366"))

        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "pii.pdf")
            c = canvas.Canvas(src, pagesize=(595, 842))
            c.drawString(50, 760, f"CNP: {valid_cnp}")
            c.drawString(50, 720, "Email: ion.popescu@example.ro")
            c.drawString(50, 680, "IBAN: RO49AAAA1B31007593840000")
            c.drawString(50, 640, "Confidential: PROJECT-OMEGA")
            c.showPage()
            c.save()
            proc = run_tool(
                "pii_search.py",
                {
                    "input": src,
                    "terms": ["PROJECT-OMEGA"],
                    "patterns": ["cnp", "email", "iban"],
                },
            )
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            data = json.loads(proc.stdout)
            labels = {m["label"] for m in data["matches"]}
            self.assertEqual(labels, {"cnp", "email", "iban", "term"})

    def test_scan_cleanup_grayscale_and_autocrop(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = os.path.join(tmp, "scan.pdf")
            out = os.path.join(tmp, "clean.pdf")
            c = canvas.Canvas(src, pagesize=(400, 400))
            c.drawString(120, 200, "Scanned text")
            c.showPage()
            c.save()
            proc = run_tool(
                "scan_cleanup.py",
                {"input": src, "output": out, "mode": "grayscale", "auto_crop": True, "ocr": False, "dpi": 120},
            )
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            with pikepdf.open(out) as pdf:
                self.assertEqual(len(pdf.pages), 1)


if __name__ == "__main__":
    unittest.main()
