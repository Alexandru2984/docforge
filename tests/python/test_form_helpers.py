import json
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOLS = os.path.join(ROOT, "tools")


def run_helper(name, payload, args=()):
    return subprocess.run(
        [sys.executable, os.path.join(TOOLS, name), *args],
        input=json.dumps(payload),
        text=True,
        capture_output=True,
        timeout=120,
    )


class FormHelperTests(unittest.TestCase):
    def _form(self, path):
        from reportlab.pdfgen import canvas

        drawing = canvas.Canvas(path, pagesize=(400, 400))
        drawing.acroForm.textfield(
            name="person.name", value="Ion", x=40, y=330, width=300,
            height=30, fontSize=12, forceBorder=True
        )
        drawing.acroForm.checkbox(
            name="agree", checked=True, x=40, y=280, size=20, forceBorder=True
        )
        drawing.acroForm.radio(
            name="color", value="red", selected=True, x=40, y=240,
            size=20, forceBorder=True
        )
        drawing.acroForm.radio(
            name="color", value="blue", selected=False, x=80, y=240,
            size=20, forceBorder=True
        )
        drawing.acroForm.choice(
            name="city", value="Cluj", options=["Bucuresti", "Cluj", "Timisoara"],
            x=40, y=190, width=200, height=30, fontSize=12, forceBorder=True
        )
        drawing.acroForm.textfield(
            name="notes", value="Line one", x=40, y=100, width=300,
            height=70, fontSize=11, fieldFlags="multiline", forceBorder=True
        )
        drawing.showPage()
        drawing.save()

    def test_fill_and_flatten_preserve_unicode_and_remove_interactivity(self):
        with tempfile.TemporaryDirectory() as directory:
            source = os.path.join(directory, "form.pdf")
            filled = os.path.join(directory, "filled.pdf")
            flattened = os.path.join(directory, "flat.pdf")
            self._form(source)
            result = run_helper(
                "secure.py",
                {
                    "input": source,
                    "output": filled,
                    "values": {
                        "person.name": "Ștefan Țurcanu",
                        "agree": True,
                        "color": "blue",
                        "city": "Timisoara",
                        "notes": "Linia unu\nLinia doi",
                    },
                },
                ["fill_forms"],
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            result = run_helper(
                "secure.py", {"input": filled, "output": flattened},
                ["flatten_forms"],
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            text = subprocess.run(
                ["pdftotext", flattened, "-"], text=True, capture_output=True,
                timeout=60
            ).stdout
            self.assertIn("Ștefan Țurcanu", text)
            self.assertIn("Timisoara", text)
            self.assertIn("Linia doi", text)
            import pikepdf

            with pikepdf.open(flattened) as pdf:
                self.assertNotIn("/AcroForm", pdf.Root)
                for page in pdf.pages:
                    for annot in page.obj.get("/Annots", []):
                        self.assertNotEqual(str(annot.get("/Subtype")), "/Widget")

    def test_native_annotation_add_and_delete(self):
        with tempfile.TemporaryDirectory() as directory:
            source = os.path.join(directory, "source.pdf")
            annotated = os.path.join(directory, "annotated.pdf")
            cleaned = os.path.join(directory, "cleaned.pdf")
            self._form(source)
            result = run_helper(
                "annotations.py",
                {
                    "input": source,
                    "output": annotated,
                    "items": [
                        {
                            "page": 1,
                            "type": "highlight",
                            "rect": [40, 240, 300, 260],
                            "color": "#facc15",
                            "contents": "Approved",
                        },
                        {
                            "page": 1,
                            "type": "freetext",
                            "rect": [40, 150, 300, 220],
                            "contents": "Notă Ștefan",
                        },
                    ],
                },
                ["add"],
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            result = subprocess.run(
                [sys.executable, os.path.join(TOOLS, "pdfinspect.py"), annotated],
                text=True, capture_output=True, timeout=120,
            )
            data = json.loads(result.stdout)
            added = [item for item in data["annotations"] if not item["widget"]]
            self.assertGreaterEqual(len(added), 2)
            result = run_helper(
                "annotations.py",
                {
                    "input": annotated,
                    "output": cleaned,
                    "items": [{"page": 1, "index": added[0]["index"]}],
                },
            )
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_invalid_choice_and_unknown_field_are_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            source = os.path.join(directory, "form.pdf")
            output = os.path.join(directory, "out.pdf")
            self._form(source)
            result = run_helper(
                "secure.py",
                {"input": source, "output": output, "values": {"city": "Nope"}},
                ["fill_forms"],
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("not a valid option", result.stdout)
            result = run_helper(
                "secure.py",
                {"input": source, "output": output, "values": {"missing": "x"}},
                ["fill_forms"],
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("unknown form fields", result.stdout)


if __name__ == "__main__":
    unittest.main()
