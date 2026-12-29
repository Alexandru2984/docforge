# Third-party components and licensing

The DocForge source code is available under the MIT license. This inventory records the
significant dependencies and how they are used. Verify licences against the
installed versions before redistributing the application or binaries.

## Backend libraries (linked)

| Component | Version tested | License | Use |
| --- | --- | --- | --- |
| Drogon / Trantor | 1.9.11 | MIT | HTTP server, event loop, HTTP client |
| libpqxx | 7.10.0 | BSD-3-Clause | PostgreSQL access |
| PostgreSQL client library (`libpq`) | 18.7 | PostgreSQL License | Database driver |
| OpenSSL | 3.5.x | Apache-2.0 | TLS client, SHA/HMAC, AES-GCM, randomness |
| Argon2 reference library | 20190702 | CC0-1.0 / Apache-2.0 | Argon2id password hashing |
| libmagic / file | 5.46 | BSD-2-Clause-like | MIME sniffing |
| JsonCpp | system | MIT | JSON (Drogon dependency) |
| zlib | system | Zlib | Compression |
| GoogleTest | system (tests only) | BSD-3-Clause | Unit tests |

## External document tools (separate processes, not linked)

| Component | Version tested | License | Use |
| --- | --- | --- | --- |
| qpdf | 12.3.2 | Apache-2.0 | Page operations, encryption inspection, structural validation |
| Poppler utilities | 26.01 | GPL-2.0-or-later | pdfinfo, pdftoppm, pdftotext, pdfimages, pdfsig |
| Ghostscript | 10.06 | AGPL-3.0 | PDF compression/optimization |
| Tesseract OCR | 5.5.0 | Apache-2.0 | OCR engine |
| OCRmyPDF | 16.13 | MPL-2.0 | Searchable PDF orchestration |
| LibreOffice | 26.2 | MPL-2.0 / LGPL-3.0 | Office-to-PDF conversion |
| img2pdf | 0.6.2 | LGPL-3.0 | Image-to-PDF container |
| pikepdf | 10.3.0 | MPL-2.0 | PDF structure, metadata, encryption, forms, overlays |
| ReportLab | 4.4.10 | BSD-3-Clause | Overlay/blank page generation |
| Pillow | 12.1.1 | HPND | Image processing for thumbnails/redaction |
| ImageMagick | 7.1.2 | ImageMagick License (Apache-2.0 compatible) | Installed for utility use; not part of the main processing path |
| Info-ZIP | system | Info-ZIP License | ZIP creation for extracted images |
| DejaVu fonts | system | Bitstream Vera / public-domain additions | Unicode text in generated PDFs |

GPL/AGPL tools are invoked as separate executables; DocForge does not link against
or modify them. If you redistribute a bundled image containing these tools, comply
with their source-offer and notice obligations. Ghostscript's AGPL terms are
particularly relevant for network distribution. For a purely private, self-hosted
deployment, these obligations still deserve legal review.

## Frontend libraries

| Component | License |
| --- | --- |
| React / React DOM | MIT |
| React Router | MIT |
| Vite | MIT |
| TypeScript | Apache-2.0 |
| Tailwind CSS | MIT |
| PDF.js (`pdfjs-dist`) | Apache-2.0 |
| Lucide icons | ISC |
| clsx | MIT |
| Vitest / jsdom / Testing Library / Playwright (dev) | MIT / Apache-2.0 |

## Assets

- Logo and favicon are original SVG assets created for DocForge.
- No stock photography, third-party icon fonts, external web fonts or tracking
  scripts are used.
- Screenshots are generated from the running application with synthetic data.

## SBOM

CI publishes an SPDX SBOM for the frontend and a CycloneDX inventory for
selected Ubuntu runtime packages, C++ source revisions, Python packages,
Java and veraPDF. The runtime artifact includes native ELF linkage and
SHA-256 hashes and Maven coordinates from the installed validator JARs. The npm
lockfile and installed package versions identify the applicable dependencies.
The inventory describes the runner environment. Use the same script with
verified source revisions when recording a deployed build. Java libraries
without embedded Maven metadata and full build attestations remain outside
the current inventory.

## Dependency policy

- Pin frontend versions with `package-lock.json`.
- Use distribution packages for system tools and record installed versions.
- Run `npm audit` and GitHub dependency review on changes.
- Pin CI actions to commits from the upstream repositories and verify the
  checked-out Drogon and libpqxx release commits.
- Re-check licences before adding a new binary dependency, especially GPL/AGPL
  tools or anything whose licence restricts commercial/network use.

## Fonts

DocForge form appearance generation embeds the system DejaVu Sans font
(`/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf`) into generated appearance
streams so Romanian diacritics and supported Unicode text remain visible. DejaVu
fonts are distributed under the Bitstream Vera/DejaVu license; the font is not
copied into this repository.

## Versions checked during stabilization

| Component | Observed version |
| --- | --- |
| React, Vite, PDF.js | 19.3.1, 7.3.8, 6.5.438 (npm lockfile) |
| Playwright | 1.65.2 (test-only npm dependency) |
| OpenSSL, libpqxx | 3.5.5, 7.10.0 (build host) |
| Poppler, Ghostscript | `26.01.0-2ubuntu0.3`, `10.06.0~dfsg-3ubuntu1.2` (Ubuntu 26.04 packages) |
| LibreOffice Writer and Calc | `4:26.2.7.3-0ubuntu0.26.04.1` (Ubuntu 26.04 packages) |
| qpdf, pikepdf, ReportLab | 12.3.2, 10.3.0, 4.4.10 (Ubuntu 26.04 packages) |
| Tesseract, OCRmyPDF | 5.5.0, 16.13.0 (Ubuntu 26.04 packages) |
| OpenJDK | 25.0.5.1 (production validator launcher default) |

Ubuntu versions include distribution backports. Installed Poppler matches
the fixed 26.04 version in [USN-8950-1](https://ubuntu.com/security/notices/USN-8950-1).
The installed OpenSSL libraries match the fixed 26.04 revision in
[USN-9466-1](https://ubuntu.com/security/notices/USN-9466-1).
The installed Ghostscript libraries match the fixed 26.04 revision in
[USN-8949-1](https://ubuntu.com/security/notices/USN-8949-1). The installed
LibreOffice revision exceeds the one listed in
[USN-8868-1](https://ubuntu.com/security/notices/USN-8868-1). PDF.js 6.5.438
includes the 6.2.108 fix identified by
[Mozilla's security advisory](https://github.com/mozilla/pdf.js/security/advisories/GHSA-hq66-cqwq-w95j).
These comparisons cover the cited notices.

DocForge invokes the OCRmyPDF command-line program. The separately distributed
example watcher described in its
[upstream advisory](https://github.com/ocrmypdf/OCRmyPDF/security/advisories/GHSA-jr24-5gpp-fwx7)
is outside the DocForge execution path.

The installed veraPDF 1.30.4 bundle contains Jackson Core and Databind
2.22.3. Core matches the fix for the parser advisory reviewed in this cycle.
Databind remains in the upstream class-name polymorphism advisory's affected
range. DocForge's invocation accepts a PDF and requests a text verdict. The
installed validator has no Spring classes and its own classes contain no
calls that enable Jackson default typing or class-name type annotations.
The reviewed DocForge validation path did not expose the advisory's
preconditions. [Core advisory](https://github.com/FasterXML/jackson-core/security/advisories/GHSA-7hhh-6rmp-j9qf),
[Databind advisory](https://github.com/FasterXML/jackson-databind/security/advisories/GHSA-m8xf-2cr7-77ph).

## Validation

- veraPDF 1.30.4 (GPL-3.0 / MPL-2.0) is installed project-scoped at
  `/opt/docforge/verapdf` and invoked on demand for PDF/A validation. It is not a
  permanent service. The worker runs it with a bounded Java heap/class space.
- LibreOffice Writer/Calc (MPL-2.0/LGPL) is used locally for DOCX reconstruction
  and conversion; no external office service is involved.
