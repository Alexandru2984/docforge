# Third-party components

DocForge Desktop links against or executes the following components. None of
them are bundled in the repository.

## Linked libraries

| Component | License | Notes |
| --- | --- | --- |
| Qt 6 (Core, Gui, Widgets, Network, Sql, Pdf, Svg, Concurrent, PrintSupport) | LGPL-3.0 / commercial | Dynamically linked system libraries; redistribution terms to be reviewed |
| qpdf C++ library (`qpdf::libqpdf`) | Apache-2.0 | Dynamically linked system library |

## Executed tools

| Tool | License | Notes |
| --- | --- | --- |
| qpdf CLI | Apache-2.0 | Required for processing |
| Poppler utilities | GPL-2.0-or-later | Invoked as separate processes |
| Ghostscript | AGPL-3.0 | Invoked as separate processes; license implications must be reviewed before distribution |
| LibreOffice | MPL-2.0 | Optional, separate process |
| Tesseract | Apache-2.0 | Optional, separate process |
| Java / veraPDF | GPL-3.0 / MPL-2.0 | Optional, separate process; not installed on the development machine |

## Assets

- `desktop/resources/icons/docforge.svg` — original project icon (simple
  document mark). No third-party artwork is included.
- Synthetic PDF fixtures are generated locally and contain no third-party
  content.

## Distribution status

The project has no license file. Shipping binaries would require a review of
Qt and Ghostscript obligations, plus a decision on the application license.
This is an open item, not a completed task.
