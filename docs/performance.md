# Performance

Current measurements and limitations are recorded in the
[release-readiness report](release-readiness.md). Results below are historical. The
current worker uses a 3 GiB subprocess virtual-address limit and a separate
3 GiB worker cgroup limit for resident memory.

## Benchmark environment

- Shared Linux VPS, 10 logical CPUs, 62 GiB RAM, `/` on SSD-backed filesystem.
- GCC 15.2, Drogon 1.9.11, libpqxx 7.10, PostgreSQL 18 local.
- qpdf 12.3.2, Poppler 26.01, Ghostscript 10.06, Tesseract 5.5, OCRmyPDF 16.13,
  LibreOffice 26.2.
- Worker concurrency 2; API 4 I/O threads; both on loopback.
- Production-like services running; measurements are single/few-job smoke
  benchmarks, not a saturated capacity test. Do not treat them as service-level
  guarantees.

## Workloads and results

Synthetic fixture: 100-page A4 PDF with text lines, 98,398 bytes. OCR fixture:
one 1200×700 PNG with Romanian/English text.

| Operation | Input | Wall time | Result |
| --- | --- | --- | --- |
| Merge | 2 × 100 pages | **0.327 s** | 200-page PDF |
| Compress (balanced) | 100 pages, 98 KB | **~1 s** | 62,283 bytes (63% of original) |
| OCR Romanian+English | 1 page image | **3.638 s** | searchable PDF |
| Document list API | 30 rows | **8.8–9.6 ms** (3 runs) | JSON response |
| Analysis (100-page text PDF) | 98 KB | under 2 s | pages/metadata/thumbnail |
| Editor export | 4-page overlay | ~1 s job | new PDF |

### Resource consumption

Observed cgroup values after the benchmark set:

- `docforge-worker`: current ~49 MB, **peak ~137 MB**, CPU 17.2 s total.
- `docforge-api`: current ~7 MB, **peak ~74 MB**.
- Storage after cleanup: <1 MB for the empty structure; documents themselves
  dominate storage.
- No swap pressure attributable to DocForge was observed.

LibreOffice and OCR are the heaviest operations. A single conversion can consume
hundreds of MB; the worker is capped at 3 GiB and each subprocess was capped at 2 GiB when this measurement was taken. The
systemd `MemoryMax` and `CPUQuota` limits are the hard backstops.

## Methodology

- Jobs were created through the authenticated API, with synthetic fixtures only.
- Timings for merge/OCR were read from PostgreSQL
  `finished_at - started_at` for the successful jobs; compression and list latency
  were measured from API responses/curl.
- No production load test, parallel stress, or unrelated service was exercised.
- Peak memory came from systemd cgroup accounting.
- Numbers are rounded; a single run on a shared host has significant variance.

## Known bottlenecks and decisions

- OCR and LibreOffice dominate CPU/memory. Both run with a 300 s default timeout,
  one job at a time per worker thread, and bounded file/page/image limits.
- PDF rendering in the browser is lazy. Only visible pages get canvases/text
  layers; thumbnails use their own intersection observers.
- The frontend PDF.js chunk is ~415 KB and the worker ~1.2 MB (uncompressed);
  static assets are cached immutably by NGINX.
- API DB calls are synchronous on Drogon I/O threads. Local queries measured in
  single-digit milliseconds; document transformations never run there. If query
  latency grows, switch heavy handlers to coroutines or a separate DB executor.
- The queue is PostgreSQL `SKIP LOCKED`; no Redis is needed at this scale.
- Compression targets use a bounded set of image/DPI attempts (at most five),
  never infinite iteration. If the target is unreachable, the smallest result is
  returned with `target_met=false`.
- The maintenance timers operate in bounded batches to avoid long API stalls.

## Not measured

- Multi-user concurrency under sustained load.
- 1000+ page rendering on low-end mobile devices.
- Very large (100 MB) uploads over Cloudflare.
- Long-running OCR of 200+ pages.
- Backup/restore throughput at production data volumes.

These should be measured in an isolated staging environment before raising limits
or worker concurrency.

## 1.6 public bundle measurements

Measured from the production Vite build on the development host:

- Initial public JavaScript: **163.5 KiB gzip** (budget 210 KiB).
- Public CSS: **11.1 KiB gzip** (budget 30 KiB).
- PDF.js lazy chunk: **132.4 KiB gzip**; it is not preloaded by the public
  initial document.
- Editor/viewer/admin pages are route-split into separate chunks.

`npm run check:budgets` enforces the JavaScript/CSS limits in CI. These are
laboratory bundle measurements, not Lighthouse field or lab scores, and no search
ranking claim is made.
