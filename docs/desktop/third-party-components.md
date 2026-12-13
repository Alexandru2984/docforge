# Third-party components

DocForge Desktop links against or executes the following components. None are
bundled in the repository.

## Linked libraries

| Component | License | Notes |
| --- | --- | --- |
| Qt 6 (Core, Gui, Widgets, Network, Sql, Svg, Concurrent, PrintSupport) | Qt module terms | Dynamically linked system libraries. Review the selected Qt build and modules before redistribution. |
| Qt PDF and PDF Widgets | LGPL-3.0, GPL-2.0 or commercial | Qt PDF includes PDFium and third-party notices. Review the [Qt PDF licensing inventory](https://doc.qt.io/qt-6/qtpdf-licensing.html) for the exact build. |
| qpdf C++ library (`qpdf::libqpdf`) | Apache-2.0 | Dynamically linked system library |

## Executed tools

| Tool | License | Notes |
| --- | --- | --- |
| qpdf CLI | Apache-2.0 | Required for processing and validation |
| Poppler utilities | GPL-2.0-or-later | Separate processes |
| Ghostscript | AGPL-3.0 | Separate process; distribution implications need review |
| LibreOffice | MPL-2.0 | Optional, separate process; isolated profile |
| Tesseract | Apache-2.0 | Optional, separate process; OCR language data |
| OCRmyPDF | MPL-2.0 | Project helper runtime; orchestrated by the OCR helper |
| veraPDF | GPL-3.0 or MPL-2.0 | Optional local process. The official 1.30.4 installer is downloaded into the git-ignored `desktop/.verapdf/1.30.4` after verification of the SHA-256 and GPG signature. |
| Java | Runtime-specific | Optional veraPDF runtime, provided by the system. The Linux verification used Ubuntu OpenJDK 17. |

## Project-scoped Python runtime

| Component | License | Notes |
| --- | --- | --- |
| pikepdf | MPL-2.0 | Installed only in `desktop/.venv`; not redistributed by the repository |
| reportlab | BSD-3-Clause | Same; embeds subset fonts into generated PDFs |
| Pillow | HPND | Same; visual comparison and synthetic fixture generation |
| DejaVu fonts | Bitstream Vera / public-domain additions | Loaded from the operating system via fontconfig for overlay text |

The helper scripts in `desktop/resources/helpers` are project code adapted from
the verified DocForge Web tool implementations and use these libraries. They
are executed locally; no helper code is loaded from a network service. The
project-scoped veraPDF binary is installed by `desktop/scripts/install-verapdf.sh`
from the official `software.verapdf.org` distribution; its signing key is
committed only as a public verification key.

## Assets

- SVG icons and the application icon are original DocForge artwork created for
  this project.
- Fixtures are generated locally and contain no third-party content.

## Distribution status

The project has no license file. Shipping binaries requires a review of Qt,
Ghostscript, Python package and font obligations, plus a decision on the
application license. This is an open item.
