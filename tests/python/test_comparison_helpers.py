import json
import os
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
            payload = json.load(open(data, encoding="utf-8"))
            self.assertEqual(payload["summary"]["changed"], 1)
            self.assertEqual(payload["summary"]["added"], 0)
            self.assertEqual(payload["summary"]["removed"], 0)
            self.assertTrue(payload["pages"][0]["regions"])
            html = open(report, encoding="utf-8").read()
            self.assertIn("&lt;unsafe&gt;", html)
            self.assertNotIn("<unsafe>", html)


if __name__ == "__main__":
    unittest.main()
