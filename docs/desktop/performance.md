# Performance verification

Updated: 2026-12-13

## Scope

The measurements are representative local checks, not benchmarks against the
web application or a performance guarantee. They were produced with the
reproducible `docforge_performance` executable and synthetic fixtures only.

## Environment

| Item | Value |
| --- | --- |
| Platform | Ubuntu 26.04, x86-64, Wayland/GNOME development machine |
| Qt | 6.10.2 |
| Build | local `dev` preset, RelWithDebInfo with optimization |
| Fixture | `generate.py` simple PDF plus `generate_large.py` 200-page PDF (145,835 bytes) |
| Display | `QT_QPA_PLATFORM=offscreen` |
| Helper runtime | `desktop/.venv` (pikepdf, reportlab, OCRmyPDF, Pillow) |
| Validator | veraPDF 1.30.4, project-scoped |

## Procedure

```sh
cd desktop
cmake --build --preset dev --target docforge_performance
QT_QPA_PLATFORM=offscreen ./build/dev/tests/docforge_performance
```

The executable creates an isolated `DOCFORGE_DESKTOP_HOME`, generates the large
fixture, and prints `METRIC` lines. It does not use the personal filesystem as a
dataset, does not launch a browser, and does not contact the network.

## Measured results

| Metric | Result |
| --- | ---: |
| Startup proxy (Application + MainWindow construction) | 104 ms |
| Open small PDF | 8 ms |
| Thumbnails, small PDF | 205 ms |
| Search, small PDF | 113 ms |
| Open/close 10 × small PDF | 11 ms |
| Open 200-page synthetic PDF | 10 ms |
| Add 100 overlay objects | 89 ms |
| Flow 300 paragraphs / 12 pages | 23 ms |
| Compress job, small PDF | 90 ms |
| Workflow, 3 documents | 20 ms |
| Batch, 5 documents | 478 ms |
| RSS growth during measurement | 29,696 KiB |
| Temporary disk owned by the task | 0 bytes |
| Output sample | 33,221 bytes |

Opening is lazy: the 200-page result measures document metadata/tab creation,
not rendering every page. Thumbnail generation is asynchronous and bounded.
The startup proxy excludes the operating-system process loader; cold process
startup is therefore not separately claimed.

## Interpretation

- These numbers are from a single development machine and must not be treated
  as release requirements.
- The workflow and batch timings include the existing job staging,
  validation and publication rules.
- No measured regression was observed against the 0.5 baseline because the 0.5
  milestone did not record comparable measurements.
- Windows and macOS measurements remain future work.
