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

    def test_edit_preserves_native_identity_and_widgets(self):
        import pikepdf

        with tempfile.TemporaryDirectory() as directory:
            source, annotated, edited, cleaned = (
                os.path.join(directory, name + ".pdf")
                for name in ("source", "annotated", "edited", "cleaned")
            )
            self._form(source)
            items = [
                {"page": 1, "type": "square", "rect": [40, 100, 120, 130]},
                {"page": 1, "type": "text", "rect": [140, 110, 150, 125]},
            ]
            result = run_helper("annotations.py", {
                "input": source, "output": annotated, "items": items,
            }, ["add"])
            self.assertEqual(result.returncode, 0, result.stdout)
            with pikepdf.open(annotated) as pdf:
                previous = pdf.pages[0].obj["/Annots"]
                square_index = len(previous) - 2
                square_name = str(previous[square_index]["/NM"])
                widget_count = sum(str(item["/Subtype"]) == "/Widget" for item in previous)
                self.assertGreater(widget_count, 0)
            result = run_helper("annotations.py", {
                "input": annotated, "output": edited, "items": [{
                    **items[0], "index": square_index, "rect": [50, 80, 175, 140],
                    "color": "#2a55f0", "opacity": .4, "contents": "Revizuit: Ștefan",
                }],
            }, ["add"])
            self.assertEqual(result.returncode, 0, result.stdout)
            with pikepdf.open(edited) as pdf:
                existing = pdf.pages[0].obj["/Annots"]
                self.assertEqual(len(existing), square_index + 2)
                square = existing[square_index]
                self.assertEqual(str(square["/NM"]), square_name)
                self.assertEqual(list(square["/Rect"]), [50, 80, 175, 140])
                self.assertEqual(str(square["/Contents"]), "Revizuit: Ștefan")
                self.assertAlmostEqual(float(square["/CA"]), .4)
                self.assertEqual(list(square["/AP"]["/N"]["/BBox"]), [0, 0, 125, 60])
                self.assertIn(b" gs", square["/AP"]["/N"].read_bytes())
            result = run_helper("annotations.py", {
                "input": edited, "output": cleaned,
                "items": [{"page": 1, "index": square_index + offset} for offset in (0, 1)],
            })
            self.assertEqual(result.returncode, 0, result.stdout)
            with pikepdf.open(cleaned) as pdf:
                remaining = pdf.pages[0].obj["/Annots"]
                self.assertEqual(len(remaining), widget_count)
                self.assertTrue(all(str(item["/Subtype"]) == "/Widget" for item in remaining))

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
