from contextlib import redirect_stdout
import importlib.util
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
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

    def test_scanned_page_reconstructs_editable_docx_text(self):
        from PIL import Image, ImageDraw, ImageFont
        from xml.etree import ElementTree

        if not (shutil_which("soffice") and shutil_which("ocrmypdf")):
            self.skipTest("LibreOffice and OCRmyPDF are required")
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "scan.pdf"
            output = Path(directory) / "editable.docx"
            image = Image.new("RGB", (1100, 360), "white")
            font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 55)
            ImageDraw.Draw(image).text((60, 120), "Editable scanned contract", fill="black", font=font)
            image.save(source, resolution=150)
            scan_layer = subprocess.check_output(["pdftotext", source, "-"], text=True, timeout=15)
            self.assertFalse(scan_layer.strip())
            result = run_helper("pdf_to_docx.py", {"input": str(source), "output": str(output), "mode": "ocr"})
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            with zipfile.ZipFile(output) as archive:
                root = ElementTree.fromstring(archive.read("word/document.xml"))
                ns = {"w": "http://schemas.openxmlformats.org/wordprocessingml/2006/main"}
                text = " ".join(node.text or "" for node in root.findall(".//w:t", ns))
                self.assertIn("Editable scanned contract", text)
                self.assertFalse(root.findall(".//w:drawing", ns))

    def test_best_effort_layout_keeps_text_from_columns_and_table(self):
        from xml.etree import ElementTree
        from reportlab.pdfgen import canvas

        if not shutil_which("soffice"):
            self.skipTest("LibreOffice is not installed")
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "columns.pdf"
            output = Path(directory) / "layout.docx"
            pdf = canvas.Canvas(str(source), pagesize=(480, 350))
            for x, heading in ((30, "Left column"), (265, "Right column")):
                pdf.setFont("Helvetica-Bold", 13)
                pdf.drawString(x, 320, heading)
                pdf.setFont("Helvetica", 10)
                pdf.drawString(x, 295, "Editorial content " + heading.lower())
                pdf.drawString(x, 275, "Second editable line")
            for index, (label, amount) in enumerate((("Item", "Amount"), ("Consulting", "120.50"), ("Review", "55.25"))):
                y = 215 - index * 18
                pdf.drawString(35, y, label)
                pdf.drawString(135, y, amount)
                pdf.line(30, y - 5, 215, y - 5)
            pdf.save()
            result = run_helper("pdf_to_docx.py", {"input": str(source), "output": str(output), "mode": "layout"})
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            with zipfile.ZipFile(output) as archive:
                root = ElementTree.fromstring(archive.read("word/document.xml"))
                ns = {"w": "http://schemas.openxmlformats.org/wordprocessingml/2006/main"}
                text = " ".join(node.text or "" for node in root.findall(".//w:t", ns))
                for phrase in ("Left column", "Right column", "Consulting", "120.50", "55.25"):
                    self.assertIn(phrase, text)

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

    def test_pdfa_timeout_and_failed_validation_never_claim_conformance(self):
        if not shutil_which("gs"):
            self.skipTest("Ghostscript is not installed")
        spec = importlib.util.spec_from_file_location("pdfa_helper", Path(TOOLS) / "pdfa.py")
        helper = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(helper)
        actual_run = helper.run
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "source.pdf"
            self._pdf(str(source))
            for status in ("timed_out", "failed"):
                with self.subTest(status=status):
                    output = Path(directory) / f"{status}.pdf"
                    report = Path(directory) / f"{status}.txt"
                    request = {"input": str(source), "output": str(output), "report": str(report)}

                    def run(argv, timeout):
                        if argv[0] == "gs":
                            return actual_run(argv, timeout=timeout)
                        if status == "timed_out":
                            raise subprocess.TimeoutExpired(argv, timeout)
                        return subprocess.CompletedProcess(argv, 1, "FAIL synthetic conformance rule\n", "")

                    captured = io.StringIO()
                    with (patch.object(helper, "validator_version", return_value="veraPDF test"),
                          patch.object(helper, "run", side_effect=run),
                          patch("sys.stdin", io.StringIO(json.dumps(request))),
                          redirect_stdout(captured)):
                        self.assertEqual(helper.main(), 0)
                    result = json.loads(captured.getvalue())
                    self.assertEqual(result["conversion"], "succeeded")
                    self.assertEqual(result["validation"], status)
                    self.assertNotIn("validated_profile", result)
                    self.assertTrue(output.is_file())
                    expected = "No conformance result" if status == "timed_out" else "FAIL synthetic"
                    self.assertIn(expected, report.read_text(encoding="utf-8"))

    def test_pdfa_rejects_encrypted_input_and_verapdf_rejects_false_metadata(self):
        import pikepdf

        if not shutil_which("gs"):
            self.skipTest("Ghostscript is not installed")
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "source.pdf"
            encrypted = Path(directory) / "encrypted.pdf"
            declared = Path(directory) / "declared.pdf"
            output = Path(directory) / "output.pdf"
            self._pdf(str(source))
            with pikepdf.open(source) as pdf:
                pdf.save(encrypted, encryption=pikepdf.Encryption(owner="fixture-owner", user="fixture-user"))
                with pdf.open_metadata(set_pikepdf_as_editor=False) as metadata:
                    metadata["pdfaid:part"] = "2"
                    metadata["pdfaid:conformance"] = "B"
                pdf.save(declared)
            result = run_helper("pdfa.py", {"input": str(encrypted), "output": str(output)})
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(json.loads(result.stdout)["error"], "pdfa_failed")
            validator = Path(os.getenv("DOCFORGE_VERAPDF", "/opt/docforge/verapdf/verapdf"))
            if not validator.is_file():
                self.assertNotIn("DOCFORGE_VERAPDF", os.environ)
                self.skipTest("veraPDF is not installed")
            result = subprocess.run(
                [validator, "-f", "2b", "--format", "text", declared],
                text=True, capture_output=True, timeout=40,
            )
            self.assertRegex(result.stdout, r"(?m)^FAIL ")
            self.assertNotRegex(result.stdout, r"(?m)^PASS ")


def shutil_which(name):
    from shutil import which

    return which(name)


if __name__ == "__main__":
    unittest.main()
