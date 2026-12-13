# Building DocForge Desktop

## Requirements

- CMake 3.25 or newer
- Ninja
- C++23 compiler (verified with GCC 15.2)
- Qt 6.6 or newer with Core, Gui, Widgets, Network, Sql, Pdf, Svg, Concurrent,
  PrintSupport and LinguistTools
- qpdf development package (`qpdf::libqpdf` CMake target)
- `curl`, `gpg`, `unzip` and Java when provisioning veraPDF
- Optional runtime tools: Poppler utilities, Ghostscript, LibreOffice,
  Tesseract language data, Java and project-scoped veraPDF
- Optional Python helper runtime with `pikepdf`, `reportlab`, `ocrmypdf` and
  `Pillow` for editing, OCR, document tools and visual comparison

On Ubuntu 26.04 the verified packages were: `qt6-base-dev`, `qt6-pdf-dev`,
`libqpdf-dev`, `qpdf`, `poppler-utils`, `ghostscript`, `qt6-tools-dev`.

## Configure and build

```sh
cd desktop
cmake --preset dev
cmake --build --preset dev
```

Presets:

- `dev` — RelWithDebInfo build in `build/dev`
- `release` — optimized build in `build/release`
- `asan` — AddressSanitizer + UBSan build in `build/asan`

## Helper runtime

Create a project-scoped environment (never modify the global Python):

```sh
cd desktop
python3 -m venv .venv
.venv/bin/pip install "pikepdf>=10,<11" "reportlab>=4,<6" \
    "ocrmypdf>=16,<17" "Pillow>=11,<14"
```

On the verification machine this produced pikepdf 10.18.4, ReportLab 5.1.3,
OCRmyPDF 16.13.0 and Pillow 13.0.0. Tesseract language packs `eng` and `ron`
were installed system-wide; OCR reports unavailable if the helper runtime or
models are missing.

The application discovers `desktop/.venv/bin/python` for development builds and
also accepts `DOCFORGE_HELPER_PYTHON=/path/to/python`. The local tools dialog
reports whether the helper runtime is available. Without it, native qpdf
operations still work; editor export, organizer, native text replacement,
annotations and advanced document tools report an explicit unavailable state.
Office conversion additionally requires `soffice`; PDF/A conversion requires
Ghostscript; redaction, table extraction and comparison require Poppler.

Install the official veraPDF validator into the git-ignored project directory
with checksum and signature verification:

```sh
./scripts/install-verapdf.sh
```

The script requires `curl`, `unzip`, `gpg` and a Java runtime, and writes only
under `desktop/.verapdf/`. It records/uses the pinned version 1.30.4 and
verifies the published SHA-256 and GPG signature.

## Performance executable

```sh
cmake --build --preset dev --target docforge_performance
QT_QPA_PLATFORM=offscreen ./build/dev/tests/docforge_performance
```

The executable is not a CTest case; results are recorded in
`docs/desktop/performance.md`.

## Test

```sh
cd desktop
ctest --test-dir build/dev --output-on-failure
```

Tests use `QT_QPA_PLATFORM=offscreen` and an isolated
`DOCFORGE_DESKTOP_HOME`/`XDG_CONFIG_HOME`/`XDG_CACHE_HOME`, so no user data is
touched. Helper-backed suites skip when the runtime is unavailable.

Synthetic PDF fixtures are generated at build time into
`build/dev/tests/fixtures`.

## Run

```sh
./build/dev/docforge-desktop
./build/dev/docforge-desktop path/to/document.pdf
./build/dev/docforge-desktop path/to/document.pdf --edit
```

Optional startup switches: `--theme=dark|light|system`,
`--language=en|ro`.

For an isolated profile:

```sh
DOCFORGE_DESKTOP_HOME=/tmp/docforge-profile \
XDG_CONFIG_HOME=/tmp/docforge-config \
XDG_CACHE_HOME=/tmp/docforge-cache \
  ./build/dev/docforge-desktop
```

## Install

```sh
cmake --install build/dev --prefix /usr/local
```

This installs the executable, desktop entry and scalable icon. The project
license and redistribution terms are unresolved; do not publish release
artifacts.
