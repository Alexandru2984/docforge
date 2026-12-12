# Building DocForge Desktop

## Requirements

- CMake 3.25 or newer
- Ninja
- C++23 compiler (verified with GCC 15.2)
- Qt 6.6 or newer with Core, Gui, Widgets, Network, Sql, Pdf, Svg, Concurrent,
  PrintSupport and LinguistTools
- qpdf development package (`qpdf::libqpdf` CMake target)
- Optional runtime tools: Poppler utilities, Ghostscript, LibreOffice,
  Tesseract, Java/veraPDF, ocrmypdf
- Optional Python helper runtime with `pikepdf` and `reportlab` for editor
  export, organizer, native text replacement and annotations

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
.venv/bin/pip install "pikepdf>=10,<11" "reportlab>=4,<6"
```

The application discovers `desktop/.venv/bin/python` for development builds and
also accepts `DOCFORGE_HELPER_PYTHON=/path/to/python`. The local tools dialog
reports whether the helper runtime is available. Without it, native qpdf
operations still work; editor export, organizer, native text replacement and
annotations report an explicit unavailable state.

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
