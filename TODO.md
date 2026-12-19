# DOS Finder — post-v1 TODO

Steps 1–4 (PR1–PR15) are implemented. This file is the backlog after v1.
Authoritative look: [docs/references/ui/](docs/references/ui/). Metrics:
[docs/UI-SPEC.md](docs/UI-SPEC.md). Follow-ups listed in
[docs/DESIGN.md](docs/DESIGN.md) and [docs/BUILD-PLAN.md](docs/BUILD-PLAN.md).

Homage is chrome and metrics. Do **not** copy Apple ROM fonts, `ICN#` icons,
or trademarks. Keep the DF monogram (not a fruit) and original icons.

Open items are listed first. Done items are under the Done heading, in the same categories.

## Rendering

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

- [ ] **Ancestor path popup** on the Open/Save directory control (replace
      the v1 parent-walk button accepted as a delta vs `Open Dialog.png`).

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

- [ ] **Kyushiki WRP speed test.** Options and server setup offer the
      cancellable test and ask before saving the fastest image type.
      The native fixture covers both entry points. The combined UI and
      Help test run is blocked by the existing Help popup placement
      assertion in `test-help-ui`.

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

## Features

- [x] Add **Special > Reboot** and **Shut Down** on DOS. Confirm document
      saves, show the graphical power panels, and leave **R** as the only
      action on the manual power-off screen. Keep both rows disabled on Linux.
- [x] Add **Swap left and right mouse buttons** at the top of Settings > Mouse
      and move **Scroll with the mouse wheel** directly below it.

## Installer

- [x] **Use one copy progress dialog.** The wizard and graphical `/D`
      install count the program files and `MODULES` folder together.

## Memory

- [x] **Show per-app memory in About.** The system details and memory totals
      sit above a full-width list, with Finder and shared pinned first.
      The list uses the memory meter's accounting and the determinate
      progress bar style. About can be resized vertically. The totals and
      app rows use Finder's size scale, and the compact attribution button
      leaves more space below the Current usage and Virtual RAM labels
      and above the app-list divider.
      The CPU line uses the full space before Virtual RAM and keeps the
      clock speed at the end when the model name needs shortening.
      Automatic tracking adds live heap and byte blocks to app rows,
      including editor text, decoded pixels, and SDK allocations. Built-in
      apps and SDK bundles use the same runtime ownership handles. Shared
      decoder images stay in Finder and shared. The Linux and DOSBox-X
      app memory suites cover allocation failures, opening and closing
      files, and decoder references.

- [x] **Load curl from `MODULES\\CURL.DXE`.** The DOS build puts libcurl
      and Mbed TLS in CURL.DXE and declares NETWORK.DXE as a `dxe3gen -P`
      dependency. The first FTP or FTPS session loads it. Settings,
      Network, uses only NETWORK.DXE. The last session runs curl cleanup
      and releases the CURL.DXE memory. The generic module name is
      available for future protocols. The DOS FTP suite covers missing
      files, simultaneous sessions, reopening, returned DPMI memory, and
      certificate verification. When DOS has no TZ setting, Finder
      explicitly uses GMT for the certificate clock.

- [x] **Load Watt-32 from `MODULES\\NETWORK.DXE`.** Settings, Network,
      starts the stack with `sock_init` and reads the MAC address, IP
      address, subnet mask, gateway, and DNS servers. The packet-driver
      scan alone cannot fill those fields. The Network page and FTP share
      the stack. When the page is no longer selected and the last session
      closes, Finder removes DOS callbacks for any sockets still closing,
      calls `sock_exit`, and releases the DPMI block. A later visit or
      connection starts the stack again. The DOS FTP suite downloads and
      decodes a picture, then verifies shutdown clears the socket callbacks.

- [x] **Put the modules in a `MODULES` folder beside `FINDER.EXE`.**
      DOS builds each module with `dxe3gen`. Sound decoders go in
      `MODULES\\SND`, picture decoders in `MODULES\\PIC`, and Watt-32
      and curl in `MODULES`. These libraries live outside the
      `FINDUI.EXE` link. Linux links the codecs, curl, and Mbed TLS
      statically. Each DOS module runs in the same process, on
      `FINDUI.EXE`'s stack. The loader binds exported host or dependency
      symbols and releases each image's DPMI block with
      `__dpmi_free_memory`. A failed module load leaves other modules
      usable. Both release archives ship the full `MODULES` folder. The
      installer copies it as a folder and reserves `INSTALL_MAX_FILES`
      for the flat program list.

- [x] **Load each picture decoder from `MODULES\PIC`.** The codecs are
      part of the idle image before this change. Every format the viewer
      opens has its own DXE. Formats that one library reads stay
      in that one file. `MODULES\PIC\STB.DXE` is stb_image: the
      `pic_stb.c` copy (`STBI_NO_JPEG`) for BMP, PNG, GIF, TGA,
      Softimage PIC, and PSD, plus `pic_jpeg.c` (`STBI_ONLY_JPEG`)
      for `.JPG` and `.JPEG`. `MODULES\PIC\TIFF.DXE` is libtiff and
      `pic_tiff.c`, for `.TIF` and `.TIFF`. `MODULES\PIC\PCX.DXE` is
      `pic_pcx.c`. `MODULES\PIC\PCD.DXE` is `pic_pcd.c`, for Photo CD.
      Opening a file loads only that format's module. A PNG loads
      `MODULES\PIC\STB.DXE` and leaves TIFF, PCX, and Photo CD out. A
      TIFF loads `MODULES\PIC\TIFF.DXE` and leaves the others out. A
      module stays loaded while any open picture uses it, and
      unloads when the last of those windows closes.

      `finder-linux` links the same codecs. Get Info reads picture
      metadata without loading a decoder. Both DOS release archives
      include all four modules. The DOS `FINDUI.EXE` text section
      fell from 2,947,568 to 2,576,368 bytes. The headless DOS codec
      suite also verifies PNG and JPEG sharing STB, return of DPMI
      pages after the last reference, and missing-module errors.

- [x] **Load each sound decoder from `MODULES\SND`.** The decoders are
      about 70 KB of the idle image today. The CD player stays in
      `FINDUI.EXE`. The player window stays in the program. Get
      Info stays there too: `sndmeta.c` reads the header without
      the playback decoder, and `mp3tags.c` stays with it.
      `MODULES\SND\WAV.DXE` is `wav.c` for `.WAV`. `MODULES\SND\MP3.DXE`
      is minimp3 (`mp3dec.c`) for `.MP3`. `MODULES\SND\MOD.DXE` is
      ibxm (`moddec.c` and `ibxm.c`) for `.MOD`, `.S3M`, and
      `.XM`, one library and one file. `MODULES\SND\MIDI.DXE` is
      `midi.c` and `gm_bank.c` for `.MID` and `.MIDI`. DOS MIDI
      still calls `plat_opl_write` in the program. Nuked OPL3 stays
      in the Linux link. Opening a file loads only that format's
      module. A WAV leaves MP3, the tracker module, and MIDI out.
      That DXE stays loaded while a sound window is playing it,
      and unloads when the last of those windows closes.

      The module loads when that file opens and unloads when the
      last clip of that format closes. Stop leaves it loaded. A
      same-format replace loads the new file first. The format
      adapters stay in the program. `finder-linux` still links
      the decoder sources.

      `size` on FINDUI.EXE is text 2,947,568, data 55,296, and
      bss 410,624. Text is 283,648 bytes under the 2026-12-06
      measurement. The four DXE files are 50,212 bytes. `nm`
      finds none of `_wav_open`, `_mp3_open`, `_mod_open`, or
      `_midi_open`. `make test-snddxe`, `make dos`, `make linux`,
      `make test-install`, `make test-help`, and `make test-audio`
      passed. The guest test decodes a Layer III file through
      `MP3.DXE`. A parallel `dxe3gen` had published a module that
      mixed in MIDI bytes and page-faulted on open. The publish
      check rejects a relative relocation that is not a call or
      jump.

- [x] **Keep libcpuid rows only for processors with no brand
      string.** About uses `brand_str` when CPUID leaves
      `0x80000002` through `0x80000004` return one, and
      `cpu_codename` only when that string is empty
      (`name_from_id` in `src/platform/cpuid_name.c`).
      `cpu_identify` still walks all of `cpudb_intel[]` and
      `cpudb_amd[]`. Each row is 180 bytes, and one reference keeps
      the whole array: `recog_intel.o` is 94 KB and `recog_amd.o`
      is 66 KB. Delete the rows whose processors return a brand
      string. That is Pentium III Coppermine and later, every
      Pentium 4 and Core, and AMD Athlon (K7) through Zen. A Katmai
      stepping that returns the string needs no row. A Katmai that
      does not keeps the family 6 model 7 row. Keep one row per
      family and model for the rest: Intel 486, Pentium, Pentium
      MMX, Pentium Pro, Pentium II, and the early Celerons; AMD
      486, K5, K6, K6-2, and K6-III. Brand-pattern rows that only
      separate Xeon from Celeron do not apply when the string is
      empty. Keep a Centaur row only for a chip that leaves the
      string empty. A processor with no CPUID instruction stays on
      `plat_cpu_label` (80286, 80386, 80486, or Pentium or higher)
      and does not enter libcpuid. On a processor that has a brand
      string, About stays that string.

      The lookup now runs only for an empty brand string and
      requires the full model for a model-specific name. The
      original IDT WinChip C6 has a fallback row. Shared Pentium II
      and early Celeron signatures use the same fallback name.
      The rebuilt FINDUI.EXE is 157,184 bytes smaller.
      `make test-plat` covers the CPUID brand and legacy fallback
      paths, including Katmai, K6-2, and WinChip C6. The DOS and
      Linux builds and `make test-help` passed.

- [x] **Keep the drag outline only while the pointer is dragging.**
      `UI_OUTLINE_MAX` is 4096 because a folder holds
      `FS_MAX_ENTRIES` names (2048) and an icon view stores two
      boxes per name, the icon and the caption. Each `UiBox` is 20
      bytes. `ui_core.c` keeps two copies for the whole session:
      `g_ol_box` is the outline on screen, and `g_ghost` is the next
      position. That is 160 KB of BSS from startup until quit. A
      window move, a resize, and a marquee use one rectangle. The
      desktop holds 32 icons. Build the next outline into the same
      array after the old one is erased. `outline_commit` already
      erases the drawn set before it copies `g_ghost` over it.
      Filling `g_ol_box` at that point removes the second array.
      Allocate that one array when a drag starts and release it
      when the button goes up. Nothing is dragging at startup, so
      the About line drops by the full 160 KB. A drag of every name
      in a folder needs one 80 KB block. Use a DPMI block, the same
      way a picture buffer of 32 KB and up does, so the line falls
      again on release. Skip boxes that sit outside the screen. At
      1024×768 an icon view shows on the order of a couple of
      hundred outlines, and a list shows a few dozen rows. The
      stroke loop already walks every stored box on each mouse
      move, including the ones that are clipped away. The files
      that are off screen still move. They do not each get a dotted
      shape.

      The two 80 KiB arrays are gone from the DOS object. Finder reuses
      one 80 KiB block during an icon drag, releases it before handling
      the drop, and falls back to one rectangle if allocation fails.
      Headless tests cover buffer reuse, screen-edge clipping, and
      cleanup on release. The native DOS platform test confirmed that
      the allocator returns DPMI pages on free.

- [x] **Give `FINDER.EXE` a 64 KB stack.** After each launcher link,
      `make dos` sets the DJGPP stub's `minstack` with
      `stubedit minstack=64k`, reducing the launcher stack by 448 KB.
      DJGPP startup uses the larger of `_stklen` and the stub value.
      `_stklen` is 0, so the stub sets the floor. `spawnv(P_WAIT)`
      starts `FINDUI.EXE` with its own 512 KB stack. About reports
      memory for `FINDUI.EXE`. Both stub values were verified after
      `make dos`, and `make test-run-dos` passed with a 64 KB
      launcher stack.

- [x] **Load Help from a zip instead of embedding it.** Finder
      reads the requested Markdown topic from `HELP.ZIP` beside
      the executable, including in the Linux build. The topic
      strings that took about 92 KB in the DOS `topics.o` are out
      of the Finder link. The current topic is released when Help
      closes. `scripts/txt2c.py` generates only the install topic
      for installer builds. `INSTALL.EXE` keeps `install.md`
      embedded.

      Both release archives ship `HELP.ZIP`. The installer
      requires it alongside its other runtime files and copies it
      beside `FINDER.EXE`. The DOSBox runner stages it as well.
      The error names a missing archive or topic file and also
      covers an unreadable archive. It appears over an open
      picker and preserves any open Help page and its history.
      Finder has no embedded fallback.
      `make test-help`, `make test-help-ui`, and `make test-install`
      cover ZIP topics, navigation and failure, and installation.

- [x] **Measure `-Os` and `--gc-sections` on `FINDUI.EXE`.** The
      DOS UI was compiled at `-O2` and linked without
      `--gc-sections`. The launcher already passes
      `-ffunction-sections`, `-fdata-sections`, and
      `-Wl,--gc-sections`. `FINDUI.EXE` now compiles with `-Os`
      and `-ffunction-sections`, and the link passes
      `-Wl,--gc-sections`. Linux, the installer, and the DOS test
      programs stay at `-O2`.

      `-fdata-sections` is left off. The DJGPP linker script puts
      `.bss.*` in the loadable `.data` section, so that flag moved
      the zeroed arrays into the loaded image. That link was text
      3,231,216 and data 471,040 (loaded 3,702,256), 12,800 bytes
      larger than `-O2`.

      The kept link's loaded image (`.text` + `.data`) is
      3,289,072 bytes: text 3,231,216 and data 55,296. The `-O2`
      image was 3,689,456 (text 3,607,536, data 81,920). The
      saving is 400,384 bytes. `.bss` stays 660,480. DOSBox-X
      started `FINDER.EXE` through `ui_init` and `menus` at
      640x480.

- [x] **Allocate the copy buffer, the CD tables, and the connection
      list when they are used.** Together they are about 85 KB of
      BSS from startup until quit. The empty desktop does not need
      them.
      The copy buffer in `src/fs/ops.c` is `g_buf`, 32 KB. Only
      `copy_file` reads into it. Allocate that 32 KB when a copy
      starts and release it when that copy finishes. A copy that
      cannot get the buffer fails with the not-enough-memory alert.
      Use a DPMI block, the same way a picture buffer of 32 KB and
      up does, so the pages come back on release. An ordinary
      `malloc` drops the startup line by 32 KB, and the first copy
      puts those 32 KB back for the rest of the session.
      The CD tables in `src/fs/cdaudio.c` are `g_toc[26]`, about
      31 KB. Each entry is one disc, about 1.2 KB. The cache exists
      so a playing or paused drive is not read again. Keep a
      pointer per letter and allocate a table only when that letter
      is read. Startup pays nothing. One disc costs about 1.2 KB.
      That copy stays while the drive is busy, because a new folder
      or Get Info uses the stored table.
      The connection list in `src/net/profile.c` is
      `g_profiles[24]`, about 22 KB. The cap of 24 stays. Allocate
      the list when the profiles are loaded, sized to the number
      that were saved, and grow it when one is added. No
      connections means no array. Three connections are about
      3 KB. The list still lives for the session after that,
      because remote paths use it.

      DOS object BSS fell by 86,192 bytes across these three files.
      The copy tests cover buffer reuse, cleanup on cancel, and
      preserving the destination when allocation fails. The application
      tests cover growing, reloading, and emptying the connection list.
      CD cache reuse and native DPMI page release checks passed.
