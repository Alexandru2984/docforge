# Performance verification

## 0.6.2 Debug and Release

Five alternating samples per configuration ran on Ubuntu 26.04.1 LTS,
AMD Ryzen 9 9955HX, 30 GiB RAM, GCC 15.2.0 and Qt 6.10.2. Both used the same
installed dependencies, synthetic fixtures and isolated profiles. The small
and 200-page PDFs were 1,519 and 145,835 bytes. The eight-page image fixture
was 6,923,781 bytes and used deterministic 960 × 720 grayscale images.

From `desktop/`:

```sh
cmake --build build/audit --target docforge-desktop docforge_performance
cmake -S . -B build/audit-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/audit-release --target docforge-desktop docforge_performance
QT_QPA_PLATFORM=offscreen GSETTINGS_BACKEND=memory ./build/audit/tests/docforge_performance
QT_QPA_PLATFORM=offscreen GSETTINGS_BACKEND=memory ./build/audit-release/tests/docforge_performance
```

Values are median [observed minimum–maximum]. The actual application startup
sample starts at launch and ends when the application's own X11 window maps
on a task-owned Xvfb display. It uses the small PDF command-line argument.
Each application exited through its window close protocol. The in-process
window measure is separately timed in the benchmark. Filesystem caches were
left in their normal state.

| Metric | Debug | Release |
| --- | ---: | ---: |
| Actual process startup to mapped window | 133 [128–163] ms | 129 [124–135] ms |
| In-process initialization and window construction | 52 [51–64] ms | 50 [50–52] ms |
| Open small PDF | 4 [4–6] ms | 4 [4–8] ms |
| Open small PDF and render first page | 17 [17–19] ms | 17 [17–22] ms |
| Render first small PDF thumbnail | 12 [12–13] ms | 12 [12–13] ms |
| Search small PDF to first result | 104 [103–105] ms | 104 [102–114] ms |
| Open and close small PDF 10 times | 10 [9–12] ms | 11 [9–14] ms |
| Open 200-page PDF | 5 [5–7] ms | 6 [5–6] ms |
| Open 200-page PDF and render first page | 6 [6–8] ms | 6 [6–7] ms |
| Open image-heavy PDF and render first page | 7 [7–7] ms | 7 [7–8] ms |
| Open image-heavy PDF through first thumbnail | 19 [18–19] ms | 19 [18–19] ms |
| Open editor and add 100 overlays | 41 [41–42] ms | 38 [37–39] ms |
| Flow 300 paragraphs, paginate and export 12 pages | 11 [11–11] ms | 11 [11–12] ms |
| Compress one document | 51 [46–53] ms | 49 [47–50] ms |
| Compress three documents through a workflow | 162 [152–163] ms | 162 [152–164] ms |
| Compress five documents through a batch | 255 [245–258] ms | 253 [246–258] ms |
| Application peak RSS | 102,476 [102,464–105,368] KiB | 101,744 [101,612–104,516] KiB |
| Maximum reaped child RSS | 68,344 [67,996–68,716] KiB | 67,520 [67,100–67,932] KiB |
| Sampled peak logical staging | 7,128 [5,914–7,129] bytes | 7,129 [4,699–7,129] bytes |

Linux `getrusage(RUSAGE_CHILDREN)` includes the fixture generator and measures
the largest reaped child. Aggregate process-tree memory is unmeasured. Logical
staging is sampled every 10 ms and excludes filesystem allocation overhead.
The offscreen close/open loop emitted Qt 6.10.2 model disconnect diagnostics.
All samples still completed their renderer and job assertions.

The isolated startup PIDs were 41747, 42020, 42294, 42591 and 42886 for Debug,
and 41882, 42161, 42443, 42738 and 43011 for Release. All ten exited with
code zero.

## 0.6.1 historical measurement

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

### Recorded run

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
