# Source reuse from DocForge Web 2.0.0

The desktop product reuses the verified behavior of DocForge Web 2.0.0, not its
runtime or Python environment. The web backend and frontend are not modified.

## Reused as reference

| Area | Web source | Desktop implementation |
| --- | --- | --- |
| Page selection grammar | `backend/src/core/page_plan.cc`, `util.cc` | `desktop/src/core/PageSelection.*` |
| Page plans | `backend/src/core/page_plan.cc` | `desktop/src/core/PagePlan.*` |
| qpdf page operations | `backend/src/worker/processors.cc`, `exec.cc` | `desktop/src/processing/Processor.cpp` |
| Process execution rules | `backend/src/worker/exec.cc` | `desktop/src/processing/ProcessRunner.*` |
| Output validation | backend validators | `qpdf --check` plus independent reader tests |
| Overlay geometry lessons | web rotation/CropBox corrections | `desktop/resources/helpers/pdf_common.py`, `editor_export.py` |
| Annotation preservation intent | web annotation helpers | `desktop/resources/helpers/annotations.py` (append-only, preserves unknown dicts) |
| Fixture intent | web test fixtures | synthetic PDFs from `desktop/tests/fixtures/generate.py` |

## Deliberate differences

- The desktop product is C++23/Qt 6; it does not import the web Python worker.
- Project-scoped helpers (`pikepdf`, `reportlab`) are optional and discovered at
  runtime; they are not global dependencies.
- Native text editing is a supported subset implemented by editing text
  operators. It is not advertised as universal PDF text editing.
- Flowing-document editing is a separate explicit creation mode based on
  `QTextDocument`; opened PDFs are not automatically reconstructed.

## Behavioral corrections preserved

- Rotated pages: view rotation is independent from page rotation; overlays and
  annotations convert through oriented coordinates and page user space.
- CropBox offsets and non-zero MediaBox origins are preserved.
- Output publication never overwrites an existing file.
- Cancellation is checked between stages and while tools run.
- Unicode paths are passed as byte-encoded arguments, not through a shell.
- Unsupported annotations and AcroForm widgets are not removed.
