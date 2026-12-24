# DOS Finder — post-v1 TODO

This file is the backlog after v1.
Authoritative look: [docs/references/ui/](docs/references/ui/). Metrics:
[docs/UI-SPEC.md](docs/UI-SPEC.md). Follow-ups listed in
[docs/DESIGN.md](docs/DESIGN.md) and [docs/BUILD-PLAN.md](docs/BUILD-PLAN.md).

Homage is chrome and metrics. Do **not** copy Apple ROM fonts, `ICN#` icons,
or trademarks. Keep the DF monogram (not a fruit) and original icons.

## Rendering

- [ ] **Optimize transfers from the RAM backbuffer to the VESA framebuffer.**
      Use the existing `GrBitBlt` timings to measure the cost of screen
      copies during windowed and fullscreen video playback on DOS.
      Compare transfer time, FPS and dropped frames before and after
      optimization using the same movie and display mode. Preserve
      dirty-rectangle updates and check that audio stays in sync.

- [ ] **Buffer the front window, the background, and the open menu.**
      Dirty-rect updates already paint and blit only what changed.
      On top of that, keep three pictures and redraw one only when it
      changes. The front window has its own buffer. A second buffer
      holds everything behind that window. A third holds the menu
      that is open. When a window in the background changes, build
      that window in a buffer and copy only its rectangle into the
      background. When the front window changes, update only the
      parts of its buffer that changed. The open menu works the same
      way.

## Features (from the v1 follow-up list)

- [ ] **Automatic daylight saving time on DOS.** Consider a regional
      time zone choice with seasonal rules for converting the DOS clock
      to UTC. The fixed offset picker currently lets the user adjust the
      offset manually.

- [ ] **Disk swapping, off by default.** CWSDPMI r7 pages to
      `c:\cwsdpmi.swp` (up to 128 MB) when a request does not fit in
      physical memory (`build/cwsdpmi-unpack/bin/cwsdpmi.doc`,
      `cwsparam.doc`). Finder never chooses that. A large picture
      (`pic_block_alloc` in `src/picture/picload.c`) can start that
      paging, and `PIC_MAX_OPEN` is 5 because more than that pages
      to the swap file (`src/picture/picture.c`). On 86Box the
      pointer stays the arrow while the disk runs. A full swap
      disk exits with CWSDPMI's "Swap disk full!" instead of the
      "There is not enough memory." alert. `plat_mem_remaining`
      reports physical memory only.

      Improve that paging, and add a Finder Settings checkbox so
      the user can turn it on. Off is the default. A missing
      `FINDER.INI`, and a missing key, stay off. Store it as
      `swap` (0 or 1), the same way `seconds` and `livedrag` are
      stored. Put the box on the General page, after Show window
      while dragging. Label it "Use a swap file". Add it to the
      Tab walk.

      Off: do not page. An allocation that does not fit in
      physical memory fails with "There is not enough memory."
      Do not create or grow a swap file. Previous image and Next
      image already release the picture on screen before the next
      file is decoded, and open the previous file again when that
      load fails or is cancelled (`swap_picture`). The five-picture
      cap stays. The bundled `CWSDPMI.EXE` starts with paging
      disabled (`-s-`, or a paging-file name of `""` via CWSPARAM).
      CWSPARAM is the allowed edit of that image.

      On: page large picture buffers to a swap file next to
      `FINDER.EXE` (the install directory), an 8.3 name, not always
      `C:\`. Cap the size. Show the wait cursor before a request
      that may page. The picture on screen is already released
      before the next one loads. A full disk
      uses the same not-enough-memory alert and does not drop to
      the CWSDPMI text error. Linux stores the key and does not page.

      CWSDPMI reads `-s` when it starts, before `main`. OK and
      Apply save the box. Cancel, the close box, and Esc put the
      saved choice back. The running session keeps the swap mode
      it started with. The saved mode is used the next time Finder
      starts. A plain `FINDER` with the setting off must not page.
      When the setting is on, that next start has to run CWSDPMI
      with `-s` and the install-directory file before the stub
      loads a host of its own (`cwsdpmi` with no parameters stays
      resident for one DPMI process).

## Hosted applications

- [ ] **Migrate bundled apps to the public SDK.** Move Text Editor, Picture
      Viewer, Sound Player, CD Player, and Viewer over one at a time.
      Identify the window, menu, document, and media services each app still
      uses through `NativeABI`. Add reusable public SDK services where needed
      and preserve compatibility with SDK apps built against released versions.
      Preserve existing menus, shortcuts, and window behavior. Finder supplies
      the DF menu automatically.
      Remove `NativeABI` from each migrated manifest and retire the internal
      imports and bridge callbacks once their last caller has moved. Verify
      launch, app behavior, and cleanup after final close in the affected
      Linux and native DOS tests. See [the app host audit](docs/APP-HOST-AUDIT.md#common-dos-entry-and-standalone-sdk).

# Done

## Video

- [x] **Synchronize video to PCM playback.** The player holds early pictures
      and skips late ones using the host device position. See the
      [clock and seek rules](docs/references/videoplay/drilldown.md#audio-and-video-synchronization).

- [x] **Play movie audio through the host.** MP2 and PCM use the exclusive
      host stream with a 250 ms buffer target and silent fallback. The
      [playback checks](docs/references/videoplay/drilldown.md#playback-checks)
      cover the live sound check.

- [x] **Prototype movie audio decoding.** Standalone Linux and DOS probes
      decode MP2 in MPEG and 8-bit or 16-bit PCM in AVI. See the
      [measurements](docs/references/videoplay/drilldown.md#audio-decoding-prototype).

- [x] **Show playback statistics.** Ctrl+T opens live frame rates, drops,
      timing and memory usage. Reset starts a fresh measurement. Linux and
      DOSBox-X coverage passes in `make test-group GROUP=video`.

- [x] **Integrate silent Video Player.** Finder loads `VIDEO.APP` and
      `MODULES/VID/FFMPEG.DXE` on demand on DOS. The player tests verify
      silent playback, focus and operation holds, seeking, replacement,
      color limits and cleanup. See the [video drilldown](docs/references/videoplay/drilldown.md).

- [x] **Finish silent video probe validation.** The Linux and DOS DXE
      probes pass `make test-group GROUP=video`. Verified FFmpeg 5.1.4
      frame hashes, error recovery, bounded allocations, DOS imports and
      DPMI page release. The formatting check excludes the generated WRP
      fixture. See [measurements](docs/references/videoplay/drilldown.md#memory-and-the-first-measurement).

- [x] **Give the first app exclusive sound-card playback.** Finder owns
      PCM and direct DOS MIDI access. Pause keeps the reservation. Stop,
      close, silence or unload frees it for an explicit retry. Verified
      competing SDK and Sound Player bundles in DOSBox-X and guarded
      host calls in the Linux test. See [the ownership rules](docs/references/videoplay/drilldown.md#sound-card).
