# Acceptance coverage matrix

Updated: 2026-12-13. Test counts are for the mandatory helper-enabled run:
20 CTest executables, 157 executed test cases, 157 passed, 0 failed, 0 skipped.

## Manual checklist mapped to automated coverage

| Manual item | Automated coverage | Verified behavior / output assertion | Remaining manual part |
| --- | --- | --- | --- |
| Open a PDF; thumbnails, outline, tabs | `tst_mainwindow` opensDocumentsInTabs; `tst_pdftab` opensDocument/thumbnailsFollowVisibility; `tst_pdfview` rendersPage | Tab/page count, document title, thumbnail visibility, rendered text pixels | Subjective visual polish only |
| Enable Edit PDF; add text/shapes/images | `tst_editorworkflow::completeEditorWorkflow`; `tst_editorui::createsAndMovesObject` | Overlay drag/text/image seams create real objects; exported image is rasterized at the expected page position | Visual taste |
| Move, resize, rotate | `tst_editorworkflow::completeEditorWorkflow` | Mouse drags through selection handles change rect/rotation; handle coordinates are viewport-correct | None |
| Multi-select, grouping, alignment, distribution | `tst_editorworkflow::completeEditorWorkflow`; `tst_editor` groupsAndOrders/alignsAndDistributes | Group ids change/clear; objects share left edge; actions run on real selection | None |
| Layer ordering, locking, visibility | `tst_editorworkflow::completeEditorWorkflow`; `tst_editor` groupsAndOrders | Front action reorders; locked object is not hit-testable; visibility toggles and undo/redo restore it | None |
| Typography, overflow warning, auto-height, Fit text | `tst_editorworkflow::completeEditorWorkflow` | Inspector edits object model; fixed-height overflow label appears; Fit text reduces point size; auto-height grows the box | Visual text rendering only |
| Undo and redo | `tst_editorworkflow`; `tst_editor::undoRedo`; `tst_nativeworkflow::completeNativeTextWorkflow` | Snapshot stack restores objects and text replacements | None |
| Draft autosave, close, reopen | `tst_editorworkflow::editorDraftRecoversObjects`; `tst_nativeworkflow::completeNativeTextWorkflow`; `tst_editorui::editorDraftAutosaves` | Draft file/DB record exists; second window recovers objects, formatting, groups, native replacement | None |
| Export through the app and reopen | `tst_editorworkflow::completeEditorWorkflow`; `tst_nativeworkflow` | MainWindow submits the real job; qpdf checks output; reopened tab has correct pages; source hash unchanged | None |
| Native text detection and edit | `tst_nativeworkflow::completeNativeTextWorkflow`; `tst_editorui::editsNativeTextInPlace`; `tst_editorexport::detectsNativeTextRuns` | Supported run is editable; inline edit creates a replacement | None |
| Native export text correctness | `tst_nativeworkflow`; `tst_editorexport::replacesNativeText` | New text extractable; old text absent; other pages/lines intact; qpdf valid | None |
| Unsupported text/font/encoding | `tst_nativeworkflow::rejectsUnsupportedUnicode`, `unsupportedFontStaysReadOnly` | Unicode in WinAnsi fails explicitly; unsupported font run is read-only and does not open the inline editor | None |
| Geometry across zoom/resize/crop/rotation/origins/mixed sizes | `tst_geometryworkflow` (all four cases); `tst_editorexport` overlay cases | Stored page rects unchanged by zoom/resize; exported pixels land at expected centered coordinates on rotated, cropped and 300×300 pages | None |
| Organizer multi-source workflow | `tst_organizerworkflow::completeOrganizerWorkflow`; `tst_editorui::organizerDraftLoads`; `tst_libraryworkflow::completeLibraryAndDraftWorkflow` | Source pages load, rotate, duplicate, remove, crop, blank insert, move, undo/redo; exported order/sizes/text verified; draft reload equals plan; MainWindow organizer-draft recovery opens the plan | Subjective thumbnail appearance |
| Library import/reference/tags/collections/favorites/search/filter/open/remove/missing | `tst_libraryworkflow::completeLibraryAndDraftWorkflow`; `tst_editorui::libraryWidgetShowsItems`; `tst_storage::storesLibraryItems` | Managed copy exists in app data; original preserved; filters change row count; app opens the managed copy in a tab; missing row detected; removal behavior verified; DB persists | None |
| Editor/organizer draft recovery and source-change detection | `tst_editorworkflow::editorDraftRecoversObjects`; `tst_nativeworkflow`; `tst_organizerworkflow`; `tst_libraryworkflow` (`draftSourceMatches`); `tst_storage::storesDrafts` | Recovered state equals saved state; modified source reports mismatch; drafts retained | The modal warning text itself is not asserted |
| Flowing document creation, formatting, image, table, margins, pagination | `tst_newdocument` (4 cases) | Romanian text extractable; page count paginates; A5 landscape size; image pixels present; qpdf valid | Typography aesthetics |
| Native annotation creation and preservation | `tst_annotationworkflow`; `tst_editorexport::addsNativeAnnotations` | qpdf sees new Square/Highlight/Text annotations; existing Widget and AcroForm field survive; page text intact | External viewer appearance |
| Main-window basics | `tst_mainwindow`; `tst_editorui::mainWindowEditorMode` | Tabs, search, zoom, language, theme, editor docks, actions | Visual taste |
| Visual quality / theme aesthetics | Manual only | - | Intentionally manual |

## Test-suite responsibilities

- Model: `tst_pageselection`, `tst_pageplan`, `tst_viewlayout`, `tst_storage`,
  `tst_editor`, `tst_newdocument`.
- Widget: `tst_pdfview`, `tst_pdftab`, `tst_mainwindow`, `tst_editorui`,
  `tst_libraryworkflow`.
- Integration/workflow: `tst_editorworkflow`, `tst_nativeworkflow`,
  `tst_geometryworkflow`, `tst_organizerworkflow`, `tst_annotationworkflow`.
- Independent output: `tst_processing`, `tst_editorexport`,
  `tst_annotationworkflow`, `tst_geometryworkflow`, `tst_newdocument`.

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
- Direct editing of existing annotations, which is not implemented.
