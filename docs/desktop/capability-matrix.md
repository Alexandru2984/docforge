# Capability matrix

Updated: 2026-12-13

This matrix distinguishes implemented and locally verified behavior from
capabilities that remain partial or unimplemented. It does not replace the
test-level evidence in `coverage-matrix.md`.

| Area | Status | Verified boundary |
| --- | --- | --- |
| Native PDF viewer and tabs | Implemented | Rendering, selection, search, links, outline, thumbnails, rotation |
| Overlay editor | Implemented | Text, shapes, images, ink, highlights, stamps, groups, undo/redo, drafts |
| Native PDF text replacement | Partial | Simple fonts/ToUnicode, Type0 Identity-H existing subsets, uniform multi-run lines and rotated runs; new glyph embedding and mixed formats remain read-only |
| Flowing documents | Partial | Rich text, images, tables, headers/footers, page numbers, page breaks, preview and PDF export; editing remains continuous rather than fully WYSIWYG paginated |
| Organizer, library, drafts | Implemented | Multi-source plans, library copies/references, tags/collections, draft recovery |
| Native annotations | Partial | Create/edit Square, Text, Highlight, Underline, Line and Ink with appearance streams; FreeText and signature editing are not implemented |
| Document tools | Implemented | OCR, Office→PDF, PDF→DOCX, tables, PDF/A, forms, redaction, comparison, imposition, encryption/decryption, sanitization, attachments and technical inspection |
| Workflow Studio | Implemented | Saved workflows, templates, ordered steps, each/combined modes, type validation, execution, failure detail and cancellation boundary |
| Batch processing | Implemented | Files/folders/drag list, duplicate detection, naming patterns, partial success, per-item errors, ZIP output and retry eligibility |
| Job center/history | Implemented | Active/recent and persisted history, search/filter, details, retry for workflow/batch and interrupted recovery |
| Versions and trash | Implemented | Explicit managed-document versions, compare, restore-as-new, duplicate, trash/restore/permanent deletion; external refs excluded |
| Backup/restore | Implemented with limitation | Consistent SQLite snapshot, manifest/hashes, isolated verified restore; no in-place live-profile swap |
| PDF/A validation | Implemented | Project-scoped official veraPDF 1.30.4, independent PASS/FAIL reports; conversion and conformance remain separate |
| Printing | Implemented with limitation | Native preview/dialog and print-ready PDF geometry; physical printer behavior is platform/manual |
| Existing image editing | Partial | Direct simple q/cm/Do placements: list, extract, replace, move/resize/rotate; nested Form XObjects/complex matrices read-only |
| Rulers/grid/guides/snapping | Partial | Rulers, grid, guides, page/object snapping and units; guide persistence is session-scoped |
| Reconstruction | Partial | Word-box paragraph grouping and heading detection with warnings; exact layout/images/columns/tables not preserved |
| Command palette | Implemented | Ctrl+K over real actions, recents, workflows and settings |
| Signature verification | Structural only | Presence, coverage and modification warnings; cryptographic trust/revocation not validated |
| Connected mode, cloud sync, production integration | Not implemented | Explicitly out of current scope |
| Windows/macOS runtime | Not verified | Not built/tested here |
