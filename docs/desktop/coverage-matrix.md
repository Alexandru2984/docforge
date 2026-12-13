# Acceptance coverage matrix

Updated 2026-12-13. The 0.6.2 mandatory Linux run covers 25 CTest suites and
258 Qt Test checks, including 208 scenario checks and 50 suite setup and
teardown checks. All passed with zero skips. The run sets
`DOCFORGE_REQUIRE_HELPERS=1`, `DOCFORGE_REQUIRE_ADVANCED=1` and
`DOCFORGE_REQUIRE_VERAPDF=1`. See [independent-review.md](independent-review.md)
for focused fault injection, sanitizer coverage and release limits.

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
| Workflow Studio creation/editing | `tst_workflow::workflowStudioCreatesAndDuplicates`, `validatesStepCompatibility` | Dialog adds a step, validates, saves, duplicates; type-incompatible/multi-output/first-only workflows reject | Native file pickers are not automated |
| Workflow execution/failure | `tst_workflow::executesWorkflowThroughJobManager`, `reportsFailingStep` | OCR→text workflow publishes expected output and history; invalid input reports failing step; source hash unchanged | Long-running cancellation relies on process-group cancellation tests |
| Batch partial success/collisions | `tst_workflow::batchReportsPartialSuccess`, `batchAvoidsOutputCollisions`, `batchDialogPublishes` | One valid + one invalid input yields partial state and only validated output; sentinel output preserved; dialog submits a real batch | Native drag/drop is covered through list logic, not OS drag events |
| Job center/history/retry | `tst_workflow::jobCenterExposesHistory`, `marksInterruptedJobs` | Active/history tabs, search/filter controls, persisted history and interrupted status | Retry UI selection is exercised indirectly |
| Version history/restore | `tst_lifecycle::versionsAndRestore`, `lifecycleDialogs` | Explicit versions, hashes, restore-as-new, duplicate-as-document and dialog version counts | Subjective version UI polish |
| External references | `tst_lifecycle::externalReferencesAreNeverTrashed` | External reference remains in library and unchanged file; trash rejected | None |
| Managed trash/deletion | `tst_lifecycle::trashAndPermanentDeletion`, lifecycle dialogs | Trash/restore document and version; permanent deletion removes only managed files; DB records removed | Trash retention policy is intentionally manual |
| Backup/verify/restore | `tst_lifecycle::backupVerifyAndRestore` | Consistent DB snapshot, manifest hashes, managed files/drafts/workflows/versions, isolated restore DB opens and paths are rewritten; external references remain metadata-only | No live-profile in-place restore |
| veraPDF validation | `tst_documenttools::validatesPdfAWithVeraPdf`, `convertsPdfAWithoutClaimingValidation` | Converted PDF validates PASS; nonconformant source returns FAIL; report saved; availability gated by `DOCFORGE_REQUIRE_VERAPDF` | GPL redistribution decision remains |
| Printing geometry | `tst_printing::printsPageRangeToPdf`, `printsLandscapeAndCopies`, `reportsInvalidRange`, `dialogExposesOptions` | Page range/A4/landscape/custom scale/copies, rendered pixels, invalid range and dialog PDF export | Physical printer behavior is manual |
| Existing image edits | `tst_documenttools::editsExistingImages` | List/extract/replace/transform direct placements; shared flag detected; rect and validity verified; source unchanged | Nested Form XObjects/complex matrices read-only |
| Annotation appearance | `tst_annotationworkflow` | Edited Square gets `/AP /N` stream; widget/AcroForm preservation; Ink accepted by helper | Signature editing remains unsupported |
| Grid/guide snapping | `tst_editoraids` | Grid, guide, page-edge/center and object snapping; unit conversion; ruler/grid/guide state | Guide persistence is session-scoped |
| Reconstruction | `tst_documenttools::reconstructsFlowingDocument` | Word-box reconstruction detects headings/paragraphs and page breaks with warnings | Arbitrary columns/tables/images remain approximate |
| Command palette | `tst_mainwindow::commandPaletteFiltersAndTriggers` | Ctrl+K action, local filtering and callback execution | Subjective palette appearance |
| Main-window basics | `tst_mainwindow`; `tst_editorui::mainWindowEditorMode` | Tabs, search, zoom, language, theme, editor docks, actions, document-tool enablement | Visual taste |
| Visual quality / theme aesthetics | Manual only | - | Intentionally manual |

## Test-suite responsibilities

- Model: `tst_pageselection`, `tst_pageplan`, `tst_viewlayout`, `tst_storage`,
  `tst_editor`, `tst_newdocument`.
- Widget: `tst_pdfview`, `tst_pdftab`, `tst_mainwindow`, `tst_editorui`,
  `tst_libraryworkflow`.
- Integration/workflow: `tst_editorworkflow`, `tst_nativeworkflow`,
  `tst_geometryworkflow`, `tst_organizerworkflow`, `tst_annotationworkflow`,
  `tst_documenttools`, `tst_workflow`, `tst_lifecycle`, `tst_printing`.
- Independent output: `tst_processing`, `tst_editorexport`,
  `tst_annotationworkflow`, `tst_geometryworkflow`, `tst_newdocument`,
  `tst_documenttools`, `tst_workflow`, `tst_lifecycle`, `tst_printing`.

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
- Existing image replacement beyond direct simple q/cm/Do placements, nested Form XObjects and complex matrices.
- Fully WYSIWYG paginated flow editing (the current flow editor is continuous with a paginated preview).
- Cryptographic signature trust, integrity and revocation validation.
- PDF/A conformance, which cannot be validated without veraPDF.
- Signature cryptographic trust and revocation.
- OCR accuracy and Office rendering on arbitrary real-world documents.
