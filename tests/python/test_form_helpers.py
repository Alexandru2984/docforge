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

    def test_inherited_list_exports_values_and_flattens_visible_choices(self):
        from PIL import Image, ImageChops
        import pikepdf

        with tempfile.TemporaryDirectory() as directory:
            source, hierarchy, filled, flat = (
                os.path.join(directory, name + ".pdf")
                for name in ("source", "hierarchy", "filled", "flat")
            )
            self._form(source)
            choices = [["clj", "Cluj"], ["buc", "București"], ["tms", "Timișoara"]]
            with pikepdf.open(source) as pdf:
                fields = pdf.Root.AcroForm.Fields
                index = next(i for i, field in enumerate(fields) if str(field.T) == "city")
                widget = fields[index]
                widget.T = "city"
                widget.Rect = [40, 175, 240, 230]
                parent = pdf.make_indirect(pikepdf.Dictionary(
                    T="trip", FT=pikepdf.Name("/Ch"), Ff=1 << 21,
                    Opt=pikepdf.Array(choices), Kids=pikepdf.Array([widget]),
                ))
                widget.Parent = parent
                for key in ("/FT", "/Ff", "/Opt", "/V", "/I"):
                    if key in widget:
                        del widget[key]
                fields[index] = parent
                pdf.save(hierarchy)

            for value in (["does-not-exist"], ["clj", 2]):
                invalid = run_helper("secure.py", {
                    "input": hierarchy, "output": filled, "values": {"trip.city": value},
                }, ["fill_forms"])
                self.assertNotEqual(invalid.returncode, 0)
            result = run_helper("secure.py", {
                "input": hierarchy, "output": filled, "values": {"trip.city": ["Timișoara", "clj"]},
            }, ["fill_forms"])
            self.assertEqual(result.returncode, 0, result.stdout)
            with pikepdf.open(filled) as pdf:
                parent = next(field for field in pdf.Root.AcroForm.Fields if str(field.T) == "trip")
                self.assertEqual([str(item) for item in parent.Kids[0].V], ["clj", "tms"])
                self.assertEqual(list(parent.Kids[0].I), [0, 2])

            inspected = subprocess.check_output(
                [sys.executable, os.path.join(TOOLS, "pdfinspect.py"), filled],
                text=True, timeout=30,
            )
            metadata = next(field for field in json.loads(inspected)["form_fields"]
                            if field["name"] == "trip.city")
            self.assertTrue(metadata["multi_select"])
            self.assertEqual(metadata["selected_values"], ["clj", "tms"])
            self.assertEqual(metadata["choices"][2], {"value": "tms", "label": "Timișoara"})
            result = run_helper("secure.py", {"input": filled, "output": flat}, ["flatten_forms"])
            self.assertEqual(result.returncode, 0, result.stdout)
            text = subprocess.check_output(["pdftotext", flat, "-"], text=True, timeout=30)
            for _, label in choices:
                self.assertIn(label, text)
            for name, path in (("filled", filled), ("flat", flat)):
                subprocess.run(
                    ["pdftoppm", "-r", "72", "-png", "-singlefile", path, os.path.join(directory, name)],
                    check=True, capture_output=True, timeout=30,
                )
            with (Image.open(os.path.join(directory, "filled.png")) as before,
                  Image.open(os.path.join(directory, "flat.png")) as after):
                box = (40, 170, 240, 225)
                self.assertIsNone(ImageChops.difference(before.crop(box), after.crop(box)).getbbox())
                self.assertLess(after.getpixel((190, 177))[0], 100)
                self.assertGreater(after.getpixel((190, 192))[0], 200)
                self.assertLess(after.getpixel((190, 205))[0], 100)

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

    def test_radio_selection_appears_and_survives_flattening(self):
        from PIL import Image, ImageChops
        import pikepdf

        with tempfile.TemporaryDirectory() as directory:
            source, filled, flat = (
                os.path.join(directory, name + ".pdf") for name in ("source", "filled", "flat")
            )
            self._form(source)
            result = run_helper("secure.py", {
                "input": source, "output": filled, "values": {"color": "blue"},
            }, ["fill_forms"])
            self.assertEqual(result.returncode, 0, result.stdout)
            with pikepdf.open(filled) as pdf:
                radio = next(field for field in pdf.Root.AcroForm.Fields if str(field.T) == "color")
                self.assertEqual(str(radio.V), "/blue")
                self.assertEqual([str(widget.AS) for widget in radio.Kids], ["/Off", "/blue"])
            result = run_helper("secure.py", {"input": filled, "output": flat}, ["flatten_forms"])
            self.assertEqual(result.returncode, 0, result.stdout)
            for name, path in (("filled", filled), ("flat", flat)):
                prefix = os.path.join(directory, name)
                subprocess.run(["pdftoppm", "-r", "72", "-png", "-singlefile", path, prefix],
                               check=True, capture_output=True, timeout=30)
            with (Image.open(os.path.join(directory, "filled.png")) as filled_image,
                  Image.open(os.path.join(directory, "flat.png")) as flat_image):
                region = (40, 140, 101, 161)
                self.assertIsNone(ImageChops.difference(
                    filled_image.crop(region), flat_image.crop(region)
                ).getbbox())
                self.assertGreater(sum(flat_image.getpixel((50, 150))), 600)
                self.assertLess(sum(flat_image.getpixel((90, 150))), 150)

    def test_inspection_and_fill_honor_hierarchical_properties(self):
        import pikepdf

        with tempfile.TemporaryDirectory() as directory:
            source, hierarchy, filled = (
                os.path.join(directory, name + ".pdf") for name in ("source", "hierarchy", "filled")
            )
            self._form(source)
            with pikepdf.open(source) as pdf:
                fields = pdf.Root.AcroForm.Fields
                child = fields[0]
                child.T = "name"
                parent = pdf.make_indirect(pikepdf.Dictionary(
                    T="person", FT=pikepdf.Name("/Tx"), Ff=4098, MaxLen=8, V="Bună",
                    DV="Valoare", Kids=pikepdf.Array([child]),
                ))
                child.Parent = parent
                for key in ("/FT", "/Ff", "/MaxLen", "/V", "/DV"):
                    if key in child:
                        del child[key]
                fields[0] = parent
                pdf.save(hierarchy)
            inspected = subprocess.run(
                [sys.executable, os.path.join(TOOLS, "pdfinspect.py"), hierarchy],
                text=True, capture_output=True, check=True, timeout=30,
            )
            fields = {field["name"]: field for field in json.loads(inspected.stdout)["form_fields"]}
            self.assertNotIn("person", fields)
            name = fields["person.name"]
            self.assertEqual(name["value"], "Bună")
            self.assertEqual(name["default"], "Valoare")
            self.assertEqual(name["max_length"], 8)
            self.assertTrue(name["required"])
            self.assertTrue(name["multiline"])
            for value, error in (("", "field is required"), ("0123456789", "exceeds maximum length")):
                result = run_helper("secure.py", {
                    "input": hierarchy, "output": filled, "values": {"person.name": value},
                }, ["fill_forms"])
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(error, result.stdout)
            result = run_helper("secure.py", {
                "input": hierarchy, "output": filled, "values": {"person.name": "Ștefan"},
            }, ["fill_forms"])
            self.assertEqual(result.returncode, 0, result.stdout)
            with pikepdf.open(filled) as pdf:
                self.assertEqual(str(pdf.Root.AcroForm.Fields[0].Kids[0].V), "Ștefan")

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
