# Acceptance coverage matrix

Updated: 2026-12-13. Test counts are for the mandatory helper-enabled run:
21 CTest executables, 193 executed test cases, 193 passed, 0 failed, 0 skipped.
0.5 Desktop CI run 49052347107 passed 21/21 suites with no skips and
`DOCFORGE_REQUIRE_ADVANCED=1`; the 0.4 run 49044086847 passed 20/20.

## Manual checklist mapped to automated coverage

| Manual item | Automated coverage | Verified behavior / output assertion | Remaining manual part |
| --- | --- | --- | --- |
| Open a PDF; thumbnails, outline, tabs | `tst_mainwindow` opensDocumentsInTabs; `tst_pdftab` opensDocument/thumbnailsFollowVisibility; `tst_pdfview` rendersPage | Tab/page count, document title, thumbnail visibility, rendered text pixels | Subjective visual polish only |
| Enable Edit PDF; add text/shapes/images | `tst_editorworkflow::completeEditorWorkflow`; `tst_editorui::createsAndMovesObject` | Overlay drag/text/image seams create real objects; exported image is rasterized at the expected page position | Visual taste |
| Move, resize, rotate | `tst_editorworkflow::completeEditorWorkflow` | Mouse drags through selection handles change rect/rotation; handle coordinates are viewport-correct | None |
| Multi-select, grouping, alignment, distribution | `tst_editorworkflow::completeEditorWorkflow`; `tst_editor` groupsAndOrders/alignsAndDistributes | Group ids change/clear; objects share left edge; actions run on real selection | None |
| Layer ordering, locking, visibility | `tst_editorworkflow::completeEditorWorkflow`; `tst_editor` groupsAndOrders | Front action reorders; locked object is not hit-testable; visibility toggles and undo/redo restore it | None |
| Typography, overflow warning, auto-height, Fit text | `tst_editorworkflow::completeEditorWorkflow` | Inspector edits object model; fixed-height overflow label appears; Fit text reduces point size; auto-height grows the box | Visual text rendering only |
| Paragraph spacing, indentation, collision warnings | `tst_editorworkflow::collisionAndParagraphLayout` | Paragraph baseline gap and first-line indent match the model; page-edge/overlay collision labels appear and clear; no page content is modified | Existing-content collision is advisory/heuristic |
| Undo and redo | `tst_editorworkflow`; `tst_editor::undoRedo`; `tst_nativeworkflow::completeNativeTextWorkflow` | Snapshot stack restores objects and text replacements | None |
| Draft autosave, close, reopen | `tst_editorworkflow::editorDraftRecoversObjects`; `tst_nativeworkflow::completeNativeTextWorkflow`; `tst_editorui::editorDraftAutosaves` | Draft file/DB record exists; second window recovers objects, formatting, groups, native replacement | None |
| Export through the app and reopen | `tst_editorworkflow::completeEditorWorkflow`; `tst_nativeworkflow` | MainWindow submits the real job; qpdf checks output; reopened tab has correct pages; source hash unchanged | None |
| Native text detection and edit | `tst_nativeworkflow::completeNativeTextWorkflow`; `tst_editorui::editsNativeTextInPlace`; `tst_editorexport::detectsNativeTextRuns` | Supported run is editable; inline edit creates a replacement; rotated run is detected with rotation | None |
| Multi-run and rotated native lines | `tst_editorexport::replacesMultiRunNativeText`, `replacesRotatedNativeText` | Uniform two-operator line is replaced as one line; mixed fonts/sizes stay read-only; rotated text extracts correctly | Mixed-format replacement is intentionally read-only |
| Composite/Unicode fonts | `tst_editorexport::replacesCompositeUnicodeText` | Type0/TrueType ToUnicode text with Romanian diacritics is replaced; missing glyph rejects explicitly; second line remains | New glyph embedding outside the subset is not implemented |
| Native export text correctness | `tst_nativeworkflow`; `tst_editorexport::replacesNativeText` | New text extractable; old text absent; other pages/lines intact; qpdf valid | None |
| Unsupported text/font/encoding | `tst_nativeworkflow::rejectsUnsupportedUnicode`, `unsupportedFontStaysReadOnly` | Unicode in WinAnsi fails explicitly; unsupported font run is read-only and does not open the inline editor | None |
| Geometry across zoom/resize/crop/rotation/origins/mixed sizes | `tst_geometryworkflow` (all four cases); `tst_editorexport` overlay cases | Stored page rects unchanged by zoom/resize; exported pixels land at expected centered coordinates on rotated, cropped and 300×300 pages | None |
| Organizer multi-source workflow | `tst_organizerworkflow::completeOrganizerWorkflow`; `tst_editorui::organizerDraftLoads`; `tst_libraryworkflow::completeLibraryAndDraftWorkflow` | Source pages load, rotate, duplicate, remove, crop, blank insert, move, undo/redo; exported order/sizes/text verified; draft reload equals plan; MainWindow organizer-draft recovery opens the plan | Subjective thumbnail appearance |
| Library import/reference/tags/collections/favorites/search/filter/open/remove/missing | `tst_libraryworkflow::completeLibraryAndDraftWorkflow`; `tst_editorui::libraryWidgetShowsItems`; `tst_storage::storesLibraryItems` | Managed copy exists in app data; original preserved; filters change row count; app opens the managed copy in a tab; missing row detected; removal behavior verified; DB persists | None |
| Editor/organizer draft recovery and source-change detection | `tst_editorworkflow::editorDraftRecoversObjects`; `tst_nativeworkflow`; `tst_organizerworkflow`; `tst_libraryworkflow` (`draftSourceMatches`); `tst_storage::storesDrafts` | Recovered state equals saved state; modified source reports mismatch; drafts retained | The modal warning text itself is not asserted |
| Flowing document creation, formatting, image, table, margins, pagination | `tst_newdocument` (8 cases) | Romanian text extractable; page count paginates both up and down; A5 landscape size; image pixels present; qpdf valid | Typography aesthetics |
| Headers, footers, page numbers | `tst_newdocument::headersFootersAndPageNumbers`, `skipsFirstPageHeader` | Header/footer text extracts on expected pages; `{page}`/`{pages}` show start number and total; first-page suppression works | Third-party font metrics |
| Page breaks and flow drafts | `tst_newdocument::explicitPageBreak`, `flowDraftRoundTrip` | Explicit break creates a second page with its text; flow HTML/page/header/footer state round-trips and exports | Continuous editor is not fully WYSIWYG |
| Native annotation creation and preservation | `tst_annotationworkflow`; `tst_editorexport::addsNativeAnnotations` | qpdf sees new Square/Highlight/Text annotations; existing Widget and AcroForm field survive; page text intact | External viewer appearance |
| Existing annotation edit/delete | `tst_annotationworkflow::addsAndPreservesAnnotations` | Manager lists annotations, edits square geometry/contents/opacity, deletes only the square, and preserves the Widget/AcroForm field | FreeText/Ink/signature editing not implemented |
| Draft compatibility | `tst_editor::loadsLegacyDraftWithoutNewFields`; `tst_newdocument::flowDraftRoundTrip` | Legacy drafts load with defaults and instruction fallback; future versions reject; flow draft round-trips | - |
| Local OCR | `tst_documenttools::performsLocalOcr` | Synthetic scan becomes searchable; QPdfDocument/sidecar recover the heading and year; source hash unchanged | OCR accuracy on arbitrary scans |
| Office to PDF | `tst_documenttools::convertsOfficeToPdf` | DOCX converts through an isolated LibreOffice profile; heading and Romanian diacritics extract; qpdf valid | Authoring-app rendering differences |
| PDF to editable DOCX | `tst_documenttools::convertsPdfToDocx` | Valid DOCX package; `word/document.xml` contains source headings and paragraph markup | Layout fidelity is best-effort |
| Table extraction | `tst_documenttools::extractsTables` | CSV/XLSX cells match the synthetic table; literal `=SUM` is not a formula | Complex merged/scanned tables |
| PDF/A conversion | `tst_documenttools::convertsPdfAWithoutClaimingValidation` | qpdf valid; XMP declares the profile; report states validation unavailable | veraPDF conformance remains unverified |
| Form fill/flatten | `tst_documenttools::fillsAndFlattensForms`, `fillsTypedFormFields`, `fillsFormsThroughDialog` | Text, checkbox and choice values written through helper and dialog job; read-only, required and invalid-choice values rejected; flatten removes AcroForm and Widgets; rendered text remains | Signature fields are preserved, not signed |
| Redaction | `tst_documenttools::redactsTerms` | Selected heading absent; later page intact; qpdf valid; source hash unchanged | Affected pages are rasterized; not forensic erasure |
| Sanitization | `tst_documenttools::sanitizesSensitiveStructures` | Info/XMP, OpenAction, AA, AF, Names, Perms, Outlines, AcroForm and Widgets removed; text remains | Unaffected hidden content outside tested keys is not exhaustively audited |
| Text/visual comparison | `tst_documenttools::comparesTextDocuments`, `comparesVisualDocuments` | Machine-readable JSON and HTML reports; identical/changed detection; visual reports written | Comparison is an aid, not semantic certification |
| N-up and booklet | `tst_documenttools::imposesNup`, `imposesBooklet` | N-up sheet size/page count; booklet front/back text order | Printer margin expectations are manual |
| Encryption/decryption | `tst_documenttools::encryptsAndDecrypts` | qpdf reports encryption; decrypted copy extracts original text | Certificate encryption not implemented |
| Attachment extraction | `tst_documenttools::extractsAttachments` | Embedded text file extracted with expected content | Adding attachments not implemented |
| Technical inspector | `tst_documenttools::inspectsTechnicalStructure` | Async inspection reports pages, version, fonts, form field and dialog sections | Not a PDF/X or eIDAS conformance verdict |
| Non-overwriting publication | `tst_documenttools::avoidsOverwritingExistingOutputs` | Existing sentinel file preserved; job publishes a new validated file | None |
| Document tool job publication | `tst_documenttools::publishesThroughDocumentToolsDialog` | Real dialog submits a PDF/A job; job succeeds and status updates | Native file pickers are not automated |
| Main-window basics | `tst_mainwindow`; `tst_editorui::mainWindowEditorMode` | Tabs, search, zoom, language, theme, editor docks, actions, document-tool enablement | Visual taste |
| Visual quality / theme aesthetics | Manual only | - | Intentionally manual |

## Test-suite responsibilities

- Model: `tst_pageselection`, `tst_pageplan`, `tst_viewlayout`, `tst_storage`,
  `tst_editor`, `tst_newdocument`.
- Widget: `tst_pdfview`, `tst_pdftab`, `tst_mainwindow`, `tst_editorui`,
  `tst_libraryworkflow`.
- Integration/workflow: `tst_editorworkflow`, `tst_nativeworkflow`,
  `tst_geometryworkflow`, `tst_organizerworkflow`, `tst_annotationworkflow`,
  `tst_documenttools`.
- Independent output: `tst_processing`, `tst_editorexport`,
  `tst_annotationworkflow`, `tst_geometryworkflow`, `tst_newdocument`,
  `tst_documenttools`.

## Mandatory dependency policy

Desktop CI installs the project `.venv` and sets `DOCFORGE_REQUIRE_HELPERS=1`.
Helper-dependent acceptance tests fail instead of skipping in that job. The
full run reports 0 skipped cases. A minimal-dependency developer run may skip
helper suites only when that variable is unset, and is not counted as
full-capability verification.

## Genuine remaining manual checks

- Subjective visual design and theme aesthetics.
- Exact appearance of annotations/overlays in third-party readers.
- Windows/macOS platform behavior (not built here).
- Fidelity of approximate PDF-to-flowing reconstruction on arbitrary complex
  documents.
- Existing PDF image object replacement, rulers/guides/snapping and configurable units, which are not implemented.
- Fully WYSIWYG paginated flow editing (the current flow editor is continuous with a paginated preview).
- PDF/A conformance, which cannot be validated without veraPDF.
- Signature cryptographic trust and revocation.
- OCR accuracy and Office rendering on arbitrary real-world documents.
