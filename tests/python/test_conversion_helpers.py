import json
import os
import subprocess
import sys
import tempfile
import unittest
import zipfile


ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOLS = os.path.join(ROOT, "tools")


def run_helper(name, payload, args=(), env=None):
    return subprocess.run(
        [sys.executable, os.path.join(TOOLS, name), *args],
        input=json.dumps(payload),
        text=True,
        capture_output=True,
        timeout=600,
        env=env,
    )


class ConversionHelperTests(unittest.TestCase):
    def _pdf(self, path):
        from reportlab.pdfbase import pdfmetrics
        from reportlab.pdfbase.ttfonts import TTFont
        from reportlab.pdfgen import canvas

        font_path = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
        pdfmetrics.registerFont(TTFont("TestSans", font_path))
        drawing = canvas.Canvas(path, pagesize=(400, 300))
        drawing.setFont("TestSans", 12)
        drawing.drawString(40, 260, "Contract pentru servicii — București, țară.")
        drawing.drawString(40, 240, "Editable paragraph text.")
        drawing.showPage()
        drawing.setFont("TestSans", 12)
        drawing.drawString(40, 260, "Page two with ștefan țurcanu.")
        drawing.showPage()
        drawing.save()

    def _table_pdf(self, path):
        from reportlab.pdfgen import canvas

        drawing = canvas.Canvas(path, pagesize=(500, 300))
        drawing.setFont("Helvetica", 10)
        rows = [
            ["Name", "Amount", "City"],
            ["Ion Pop", "120.50", "Cluj"],
            ["Maria Ionescu", "75.00", "Bucharest"],
            ["=SUM(A1:A2)", "10", "Timisoara"],
        ]
        y = 260
        for row in rows:
            x = 40
            for cell in row:
                drawing.drawString(x, y, cell)
                x += 150
            y -= 20
        drawing.showPage()
        drawing.save()

    def test_text_first_docx_is_editable_and_valid(self):
        if not shutil_which("soffice"):
            self.skipTest("LibreOffice is not installed")
        with tempfile.TemporaryDirectory() as directory:
            source = os.path.join(directory, "source.pdf")
            output = os.path.join(directory, "source.docx")
            self._pdf(source)
            result = run_helper(
                "pdf_to_docx.py",
                {"input": source, "output": output, "mode": "text", "pages": "1-2"},
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            with zipfile.ZipFile(output) as archive:
                names = set(archive.namelist())
                self.assertIn("word/document.xml", names)
                xml = archive.read("word/document.xml").decode("utf-8")
                self.assertIn("Contract pentru servicii", xml)
                self.assertIn("ștefan țurcanu", xml)
                self.assertNotIn("w:drawing", xml)

    def test_pdfa_conversion_and_independent_validation(self):
        require_validator = "DOCFORGE_VERAPDF" in os.environ
        if not shutil_which("gs"):
            self.assertFalse(require_validator, "Ghostscript is required for configured PDF/A checks")
            self.skipTest("Ghostscript is not installed")
        with tempfile.TemporaryDirectory() as directory:
            source = os.path.join(directory, "source.pdf")
            output = os.path.join(directory, "archive.pdf")
            report = os.path.join(directory, "validation.txt")
            self._pdf(source)
            for profile in ("1b", "2b", "3b"):
                with self.subTest(profile=profile):
                    result = run_helper("pdfa.py", {
                        "input": source, "output": output, "report": report, "profile": profile,
                    })
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    data = json.loads(result.stdout)
                    self.assertEqual(data["conversion"], "succeeded")
                    self.assertEqual(data["profile"], f"PDF/A-{profile}")
                    if data["validation"] == "unavailable" and not require_validator:
                        self.skipTest("veraPDF is not installed")
                    self.assertEqual(data["validation"], "passed", data)
                    self.assertIn("veraPDF", data["validator"])
                    with open(report, encoding="utf-8") as handle:
                        self.assertIn("PASS", handle.read())

            unavailable = run_helper("pdfa.py", {
                "input": source, "output": output, "report": report, "profile": "2b",
            }, env={**os.environ, "DOCFORGE_VERAPDF": os.path.join(directory, "unavailable")})
            self.assertEqual(unavailable.returncode, 0, unavailable.stdout + unavailable.stderr)
            self.assertEqual(json.loads(unavailable.stdout)["validation"], "unavailable")
            with open(report, encoding="utf-8") as handle:
                self.assertIn("has not been validated", handle.read())

    def test_table_csv_and_xlsx(self):
        with tempfile.TemporaryDirectory() as directory:
            source = os.path.join(directory, "table.pdf")
            self._table_pdf(source)
            csv_dir = os.path.join(directory, "csv")
            result = run_helper(
                "tables.py",
                {
                    "input": source,
                    "output_dir": csv_dir,
                    "pages": "1",
                    "format": "csv",
                    "min_rows": 2,
                    "min_columns": 2,
                },
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            csv_files = os.listdir(csv_dir)
            self.assertEqual(len(csv_files), 1)
            with open(os.path.join(csv_dir, csv_files[0]), encoding="utf-8") as handle:
                text = handle.read()
            self.assertIn("Ion Pop", text)
            self.assertIn("'=SUM(A1:A2)", text)

            xlsx_dir = os.path.join(directory, "xlsx")
            result = run_helper(
                "tables.py",
                {
                    "input": source,
                    "output_dir": xlsx_dir,
                    "pages": "1",
                    "format": "xlsx",
                },
                env={**os.environ, "SOURCE_DATE_EPOCH": "0"},
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            workbook = os.path.join(xlsx_dir, "tables.xlsx")
            with zipfile.ZipFile(workbook) as archive:
                self.assertIn("xl/workbook.xml", archive.namelist())
                sheet = archive.read("xl/worksheets/sheet1.xml").decode("utf-8")
                self.assertIn("Ion Pop", sheet)
                self.assertIn('t="inlineStr"', sheet)
                self.assertIn(">=SUM(A1:A2)<", sheet)
                self.assertNotIn("<f>", sheet)


def shutil_which(name):
    from shutil import which

    return which(name)


if __name__ == "__main__":
    unittest.main()
