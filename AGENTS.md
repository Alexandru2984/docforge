# DocForge Desktop — Development Rules

These instructions apply to the entire repository when working on DocForge
Desktop. They do not replace repository documentation under `docs/desktop/`.

## Scope

DocForge Desktop is a native, local-first, cross-platform document processing
application written in C++23 with Qt 6 Widgets. It is built from the same
repository as the stable DocForge Web 2.0.0 application but is an independent
product with an independent version line and an independent build entry point
under `desktop/`.

Supported target platforms: Linux x86-64 (current development and verification
platform), Windows x86-64 and macOS (ARM64, x86-64 where practical). Do not
claim runtime support for a platform that has not actually been built and
tested there.

## Non-negotiable architecture

- The desktop application must build and run without Drogon, PostgreSQL, a
  local HTTP server, a browser shell, Electron, Tauri, CEF or a bundled web UI.
- `desktop/` is an independent CMake project. The web backend must not be
  required to configure, build, test or run the desktop application.
- Local mode is the default and highest priority: no account, no network, no
  telemetry, no automatic uploads.
- Remote/connected mode is optional, explicit and never an automatic fallback.
  A failed local operation must never silently upload a document.
- The existing web application is a verified reference implementation. Reuse
  its algorithms, helpers and fixtures; do not fork or refactor its backend to
  serve the desktop product.

## Visual system

- Keep a central token-based visual system for colors, borders, spacing,
  typography, control heights and states, with deliberately designed light and
  dark palettes.
- Use the native Qt Widgets architecture. Do not replace it with a web shell or
  another GUI framework.
- Icons are original SVG resources rendered through the theme layer. Do not use
  emoji, text glyphs or inconsistent stock icons as primary toolbar artwork.
- Keep the document as the visual focus: compact command areas, collapsible
  panels, persistent workspace state and no permanently empty docks.
- Do not ship controls that only pretend to work. Disabled and unsupported
  states must be explicit.

## Document editing claims

- Overlay objects, native PDF text replacement and flowing-document editing are
  separate capabilities. Never present one as another in the UI or the docs.
- Native text editing is limited to the verified supported subset: simple fonts
  with widths and ToUnicode/known encodings, Type0 Identity-H fonts with an
  existing ToUnicode map, uniform multi-run lines, and rotated text. Mixed
  fonts/sizes, vertical/other CMaps, custom encodings without ToUnicode and
  characters outside the embedded subset stay read-only or are rejected.
- Genuine replacement must alter the PDF text operators; an opaque rectangle plus
  new text is only an overlay. Verify replacement with an independent reader.
- Do not rasterize a whole document to implement ordinary text editing.
- Preserve unsupported annotations, AcroForm widgets, signature fields and
  unrelated page content. Never silently remove document structures.
- Flowing-document mode is explicit. Opened PDFs are not automatically
  reconstructed into a word-processing model.
- Verify preview-to-export geometry with synthetic documents, including
  CropBox, non-zero origins, page rotation, mixed sizes and view zoom.
- Store editor objects in stable oriented page coordinates, never screen pixels.
- Do not claim success from a zero exit code. Validate output with independent
  readers and rasterization.

## Advanced document tools

- OCR, Office conversion, PDF/A conversion, form processing, redaction,
  comparison, imposition, encryption and inspection are local operations. No
  cloud OCR, AI service, external API or upload is permitted.
- Office conversion runs LibreOffice in a task-owned profile with high macro
  security, no document macros, no restore and no lock/default document.
- OCR adds a searchable layer. Force OCR rasterizes pages: it must be explicit,
  warned and never the silent default.
- PDF/A conversion and conformance are separate facts. Do not claim PDF/A
  conformance unless an approved veraPDF build actually validates the output;
  otherwise report validation as unavailable.
- Redaction rasterizes affected pages and removes their original text and
  structure. Never describe it as forensic secure erasure. Verify requested
  terms are absent and state which pages are affected.
- Signature inspection reports structure and coverage only. It is not a
  cryptographic validity, certificate-chain or revocation verdict.
- Table extraction and visual comparison are aids; do not present them as
  semantic reconstruction or pixel-perfect certification.
- Helper-produced secondary files (reports, sidecars, comparisons, tables) use
  the same staging, validation and non-overwriting publication rules as the
  primary output.
- Cancellation and timeouts terminate the whole helper process group so OCR,
  LibreOffice and Ghostscript children do not continue after a canceled job.

## Workflows, batch and local lifecycle

- Workflow steps execute through the existing processor staging, validation and
  publication rules. Bound step counts, operation budgets and input counts.
  Validate output-to-input types between steps; do not pass a non-PDF output to
  a PDF-only step.
- Workflow intermediates are task-owned and removed after the execution. Never
  publish an incomplete workflow as successful; report the failing step.
- Batch failures must not discard unrelated successful outputs. Use explicit
  partial-success reporting and collision-safe publication.
- Do not persist document passwords or secret-bearing command arguments in
  workflow definitions, job details or retry metadata.
- Version history is explicit and only for application-managed documents.
  External references are never moved, overwritten, versioned automatically or
  deleted by lifecycle actions.
- Trash is conservative. Permanent deletion requires an explicit user action and
  must be restricted to identifiable DocForge-managed paths.
- Backup must use a consistent SQLite snapshot, include a manifest with sizes
  and SHA-256 hashes, verify restoration, and restore into an isolated location
  before any explicit live-profile decision. Never copy unrelated external
  documents or credentials.
- Report actual executed, passed, failed and skipped test cases. Do not invent
  performance measurements; record the environment and fixture sizes.

## Professional editor and validation aids

- Existing-image edits must operate on the selected occurrence, not every
  reference to a shared XObject. Unsupported nested or complex placements stay
  read-only.
- Annotation appearance streams must be generated deterministically where
  supported; widgets, signature fields and unsupported annotations remain
  untouched.
- Rulers, grids and guides are editing aids only and must never appear in
  exported documents. Unit changes never change stored document geometry.
- PDF/A conversion and independent validation are separate results. Only claim
  conformance after a passing official validator run; record the exact veraPDF
  version, source and verification. Do not fetch certificate/timestamp URLs.
- Printing and print-ready PDF export require explicit user action. Verify
  geometry with synthetic documents; never send anything automatically to a
  physical printer.
- Signature inspection is structural unless cryptographic verification is
  genuinely implemented. Do not equate cryptographic integrity with trusted
  identity or eIDAS validation.

## Helper runtime

- Python helpers are optional and project-scoped (`desktop/.venv` with pikepdf
  and reportlab), discovered at runtime, or supplied through
  `DOCFORGE_HELPER_PYTHON`.
- Never modify the global Python installation or install unrelated system
  packages. Missing helpers disable only helper-backed features and must be
  reported clearly.
- Helper scripts are embedded resources, extracted to task-owned cache
  directories and run with the same bounded process rules as other tools.
- Helper output is staged, validated, published without overwriting and
  recorded in job history.

## Engineering principle

Always prefer the simplest reliable and maintainable implementation that
satisfies the actual requirements. Do not introduce additional scripts,
frameworks, services, abstractions, configuration layers or architectural
complexity without a demonstrated need.

## Code standards

- C++23, Qt 6 Widgets, CMake (target-based), Ninja.
- RAII and clear ownership. Prefer standard/Qt containers and smart pointers.
- Expensive document work never runs on the GUI thread.
- External tools run through `QProcess` with argument arrays, bounded output,
  explicit working directories, timeouts and cancellation. Never use shell
  interpolation with document-derived data.
- Keep platform-specific code isolated behind small, explicit boundaries.
- Use Qt translation APIs (`tr()`) for every user-visible string.
- Never embed secrets, credentials, production endpoints or personal data.

## Filesystem and data safety

- Never overwrite a source document. Destructive transformations default to a
  new output file.
- Stage outputs on the same filesystem as the destination, validate them, then
  publish atomically. Never mark a job successful before validation.
- Use a task-owned temporary directory and remove only artifacts created by
  that task.
- Use `QStandardPaths` for application data. Do not hardcode Linux paths.
- Respect Unicode filenames, spaces, read-only inputs, missing files and
  insufficient disk space. Report constraints instead of deleting unrelated
  files.

## Processing correctness

- Preserve the verified corrections from DocForge Web: rotated pages, CropBox
  offsets, non-zero origins, overlay geometry, inherited form properties,
  cancellation, output publication and Unicode handling.
- Do not claim success from a zero exit code alone. Validate representative
  output with an independent reader (`qpdf --check`, Poppler, Qt PDF).
- Do not fabricate progress percentages. Use indeterminate progress when the
  operation cannot report meaningful progress.

## Testing

- Add automated tests for new behavior with Qt Test and/or GoogleTest.
- Use synthetic fixtures. Never commit confidential documents.
- Test the actual Qt application on the graphical development machine; offscreen
  tests complement but do not replace real startup verification.
- Do not mark functionality verified unless it was actually executed.

## Dependencies and licensing

- Prefer installed system dependencies and project-scoped environments.
- Do not install global toolchains or perform system upgrades.
- Optional dependencies (OCR, Office conversion, PDF/A validators) must not
  prevent startup or disable unrelated features.
- Document linked, dynamically loaded, executed and redistributed components.
- Do not add a project license. Record unresolved distribution decisions.
- Do not publish public release artifacts before licensing is resolved.

## Git

- Work exclusively on the `desktop` branch. Never push, merge or force-push to
  `main`. Do not rewrite history or modify web release tags.
- Commit and push only to `desktop`.
- Short, direct English commit messages. Zero LLM/AI attribution: no
  `Co-authored-by`, generated-by trailers, agent names or AI metadata.
- Never commit build artifacts, caches, credentials, user databases, real
  documents, screenshots of private data or temporary processing output.
- Repository documentation and commit messages are English.

## Localization

The application supports English and Romanian. Keep `translations/` catalogs
current and verify Romanian diacritics. Do not translate source identifiers.

## Automated regression coverage

- Every new functional feature must include meaningful automated regression
  coverage wherever technically feasible: model tests, widget-level tests,
  application-scoped integration workflows and independent output validation.
- Manual user inspection is reserved for subjective visual quality,
  platform-specific behavior that cannot be reproduced safely, and explicitly
  documented limitations.
- Acceptance tests must exercise real widgets, dialogs, actions and job
  publication paths rather than only checking that controls exist.
- Do not weaken assertions to make CI pass. Fix confirmed defects and add a
  regression test for each fix.
- Full-capability CI must provision optional runtimes needed by mandatory
  acceptance tests. Unexpected skips in mandatory tests must be reported as
  failures (`DOCFORGE_REQUIRE_HELPERS` is set there).
- Do not count skipped scenarios as verified. Report executed, passed, failed
  and skipped counts.

## Documentation and resumption

Update `docs/desktop/milestone-checklist.md` after each coherent milestone and
`docs/desktop/implementation-report.md` with verified facts. The checklist must
state the current milestone, completed and verified functionality, known
defects, external blockers, build/CI status and the next recommended action so
an interrupted session can resume without repeating work. Never mark untested
work as verified.

## Environment boundaries

Stay inside the repository and task-owned application data. Do not inspect or
modify personal files, other projects, global Git/OpenCode/agent configuration,
GNOME/Wayland settings, system services or kernel parameters. Do not reboot,
suspend, kill unrelated processes or perform autonomous filesystem cleanup.

## Desktop interaction restrictions

These rules are permanent and override any convenience workflow:

- Never take control of the user's desktop session. Do not request or use
  remote-desktop, screen-sharing, input-control or portal permissions.
- Do not simulate global keyboard or mouse input and do not use desktop
  automation tools against the user's live session.
- Do not capture the entire screen. Window captures are allowed only for
  DocForge Desktop windows started for inspection, and must stay local.
- Do not interact with GNOME Settings, networking, Wi-Fi, Bluetooth, airplane
  mode or any other system control, and do not open unrelated applications.
- Do not install desktop automation utilities or change system permissions.
- Verification uses Qt Test, QTest widget interaction, application-scoped test
  harnesses, offscreen rendering (`QT_QPA_PLATFORM=offscreen`) or an isolated
  virtual display owned by the task.
- A DocForge Desktop instance may be launched for visual inspection, but the
  user performs any manual interaction. When inspection is done, close every
  instance started by the task and leave at most one preview running only if
  the user asked for it. Record the process IDs of launched instances.
- Never upload screenshots or document content anywhere.
