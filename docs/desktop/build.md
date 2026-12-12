# Building DocForge Desktop

## Requirements

- CMake 3.24 or newer
- Ninja
- C++23 compiler (verified with GCC 15.2)
- Qt 6.6 or newer with Core, Gui, Widgets, Network, Sql, Pdf, Svg, Concurrent,
  PrintSupport and LinguistTools
- qpdf development package (`qpdf::libqpdf` CMake target)
- Optional runtime tools: Poppler utilities, Ghostscript, LibreOffice,
  Tesseract, Java/veraPDF, ocrmypdf

On Ubuntu 26.04 the verified packages were: `qt6-base-dev`, `qt6-pdf-dev`,
`libqpdf-dev`, `qpdf`, `poppler-utils`, `ghostscript`, `qt6-tools-dev`.

## Configure and build

```sh
cd desktop
cmake --preset dev
cmake --build --preset dev
```

Presets:

- `dev` — Release with debug information in `build/dev`
- `release` — optimized build in `build/release`
- `asan` — AddressSanitizer + UBSan build in `build/asan`

## Test

```sh
cd desktop
ctest --test-dir build/dev --output-on-failure
```

Tests use `QT_QPA_PLATFORM=offscreen` and an isolated
`DOCFORGE_DESKTOP_HOME`/`XDG_CONFIG_HOME`, so no user data is touched.

Synthetic PDF fixtures are generated at configure/build time into
`build/dev/tests/fixtures`.

## Run

```sh
./build/dev/docforge-desktop
./build/dev/docforge-desktop path/to/document.pdf
```

For an isolated profile:

```sh
DOCFORGE_DESKTOP_HOME=/tmp/docforge-profile XDG_CONFIG_HOME=/tmp/docforge-config \
  ./build/dev/docforge-desktop
```

## Install

```sh
cmake --install build/dev --prefix /usr/local
```

This installs the executable, the desktop entry and the scalable icon. The
project license and redistribution terms are not resolved yet; do not publish
release artifacts.
