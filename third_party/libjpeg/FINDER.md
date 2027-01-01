# IJG libjpeg 10 in DOS Finder

Source is [IJG release 10](https://ijg.org/files/jpegsrc.v10.tar.gz),
pinned in [scripts/pins.txt](../../scripts/pins.txt). The upstream
[README](README) contains the copyright, warranty and license terms.

Finder vendors the decoder, common sources and headers only. Encoder,
transcoding tools, samples, upstream builds and unused memory backends
are omitted. Both builds use a copy of jconfig.dj as jconfig.h.
Finder changes seven upstream files. jmemansi.c routes allocations
through Finder's tracked picture blocks and logs backing store sizes.
jpeglib.h declares two Finder extensions. jdmaster.c implements
jpeg_restart_scaled_output and jdcoefct.c implements jpeg_seek_region.
jdhuff.c preserves the full set of coefficients for buffered baseline scans.
jpegint.h declares the internal jpeg_cache_barray hook. jmemmgr.c implements
incremental reads for disk-backed coefficient arrays.
The root Makefile builds static archives for Linux and DJGPP.

The viewer uses the IJG stdio source. Memory clients use jpeg_mem_src.
Both use 8-bit samples and the same error, cancellation and row conversion
code. Closing or aborting a session destroys the decoder and closes its files.

## Memory budget

Just before a buffered decode starts, Finder subtracts its current total
allocation (including hosted apps) and a 1 MiB reserve from installed RAM.
For example, with 16 MiB installed and 5 MiB allocated, IJG gets a 10 MiB
budget. The calculation uses the physical and used figures from About.
It excludes swap capacity and does not measure other host processes.
The budget is fixed for the session, including later zooms.

IJG uses this limit to size its virtual arrays. If RAM is unknown or the
reserve exhausts the estimate, a zero limit selects minimum strip buffers.
The limit is advisory. Screen pixels, later allocations and page rounding
can consume some of the reserve. Arrays that do not fit use temporary
files through tmpfile(), independently of CWSDPMI paging. A single-pass
streaming decode needs no coefficient budget.

New JPEGs exceeding twice the maximum window content width or height
start fitted. The viewer chooses the smallest whole eighth that covers
the fitted image, up to 8/8. Zoom uses source dimensions and samples
from the current raster while a higher resolution is unavailable.

## Reusing baseline and progressive coefficients

After the first output pass reaches the end of the JPEG, the adapter
detaches the input stream. Picture Viewer may hold one reduced image's
decoder session. The entropy decoder and input scans do not run again.
The extensions require complete coefficient arrays and ordinary scanline
output. Small baseline JPEGs and full-resolution callers such as Kyushiki
keep their one-pass lifetime.

For a reduced single-scan baseline preview, IJG fills virtual arrays as
it emits the first rows. The Huffman reader preserves high frequencies
that a scaled IDCT would normally discard. The adapter consumes the end
marker before closing the input. Multiple scans already require arrays.

If optional baseline buffering runs out of memory or backing storage,
the viewer discards partial rows, closes the session and rewinds the file
for one streaming attempt at the same scale. Cancellation skips the retry.
Streaming previews can reopen the source for higher resolutions.

## Visible rectangles

Each visited scale from 1/8 through 8/8 owns one set of strip buffers in
the image pool. Switching back restores those controllers and recalculates
component sizes and inverse DCT methods. A seek restarts the output
controllers at the first intersecting iMCU row. The coefficient controller
reconstructs just the intersecting block columns, preserving chroma
alignment and neighboring DC values for smoothing. The adapter trims
leading samples and rows.

On the first region seek after the final scan, each disk-backed array
reuses its existing RAM as a cache of full-width strips. Each strip spans
one iMCU row for baseline or three for progressive smoothing. A miss reads
only the requested strip and replaces the least recently used strip.
The first replacement also writes any dirty rows left by the preview.
Smoothing can use rows from two strips without copying coefficients.
Zoom and rotation share the same cache because it uses source coordinates.

The memory budget determines how many strips fit. It does not increase
the size of a read. Arrays already in RAM and minimum buffers holding
only one strip keep IJG's original access path.

The viewer maps opposite viewport corners back through zoom and rotation.
It stores the unrotated rectangle in screen format, using the preview's
palette on indexed displays. A scroll moves the overlap in place and
reads only the exposed bands. A resize can briefly hold both rectangles.
A fitted preview remains available when a region allocation fails. A
failed decoder read drops the session. Selecting a larger size again can
reopen the source, including a retained ZIP spill.

Full zoom keeps the session alive for scrolling. Eviction, display reset
and close free the rectangle and the decoder's temporary files before
releasing the module reference.
