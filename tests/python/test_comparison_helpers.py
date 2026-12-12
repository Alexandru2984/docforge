import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOLS = os.path.join(ROOT, "tools")


def make_pdf(path, changed=False):
    from reportlab.pdfgen import canvas

    drawing = canvas.Canvas(path, pagesize=(300, 200))
    drawing.setFont("Helvetica", 12)
    drawing.drawString(30, 160, "Same paragraph")
    drawing.drawString(30, 130, "Second line")
    if changed:
        drawing.setFillColorRGB(0.8, 0, 0)
        drawing.rect(30, 60, 120, 20, fill=1, stroke=0)
    drawing.showPage()
    drawing.save()


class VisualComparisonTests(unittest.TestCase):
    def test_detects_changed_page_and_writes_reports(self):
        with tempfile.TemporaryDirectory() as directory:
            left = os.path.join(directory, "left.pdf")
            right = os.path.join(directory, "right.pdf")
            data = os.path.join(directory, "visual.json")
            report = os.path.join(directory, "visual.html")
            make_pdf(left)
            make_pdf(right, changed=True)
            result = subprocess.run(
                [sys.executable, os.path.join(TOOLS, "visualdiff.py")],
                input=json.dumps(
                    {
                        "left_pdf": left,
                        "right_pdf": right,
                        "left_name": "left <unsafe>.pdf",
                        "right_name": "right.pdf",
                        "json_output": data,
                        "html_output": report,
                        "tolerance": 2,
                    }
                ),
                text=True,
                capture_output=True,
                timeout=300,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            payload = json.loads(Path(data).read_text(encoding="utf-8"))
            self.assertEqual(payload["summary"]["changed"], 1)
            self.assertEqual(payload["summary"]["added"], 0)
            self.assertEqual(payload["summary"]["removed"], 0)
            self.assertTrue(payload["pages"][0]["regions"])
            html = Path(report).read_text(encoding="utf-8")
            self.assertIn("&lt;unsafe&gt;", html)
            self.assertNotIn("<unsafe>", html)

    def test_rotated_scan_reports_changes_without_a_text_layer(self):
        from PIL import Image, ImageDraw
        import pikepdf

        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            for name in ("left", "right"):
                image = Image.new("RGB", (320, 200), "white")
                drawing = ImageDraw.Draw(image)
                drawing.rectangle((40, 30, 115, 80), fill="black")
                if name == "right":
                    drawing.rectangle((220, 110, 269, 145), fill="red")
                image.save(scratch / "raw.pdf", resolution=72)
                with pikepdf.open(scratch / "raw.pdf") as scan:
                    scan.pages[0].Rotate = 90
                    scan.save(scratch / f"{name}.pdf")
            left = scratch / "left.pdf"
            right = scratch / "right.pdf"
            for scan in (left, right):
                text = subprocess.check_output(["pdftotext", scan, "-"], text=True, timeout=15)
                self.assertFalse(text.strip())
            for candidate, expected in ((left, "unchanged"), (right, "changed")):
                with self.subTest(expected=expected):
                    data = scratch / "report.json"
                    result = subprocess.run(
                        [sys.executable, os.path.join(TOOLS, "visualdiff.py")],
                        input=json.dumps({
                            "left_pdf": str(left), "right_pdf": str(candidate),
                            "json_output": str(data), "html_output": str(scratch / "report.html"),
                            "tolerance": 3,
                        }),
                        text=True, capture_output=True, timeout=30,
                    )
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    diff = json.loads(data.read_text(encoding="utf-8"))
                    self.assertEqual(diff["pages"][0]["status"], expected)
                    self.assertEqual(diff["summary"][expected], 1)
                    self.assertEqual(bool(diff["pages"][0]["regions"]), expected == "changed")


if __name__ == "__main__":
    unittest.main()
