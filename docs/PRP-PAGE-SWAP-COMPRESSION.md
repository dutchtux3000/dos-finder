# Kyushiki PRP Level 2 — optional page cache compression

**Current decision — keep the cache uncompressed.** Compression could save
disk space on pages with repeating patterns. Whether it speeds up tab
switching on DOS depends on how much CPU time decompression takes.

## Proposed settings

This mockup shows the bottom of the PRP Level 2 group in **Options > Settings**.
Only **Inactive tabs in memory** exists today. The proposed **Cache compression**
pulldown would affect local swap files only. It would leave the server's
image format, colors and dithering unchanged.

```text
┌─ PRP (Page Rendering Protocol) ────────────────┐
│                                               │
│  Inactive tabs in memory    [ 0            ▼ ] │
│  Cache compression          [ Automatic    ▼ ] │
│                                               │
└───────────────────────────────────────────────┘
```

| Pulldown choice | Proposed behavior |
| --- | --- |
| **Off** | Keep the current uncompressed format. Use this as the benchmark baseline. |
| **Automatic** | Try LZ4 on each block and store it raw when the savings are too small. |
| **RLE** | Use run-length encoding for pictures with long runs of identical pixels. |
| **DEFLATE** | Favor smaller files when disk space is scarce and CPU time is available. |

With **0** and **Automatic**, switching away from a pictured tab would
save its picture to disk. A single file could contain compressed text
regions and raw photographic regions. With **1** and **Off**, Kyushiki
would keep the most recently used inactive picture in RAM and save older
pictures uncompressed.

With **All (default)**, disable **Cache compression** and retain its selection
for later. The same applies to **7** while the server limit is eight tabs.

For a first experiment, expose only **Off** and **Automatic**. Keep **Off**
as the default until DOS measurements justify changing it.

## Compression options

| Option | How it works | Expected CPU and memory cost |
| --- | --- | --- |
| **D1 — RLE** | Replace runs of identical pixels with a count and a pixel value. Solid areas benefit most. Dithering can break up runs. | Low encoding and decoding cost, very little scratch space. |
| **D2 — LZ4** | Match repeated byte sequences, including patterns in text and dithered graphics. | Some encoding work and a match table. Decoding should be inexpensive. |
| **D3 — DEFLATE** | Combine repeated-sequence matching with entropy coding. Produced the smallest files in all three samples. | Expected to use the most CPU time and working memory of these codecs. |
| **D4 — Adaptive LZ4** | Choose between LZ4 and raw storage for each 16 KiB block. This is the proposed **Automatic** mode. | Trying compression still costs CPU on a raw block. Reading that block needs no decompression. |

**D4 is the first candidate to benchmark.** It limits file growth on
hard-to-compress content while retaining LZ4's savings on repeated patterns.
The CPU comparisons above are estimates. No compressed DOS timings were measured.

## Measured sizes and disk savings

The host-side comparison used RGB565 pixels and independent 16 KiB blocks.
Each codec's result includes four bytes of metadata per block and uses the
raw payload if compression would expand it. The common page header is excluded.
Each cell gives bytes and the percentage saved relative to raw storage.

| Image | Raw bytes | RLE | LZ4 | DEFLATE |
| --- | ---: | ---: | ---: | ---: |
| PRP `/tests/updates` 794 × 499 | 792,412 | 10,365 (98.7%) | 4,573 (99.4%) | 2,898 (99.6%) |
| Finder desktop 800 × 600 | 960,000 | 922,902 (3.9%) | 15,726 (98.4%) | 11,282 (98.8%) |
| Photograph 768 × 512 | 786,432 | 686,727 (12.7%) | 592,489 (24.7%) | 450,530 (42.7%) |

The reference server's `/tests/updates` page was a simple swatch test.
Its 99.4% LZ4 saving is optimistic for general browsing. The other inputs
were the [Finder desktop](../tests/fixtures/desktop-800x600.png) and a
[photograph](references/formats/example.pcd). The desktop shows why the
choice of algorithm matters. RLE saved only 3.9% while LZ4 saved 98.4%.

The RLE estimate used runs of at least three identical pixels and packets
of up to 128 pixels. The other tests used `LZ4_compress_default` and zlib
level 1. Finder already includes miniz for ZIP support. Its DOS performance
and the cost of integrating it into Kyushiki remain unknown.

## CPU budget for faster switching

The [uncompressed DOSBox-X benchmark](PRP-PAGE-SWAP-DRILLDOWN.md#9-dos-acceptance-measurements)
at 800 × 600 in 16-bit color took **387 ms** from selection to the first
painted preview. Payload reads took 99 ms, painting took 249 ms and other
work took 39 ms. A repeat took 315 ms overall. Both measurements exclude
the subsequent server refresh.

If a 90% size reduction cuts read time proportionally, it saves about
**89 ms** in the 387 ms run. Decompression and extra block handling
together must cost less than that to improve switching time.

| Extra CPU time | Estimated time to preview |
| ---: | ---: |
| 10 ms | 308 ms |
| 25 ms | 323 ms |
| 50 ms | 348 ms |
| 100 ms | 398 ms |

## Suggested experiment

Compare **Automatic** with **Off** on the same pages. Preserve the 16 ms
work budget, selected-tab priority, checksum verification and recovery
behavior.
Use bounded scratch space and avoid allocating a second full picture.

Benchmark ordinary text-heavy pages, dithered graphics and photographs
at several display depths and CPU speeds. Measure save and verification
time, restore time through first paint, peak memory and bytes on disk.
Check pixel equality, cancellation and corrupt-block recovery before
considering a change to the default.
