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
| Annotation preservation intent | web annotation helpers | `desktop/resources/helpers/annotations.py` (supported edits and appearance streams, preserves unknown dicts) |
| Fixture intent | web test fixtures | synthetic PDFs from `desktop/tests/fixtures/generate.py` |
| OCR pipeline | web OCR/ocr helpers | `desktop/resources/helpers/ocr.py` (OCRmyPDF, bounded modes) |
| Office conversion | web conversion helpers | `desktop/resources/helpers/office_to_pdf.py`, `pdf_to_docx.py` (isolated LibreOffice profile) |
| Table extraction | `tools/tables.py` | `desktop/resources/helpers/tables.py` (CSV/XLSX, no formula execution) |
| PDF/A conversion | `tools/pdfa.py` | `desktop/resources/helpers/pdfa.py` (conversion and validation reported separately) |
| Forms and sanitization | `tools/form_fields.py`, `tools/secure.py` | `desktop/resources/helpers/form_fields.py`, `secure.py` |
| Redaction | `tools/redact.py` | `desktop/resources/helpers/redact.py` (rasterization trade-off documented) |
| Imposition | `tools/impose.py` | `desktop/resources/helpers/impose.py` |
| Attachments and inspection | `tools/attachments.py`, `tools/pdfinspect.py` | `desktop/resources/helpers/attachments.py`, `pdfinspect.py` |
| Visual comparison | `tools/visualdiff.py` | `desktop/resources/helpers/visualdiff.py` |
| Text comparison | web text-diff behavior | `desktop/resources/helpers/compare_text.py` (bounded line diff and reports) |
| Workflow semantics | `backend/src/core/workflow_spec.*`, `workflows.*`, worker `do_workflow` | `desktop/src/workflow/Workflow.*`, `WorkflowExecutor.*` (native SQLite/Qt, no PostgreSQL/Drogon) |
| Batch semantics | web worker `do_batch` | `desktop/src/workflow/BatchExecutor.*` (bounded queue, partial success, sanitized retry data) |
| Reconstruction | Poppler word boxes, desktop-specific adaptation | `desktop/resources/helpers/reconstruct.py` |
| Image placement handling | PDF content-stream/resource behavior | `desktop/resources/helpers/images.py` (direct placement subset) |

## Deliberate differences

- The desktop product is C++23/Qt 6; it does not import the web Python worker.
- Project-scoped helpers (`pikepdf`, `reportlab`) are optional and discovered at
  runtime; they are not global dependencies.
- Native text editing is a supported subset implemented by editing text
  operators. It is not advertised as universal PDF text editing.
- Flowing-document editing is a separate explicit creation mode based on
  `QTextDocument`; opened PDFs are not automatically reconstructed.
- Advanced document tools are invoked through a generic desktop `DocumentTool`
  operation. The copied helper scripts keep their standard JSON stdin/stdout
  contracts and are executed by the project helper interpreter; the web worker
  and HTTP API are not imported.
- Copied helper scripts were adapted for bounded outputs, isolated profiles,
  local path confinement and desktop error reporting. Their algorithms remain
  traceable to the web implementation.

## Behavioral corrections preserved

- Rotated pages: view rotation is independent from page rotation; overlays and
  annotations convert through oriented coordinates and page user space.
- CropBox offsets and non-zero MediaBox origins are preserved.
- Output publication never overwrites an existing file.
- Cancellation is checked between stages and while tools run.
- Unicode paths are passed as byte-encoded arguments, not through a shell.
- Unsupported annotations and AcroForm widgets are not removed.
