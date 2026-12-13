# Performance verification

## Environment and method

DocForge Desktop 0.6.1 was built in Debug with GCC 15.2.0 and Qt 6.10.2 on
Ubuntu 26.04.1 LTS, Linux x86-64. The benchmark used the existing project
helper environment, an isolated profile, the offscreen Qt platform and
synthetic PDFs. The small fixture was 1,519 bytes. The 200-page fixture was
145,835 bytes.

From `desktop/`:

```sh
cmake --build build/audit --target docforge_performance
QT_QPA_PLATFORM=offscreen /usr/bin/time -v ./build/audit/tests/docforge_performance
```

The measured open-and-render time ends when the first page image is available.
The thumbnail measurement waits for the first thumbnail image, and search
waits for a result. The compression, workflow and batch measurements require
successful job completion. The process samples the logical size of staging
files every 10 ms. The sampled maximum is a lower bound and may count shared
inodes more than once. Linux `VmHWM` measures peak RSS for the application
process and excludes child memory.

## Recorded run

| Metric | Value |
| --- | ---: |
| In-process application initialization and window construction | 112 ms |
| Open small PDF | 12 ms |
| Open small PDF and render first page | 28 ms |
| First thumbnail | 17 ms |
| Search to first result | 104 ms |
| Open and close small PDF 10 times | 20 ms |
| Open 200-page PDF | 14 ms |
| Open 200-page PDF and render first page | 15 ms |
| Open editor and add 100 overlays | 93 ms |
| Flow 300 paragraphs, paginate and export 12 pages | 24 ms |
| Compress one document | 92 ms |
| Compress three documents through a workflow | 275 ms |
| Compress five documents through a batch | 442 ms |
| Application RSS growth between sample points | 32,864 KiB |
| Application peak RSS | 102,236 KiB |
| Sampled peak logical staging bytes | 9,559 bytes |

Separate X11 probes measured elapsed time from launching the actual executable
to observing its mapped window with the small PDF argument. The 0.6.0 baseline
sample was 514 ms. The 0.6.1 samples were 248 ms (English/light), 258 ms (Romanian/dark), and
264 ms (Romanian/dark, final executable). The isolated applications exited through their own window
close protocol. See [independent-review.md](independent-review.md) for the
process IDs and verification scope.

Filesystem caches were left in their normal state. These samples do not
establish cold cache startup or a speedup. The previous benchmark's thumbnail
metric included a fixed delay, its workflow timing accepted failed jobs, and
its temporary-byte measurement did not sample output-side staging. Those
historical values are not comparable to the current measurements.
