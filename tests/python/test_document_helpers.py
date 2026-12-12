import json
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOLS = os.path.join(ROOT, "tools")


def run_helper(name, payload):
    result = subprocess.run(
        [sys.executable, os.path.join(TOOLS, name)],
        input=json.dumps(payload),
        text=True,
        capture_output=True,
        timeout=120,
    )
    return result


class TextDiffTests(unittest.TestCase):
    def _diff(self, left, right):
        with tempfile.TemporaryDirectory() as directory:
            left_path = os.path.join(directory, "left.txt")
            right_path = os.path.join(directory, "right.txt")
            with open(left_path, "w", encoding="utf-8") as handle:
                handle.write(left)
            with open(right_path, "w", encoding="utf-8") as handle:
                handle.write(right)
            result = subprocess.run(
                [sys.executable, os.path.join(TOOLS, "textdiff.py"),
                 left_path, right_path],
                text=True,
                capture_output=True,
                timeout=120,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            return json.loads(result.stdout)

    def test_identical(self):
        data = self._diff("a\nb\nc\n", "a\nb\nc\n")
        self.assertTrue(data["identical"])
        self.assertEqual(data["added"], 0)
        self.assertEqual(data["removed"], 0)
        self.assertEqual(data["changed"], 0)
        self.assertFalse(data["truncated"])

    def test_change_and_partial(self):
        data = self._diff("a\nb\nc\n", "a\nx\nc\n")
        self.assertFalse(data["identical"])
        self.assertEqual(data["changed"], 1)
        self.assertFalse(data["truncated"])
        self.assertEqual(len(data["entries"]), 1)

    def test_comparison_checks_text_beyond_report_excerpt(self):
        prefix = "A" * 550
        data = self._diff(prefix + "left\n", prefix + "right\n")
        self.assertFalse(data["identical"])
        self.assertEqual(data["changed"], 1)
        self.assertLess(len(data["entries"][0]["before"]), len(prefix))

    def test_large_changed_document_keeps_totals(self):
        left = "".join(f"left {index}\n" for index in range(2500))
        right = "".join(f"right {index}\n" for index in range(2500))
        data = self._diff(left, right)
        self.assertEqual(data["left_lines"], 2500)
        self.assertEqual(data["right_lines"], 2500)
        self.assertGreaterEqual(data["changed"], 2500)
        self.assertEqual(len(data["entries"]), 2000)
        self.assertTrue(data["truncated"])


class PdfHelperTests(unittest.TestCase):
    def test_inspection_finds_resources_inside_nested_forms(self):
        from PIL import Image
        import pikepdf
        from reportlab.lib.utils import ImageReader
        from reportlab.pdfbase import pdfmetrics
        from reportlab.pdfbase.ttfonts import TTFont
        from reportlab.pdfgen import canvas

        with tempfile.TemporaryDirectory() as directory:
            raw, source = [os.path.join(directory, name + ".pdf") for name in ("raw", "source")]
            font_path = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
            pdfmetrics.registerFont(TTFont("NestedSans", font_path))
            pdf = canvas.Canvas(raw, pagesize=(300, 240))
            pdf.beginForm("inner")
            pdf.setFont("NestedSans", 14)
            pdf.drawString(40, 190, "Țară și semne")
            pdf.drawImage(ImageReader(Image.new("RGB", (37, 29), "navy")), 45, 80)
            pdf.endForm()
            pdf.beginForm("outer")
            pdf.doForm("inner")
            pdf.endForm()
            pdf.doForm("outer")
            pdf.save()
            with pikepdf.open(raw) as document:
                attachment = pikepdf.AttachedFileSpec(document, b"publication data", mime_type="text/plain")
                document.attachments["data.txt"] = attachment
                attachment.obj["/AFRelationship"] = pikepdf.Name("/Data")
                document.Root.AF = pikepdf.Array([attachment.obj])
                document.save(source)
            result = subprocess.run(
                [sys.executable, os.path.join(TOOLS, "pdfinspect.py"), source],
                text=True, capture_output=True, check=True, timeout=30,
            )
            inspection = json.loads(result.stdout)
            self.assertEqual(inspection["images"], 1)
            self.assertEqual(inspection["max_image_pixels"], 37 * 29)
            self.assertIn("data.txt", inspection["attachments"])
            self.assertTrue(any("DejaVuSans" in font["base_font"] and font["embedded"]
                                for font in inspection["fonts"]))
            text = subprocess.check_output(["pdftotext", source, "-"], text=True, timeout=15)
            self.assertIn("Țară și semne", text)
            extracted = os.path.join(directory, "attachments")
            os.mkdir(extracted)
            result = run_helper("attachments.py", {"input": source, "output_dir": extracted})
            self.assertEqual(result.returncode, 0, result.stdout)
            with open(os.path.join(extracted, "data.txt"), "rb") as attachment:
                self.assertEqual(attachment.read(), b"publication data")

    def test_overlay_tracks_visible_coordinates_on_mixed_page_boxes(self):
        from PIL import Image
        import pikepdf

        with tempfile.TemporaryDirectory() as directory:
            source, flattened, output = [
                os.path.join(directory, name + ".pdf") for name in ("source", "flattened", "output")
            ]
            with pikepdf.Pdf.new() as pdf:
                first = pdf.add_blank_page(page_size=(360, 250))
                first.MediaBox = pikepdf.Array([10, 20, 370, 270])
                first.CropBox = pikepdf.Array([40, 35, 310, 205])
                first.Rotate = 90
                pdf.add_blank_page(page_size=(180, 310))
                pdf.save(source)
            subprocess.run(["qpdf", "--flatten-rotation", source, "--", flattened],
                           capture_output=True, check=True, timeout=30)
            result = run_helper("overlay.py", {
                "input": flattened, "output": output,
                "all": [{"type": "rect", "x": 0.1, "y": 0.2, "w": 0.2, "h": 0.15,
                         "color": "#ff0000", "fill": "#ff0000"}],
            })
            self.assertEqual(result.returncode, 0, result.stdout)
            prefix = os.path.join(directory, "rendered")
            subprocess.run(["pdftoppm", "-r", "72", "-cropbox", "-png", output, prefix],
                           capture_output=True, check=True, timeout=30)
            for page, size in enumerate(((170, 270), (180, 310)), 1):
                with self.subTest(page=page), Image.open(f"{prefix}-{page}.png") as image:
                    self.assertEqual(image.size, size)
                    self.assertEqual(image.getpixel((int(size[0] * 0.2), int(size[1] * 0.25))), (255, 0, 0))
                    self.assertEqual(image.getpixel((int(size[0] * 0.8), int(size[1] * 0.75))), (255, 255, 255))
            with pikepdf.open(output) as pdf, pikepdf.open(flattened) as reference:
                self.assertEqual(list(pdf.pages[0].MediaBox), list(reference.pages[0].MediaBox))
                self.assertEqual(list(pdf.pages[0].CropBox), list(reference.pages[0].CropBox))
            with pikepdf.open(source) as original:
                self.assertEqual(int(original.pages[0].Rotate), 90)

    def test_strip_removes_metadata_and_keeps_attachments(self):
        import pikepdf

        with tempfile.TemporaryDirectory() as directory:
            original, source, output, sanitized = [
                os.path.join(directory, name + ".pdf")
                for name in ("original", "source", "stripped", "sanitized")
            ]
            self._pdf(original, pages=1)
            with pikepdf.open(original) as pdf:
                pdf.docinfo["/Title"] = "Synthetic private metadata"
                pdf.attachments["fixture.txt"] = pikepdf.AttachedFileSpec(
                    pdf, b"fixture attachment", mime_type="text/plain"
                )
                pdf.save(source)
            for operation, target in (("metadata_strip", output), ("sanitize", sanitized)):
                result = subprocess.run(
                    [sys.executable, os.path.join(TOOLS, "secure.py"), operation],
                    input=json.dumps({"input": source, "output": target}),
                    text=True, capture_output=True, timeout=30,
                )
                self.assertEqual(result.returncode, 0, result.stdout)
                with pikepdf.open(target) as pdf:
                    self.assertNotIn("/Info", pdf.trailer)
                    self.assertEqual(len(pdf.pages), 1)
                    self.assertEqual("fixture.txt" in pdf.attachments, operation == "metadata_strip")
            with pikepdf.open(source) as pdf:
                self.assertEqual(str(pdf.docinfo["/Title"]), "Synthetic private metadata")

    def test_watermark_fits_a_small_page_at_zero_degrees(self):
        from PIL import Image
        from reportlab.pdfgen import canvas

        with tempfile.TemporaryDirectory() as directory:
            source = os.path.join(directory, "small.pdf")
            output = os.path.join(directory, "watermarked.pdf")
            drawing = canvas.Canvas(source, pagesize=(160, 110))
            drawing.showPage()
            drawing.save()
            label = "WATERMARKTEST"
            result = run_helper("overlay.py", {
                "input": source, "output": output, "all": [
                    {"type": "watermark", "text": label, "fontSize": 80,
                     "rotation": 0, "opacity": .25, "color": "#000000"},
                ],
            })
            self.assertEqual(result.returncode, 0, result.stdout)
            text = subprocess.check_output(["pdftotext", output, "-"], text=True, timeout=30)
            self.assertIn(label, text)
            prefix = os.path.join(directory, "render")
            subprocess.run(["pdftoppm", "-r", "72", "-png", "-singlefile", output, prefix],
                           check=True, timeout=30)
            with Image.open(prefix + ".png") as image:
                darkest, lightest = image.convert("L").getextrema()
            self.assertLess(darkest, lightest)
            self.assertGreater(darkest, 175)

    def test_redaction_uses_rotated_visible_page_coordinates(self):
        import pikepdf
        from PIL import Image
        from reportlab.pdfgen import canvas

        with tempfile.TemporaryDirectory() as directory:
            original, source, output = [
                os.path.join(directory, name + ".pdf")
                for name in ("original", "source", "redacted")
            ]
            drawing = canvas.Canvas(original, pagesize=(300, 240))
            drawing.setFillColorRGB(1, 0, 0)
            drawing.rect(0, 0, 300, 240, fill=1, stroke=0)
            drawing.setFillColorRGB(0, 1, 0)
            drawing.rect(60, 40, 100, 90, fill=1, stroke=0)
            drawing.setFillColorRGB(0, 0, 0)
            drawing.drawString(75, 65, "Synthetic redaction marker")
            drawing.showPage()
            drawing.save()
            with pikepdf.open(original) as pdf:
                page = pdf.pages[0]
                page.obj["/MediaBox"] = [20, 10, 300, 240]
                page.obj["/CropBox"] = [60, 40, 260, 140]
                page.obj["/Rotate"] = 90
                pdf.save(source)

            def sample(path, prefix):
                subprocess.run(["pdftoppm", "-cropbox", "-r", "72", "-png",
                                "-singlefile", path, prefix], check=True, timeout=30)
                with Image.open(prefix + ".png") as image:
                    self.assertEqual(image.size, (100, 200))
                    return image.getpixel((20, 30)), image.getpixel((60, 160))

            self.assertEqual(sample(source, os.path.join(directory, "before")),
                             ((0, 255, 0), (255, 0, 0)))
            result = run_helper("redact.py", {
                "input": source, "output": output, "dpi": 72,
                "pages": [{"page": 1, "rects": [{"x": .1, "y": .1, "w": .3, "h": .35}]}],
                "terms": ["Synthetic redaction marker"],
            })
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertTrue(json.loads(result.stdout)["verification"]["text_checked"])
            self.assertEqual(sample(output, os.path.join(directory, "after")),
                             ((0, 0, 0), (255, 0, 0)))

    def _pdf(self, path, pages=4):
        from reportlab.lib.pagesizes import A4
        from reportlab.pdfgen import canvas

        pdf = canvas.Canvas(path, pagesize=A4)
        for index in range(1, pages + 1):
            pdf.setFont("Helvetica", 14)
            pdf.drawString(50, 750, f"Helper test page {index}")
            pdf.showPage()
        pdf.save()

    def test_nup_and_booklet_page_counts(self):
        with tempfile.TemporaryDirectory() as directory:
            source = os.path.join(directory, "source.pdf")
            nup = os.path.join(directory, "nup.pdf")
            booklet = os.path.join(directory, "booklet.pdf")
            self._pdf(source)
            result = run_helper(
                "impose.py",
                {"input": source, "output": nup, "mode": "nup",
                 "cols": 2, "rows": 2, "page_size": "a4", "landscape": True},
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            result = run_helper(
                "impose.py",
                {"input": source, "output": booklet, "mode": "booklet",
                 "page_size": "a4", "landscape": True},
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            import pikepdf

            with pikepdf.open(nup) as pdf:
                self.assertEqual(len(pdf.pages), 1)
            with pikepdf.open(booklet) as pdf:
                self.assertEqual(len(pdf.pages), 2)

    def test_organize_order_duplicates_blanks_and_rotation(self):
        with tempfile.TemporaryDirectory() as directory:
            source = os.path.join(directory, "source.pdf")
            output = os.path.join(directory, "organized.pdf")
            self._pdf(source, pages=4)
            result = run_helper(
                "organize.py",
                {
                    "inputs": [source],
                    "output": output,
                    "pages": [
                        {"source": 3, "rotate": 90},
                        {"blank": True},
                        {"source": 1, "crop_left_mm": 10, "crop_right_mm": 10},
                        {"source": 3},
                    ],
                },
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            import pikepdf

            with pikepdf.open(output) as pdf:
                self.assertEqual(len(pdf.pages), 4)
                self.assertEqual(int(pdf.pages[0].obj.get("/Rotate", 0)), 90)
                self.assertEqual(int(pdf.pages[3].obj.get("/Rotate", 0)), 90)
                cropped = pdf.pages[2].cropbox
                original = pdf.pages[2].mediabox
                self.assertLess(
                    float(cropped[2]) - float(cropped[0]),
                    float(original[2]) - float(original[0]),
                )
            text = subprocess.run(
                ["pdftotext", "-layout", output, "-"],
                text=True,
                capture_output=True,
                timeout=60,
            ).stdout
            self.assertLess(text.index("Helper test page 3"), text.index("Helper test page 1"))

    def test_organize_multiple_sources_and_custom_blank(self):
        with tempfile.TemporaryDirectory() as directory:
            first = os.path.join(directory, "first.pdf")
            second = os.path.join(directory, "second.pdf")
            output = os.path.join(directory, "multi.pdf")
            self._pdf(first, pages=2)
            self._pdf(second, pages=3)
            result = run_helper(
                "organize.py",
                {
                    "inputs": [first, second],
                    "output": output,
                    "pages": [
                        {"input": 0, "source": 2, "rotate": 90},
                        {"blank": True, "width_mm": 100, "height_mm": 150},
                        {"input": 1, "source": 3, "crop_top_mm": 5,
                         "crop_bottom_mm": 5},
                    ],
                },
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            import pikepdf

            with pikepdf.open(output) as pdf:
                self.assertEqual(len(pdf.pages), 3)
                self.assertEqual(int(pdf.pages[0].obj.get("/Rotate", 0)), 90)
                self.assertAlmostEqual(float(pdf.pages[1].mediabox[2]), 100 * 72 / 25.4, places=1)
                self.assertAlmostEqual(float(pdf.pages[1].mediabox[3]), 150 * 72 / 25.4, places=1)
                cropped = pdf.pages[2].cropbox
                self.assertLess(float(cropped[3]) - float(cropped[1]), 842)

    def test_organize_rejects_invalid_source(self):
        with tempfile.TemporaryDirectory() as directory:
            source = os.path.join(directory, "source.pdf")
            output = os.path.join(directory, "organized.pdf")
            self._pdf(source, pages=2)
            result = run_helper(
                "organize.py",
                {
                    "inputs": [source],
                    "output": output,
                    "pages": [{"source": 9}],
                },
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("source page", result.stdout)

    def test_crop_and_attachments(self):
        with tempfile.TemporaryDirectory() as directory:
            source = os.path.join(directory, "source.pdf")
            cropped = os.path.join(directory, "cropped.pdf")
            attached = os.path.join(directory, "attached.pdf")
            self._pdf(source, pages=2)
            result = run_helper(
                "crop.py",
                {"input": source, "output": cropped, "margin_mm": 10},
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            import pikepdf

            with pikepdf.open(source) as pdf:
                original = pdf.pages[0].cropbox
            with pikepdf.open(cropped) as pdf:
                page = pdf.pages[0]
                self.assertLess(
                    float(page.cropbox[2]) - float(page.cropbox[0]),
                    float(original[2]) - float(original[0]),
                )
            with pikepdf.open(source) as pdf:
                pdf.attachments["note.txt"] = pikepdf.AttachedFileSpec(
                    pdf, b"attachment", mime_type="text/plain"
                )
                pdf.save(attached)
            target = os.path.join(directory, "files")
            result = run_helper(
                "attachments.py", {"input": attached, "output_dir": target}
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue(os.path.exists(os.path.join(target, "note.txt")))


if __name__ == "__main__":
    unittest.main()
