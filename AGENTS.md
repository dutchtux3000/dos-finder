# DOS Finder

32-bit DPMI file manager. Ship `bin/FINDER.EXE` (launcher) with sibling `bin/FINDUI.EXE` (UI; DJGPP + CWSDPMI). Always start `FINDER.EXE`. Iterate with `bin/finder-linux` (MGRX X11). `make` is `make linux`.

`README.md` and `docs/README.md` still call the editor unfinished. `src/apps/editor/` is in the build, and `TODO.md` is the post-v1 backlog. When docs and code disagree, follow the code. Among the docs, `docs/DESIGN.md` is the contract. Shared pixels and widgets are `docs/UI-SPEC.md` and `docs/references/ui/`. Application windows are `docs/ui/`.

Follow [the UI agent contract](docs/UI-AGENT-CONTRACT.md) for Finder,
installer, and UI gallery changes. Review all callers of a changed shared
control and use the contract's verification checklist. Showcase new icons,
glyphs, and controls in the UI gallery in the same change.

For new or changed window pulldowns, follow the
[standard pulldown behavior](docs/UI-AGENT-CONTRACT.md#standard-window-pulldowns)
in Finder Settings. Reuse the toolkit's choice helpers and test opening,
dragging, keyboard selection and dismissal in the calling window.

Follow [docs/APPS.md](docs/APPS.md) when adding or moving a window, a menu,
or a command. Finder stays one program. The shell starts every window.
**A request for a new application means an on-demand DOS app bundle by
default.** Follow [Hosted applications](#hosted-applications) and
[the on-demand app design](docs/ON-DEMAND-APPS.md) before writing code.

## Commands

Host packages are listed in `README.md`. The pinned DJGPP `ar` and `ranlib` need `libfl.so.2` (`libfl2`; Fedora package `libfl2`). Icon and cursor scripts need `python3` and the stdlib `zlib` module.

Checksums are `scripts/pins.txt`. A mismatch stops the fetch. `make linux` runs `make bootstrap` when `libmgrxX.a` is missing. `make dos` runs `make bootstrap-djgpp` when `libmgrx.a` or `bin/CWSDPMI.EXE` is missing.

- `make bootstrap` — MGRX 1.5.1 X11 static library
- `make bootstrap-djgpp` — also DJGPP gcc 12.2.0, NASM 2.16.03, CWSDPMI r7, and `libmgrx.a`. `tools/djgpp/bin/i586-pc-msdosdjgpp-gcc -dumpversion` must print `12.2.0`. Watt-32 uses `tools/nasm/bin/nasm` unless `W32_NASM_` explicitly selects another executable

Day to day:

- `make linux` — `bin/finder-linux` and `bin/install-linux`. Copies `assets/README.TXT` to `dosroot/C/README.TXT` only
- `make run-linux ARGS='--800x600'` — also `--1024x768`. Default mode is 640×480
- `make dos` — `bin/FINDER.EXE`, `bin/FINDUI.EXE`, `bin/INSTALL.EXE`, the app bundles under `bin/APPS/`, and `bin/MODULES/SND` (`WAV.DXE`, `MP3.DXE`, `MOD.DXE`, `MIDI.DXE`). Also builds `bin/MODULES/PIC` (`STB.DXE`, `JPEG.DXE`, `TIFF.DXE`, `PCX.DXE`, `PCD.DXE`). The sound and picture decoders are not linked into `FINDUI.EXE`. Leaves the Linux binaries as they are
- `make release` — builds DOS and writes two archives. `build/finder-<FINDER_VERSION>.zip` contains the standalone download files at its root, including `APPS`, `MODULES/SND`, `MODULES/PIC`, and `CACERT.PEM` fetched from `https://curl.se/ca/cacert.pem`. `build/FINDER.ZIP` contains the FreeDOS metadata, runtime (including `MODULES/SND`, `MODULES/PIC`, and `CACERT.PEM`), license, and source archive. Build from a Git checkout. `make clean` removes the release ZIPs
- `.github/workflows/release.yml` publishes both archives only from a manual Actions run (`workflow_dispatch`). A push does not start it. The selected ref must be `refs/tags/v` plus `FINDER_VERSION`. `scripts/release.py --check-ref` rejects any other ref before the build. The job runs `make bootstrap-djgpp` and `make release` before uploading both ZIPs. The release title is `FINDER_VERSION`. Do not add a tag-push trigger unless asked
- `make run-dosbox` — copies all three EXEs, `CWSDPMI.EXE`, `APPS`, and `MODULES` into `dosroot/C` and mounts that directory as `C:\`. Set `DOSBOX` to pick the engine
- `make install` / `make install-dos` — installer only
- `make uitest` / `make run-uitest` — `bin/ui-gallery`. `make uitest-dos` — `bin/UITEST.EXE`

The compile checks use `-std=gnu11 -Wall -Wextra -Wshadow -Wmissing-prototypes -Wstrict-prototypes -Werror=implicit-function-declaration`. Use the [formatting workflow](#formatting-workflow) for C layout.

## Testing and completion

- Before changing behavior, identify the affected groups with `make test-list`.
  Preview a selection with `make test-list GROUP=editor`. Run the affected
  groups before marking a change complete. Use `make test-group GROUP=editor`
  or combine groups in one invocation, for example
  `make test-group GROUP='editor documents'`. Overlapping targets run once.
  Include affected callers of shared code and follow the UI contract.
- For a bug fix, add a regression case and show it fails before the fix
  where practical. For a feature, test normal use, boundaries, failure
  and recovery. Verify observable results and cleanup. For a refactor,
  run the affected groups and preserve behavior. For documentation-only
  changes, check the affected documentation and follow the Help rules.
- Keep portable checks runnable on Linux. Verify DOS-sensitive behavior
  with native DJGPP tests in DOSBox. Include DOS acceptance coverage for
  user-facing changes. If a group lacks the needed coverage, add or extend
  a test. Keep fixtures isolated and use local services. Drive Finder or
  the gallery only when the user asks. If automation is impractical, record
  the gap and a reproducible manual check.
- Register each new individual Make target in `tests/tests.mk` and
  `tests/manifest.csv` with its platform and feature groups. Verify it
  independently and through the group. Run `make check-test-tools` for
  changes to the inventory or runners.
- Report commands, outcomes, missing coverage and relevant artifact paths.
  Check Make's exit status as well as DOS results. A failed, blocked,
  skipped, timed out or unfinished required check leaves the work
  incomplete. Report the reason and keep the backlog entry open until
  required checks pass. Include applicable builds, formatting, Help and
  documentation updates before moving a completed entry under Done.

### Test commands

The [MCP workflows](docs/TESTING-DRILLDOWN.md#running-dos-workflows)
drive the real Finder or installer. Run `make test-smoke`, `make test-workflows`,
`make test-ui-regression`, `make test-editor-pilot` or their matching groups
only when explicitly requested. The same applies to `make test-all` (all
registered targets including MCP) and `make test-release` (the full suite
followed by the existing local release build). Keep MCP out of the regular
Linux and native DOS suites and ordinary feature groups.

Run `make test` for fast Linux unit checks, `make test-linux` for all host
tests or `make test-dos` for the native DOSBox suite. Run `make test-doctor`
to check local prerequisites for both platforms, including clean builds.
Use `make test-report` after DOS tests for the latest guest modes and their
JSON and JUnit reports. Check Make output for build failures.
Run `make test-list` for the complete Linux and DOS inventory. Individual test targets build one or more programs and run every case. There is no name filter. The commands below are examples.

- `make test-fs` — filesystem. No MGRX and no `plat_clip.c`. Sandbox is a new `/tmp/finder-fstest-*`
- `make test-zip` — list, copy, password, compression method
- `make test-zip-lfn` — native DJGPP writable folders, ZIP extraction/drop rename Continue/Cancel, recursive copy under nested lookups, and LFN on/off transfers in headless Flatpak `com.dosbox_x.DOSBox-X`; isolated guest under `build/zip-lfn-test-*`
- `make test-install` — hard-disk copy rules, no graphics
- `make test-app` — selection routing, clipboard/menu policy, rename/delete, drag/drop, archives, and operation hooks against a fresh `/tmp/finder-app-test-*` sandbox; no graphics
- `make test-app-memory` — per-app memory tracking on Linux with the headless MGRX memory driver. Checks runtime ownership, editor text, decoded picture buffers, shared decoder references, and cleanup
- `make test-app-memory-dos` — the same checks in native DJGPP under headless Flatpak `com.dosbox_x.DOSBox-X`, including shared decoder DPMI page accounting
- `make test-folder-state` — graphics-free folder selection, sort/layout isolation, long names, reloads, and lifetime
- `make test-folder-place` — folder window cascade steps; no graphics
- `make test-help` — Markdown layout/links, embedded ASCII topics, link targets, and installer sections; no MGRX
- `make test-help-ui` — headless Help window, links/history, topic switching, focus, and modal routing
- `make test-ui-controls` — shared control pixels, disabled states, slider ranges, label clipping, and popup hit testing; no graphics
- `make test-fileui` — filesystem progress formatting, counts, paths, and phase transitions; no graphics
- `make test-ui-handlers` — headless toolkit link without filesystem/application objects, event routing, generic window capabilities, modal overlays, and progress ownership
- `make test-editor` — buffer mutation, wrap, caret, word motion, and limits; no MGRX headers or library
- `make test-editor-view` — headless pixel hit testing, wrap resize, content size, caret reveal, and scroll clamping
- `make test-settings` — settings geometry/focus, keyboard timing, INI round trips, first-use guide persistence/failures, and test field
- `make test-picture` — codecs, compiled `-std=gnu11`, fixture `docs/references/formats/example.pcd`
- `make test-picdxe` — the picture codec suite through the DOS decoder modules, plus shared references, page release, and missing-module errors in headless Flatpak `com.dosbox_x.DOSBox-X`
- `make test-picture-info` — source metadata cache, archive spill cleanup, Info command, and diagnostics without graphics
- `make test-sound-info` — WAV, MP3, MIDI, MOD, S3M, and XM header facts, archive spill cleanup, and diagnostics without graphics or a sound device
- `make test-damage` — dirty rectangles
- `make test-platform` — allocation/input backends and UI hardware-repeat/preview policy; no graphics
- `make test-platform-dos` — native DJGPP block/page-release checks and mocked BIOS/mouse interrupt requests in headless Flatpak `com.dosbox_x.DOSBox-X`; isolated guest under `build/platform-test-*`
- `make test-volume-dos` — native DJGPP removable-label query order, size failures, MSCDEX descriptor fallback, and opt-in diagnostics with mocked DOS calls in the same headless DOSBox-X sandbox
- `make test-cd-dos` — MSCDEX audio disc info, track info, play, stop, and resume with mocked DOS calls in the same headless DOSBox-X sandbox. No disc and no sound card
- `make test-rescan-dos` — DOSBox `Z:\RESCAN.COM` or `Z:\SYSTEM\RESCAN.COM` lookup and spawn for drive C: in headless Flatpak `com.dosbox_x.DOSBox-X`. The host adds a file after the guest caches `C:\`. Isolated guest under `build/rescan-test-*`
- `make test-plat` — DOS path normalization and limits, DOS version, CPU label formatting, and a known libcpuid identify result
- `make test-kbd` — INT 15h hook. Needs the DJGPP tools and Flatpak `io.github.dosbox-staging`. The guest directory is `build/kbd-test-*` (Flatpak cannot see `/tmp`)
- `make test-mixer` — headless mixer window, immediate levels, save on close, unsaved levels on quit, mute/restore, failure alerts, and Linux PCM/MIDI separation; no sound device
- `make test-audio` — WAV, MP3, MIDI, and tracker module (MOD, S3M, XM) decode. No sound card, ALSA, Nuked OPL3, or MGRX. Host gcc, `-std=gnu11`. The DOS decoders stay linked into this program
- `make test-snddxe` — DOS sound DXEs in headless Flatpak `com.dosbox_x.DOSBox-X`: a real WAV read, symbol bind for MP3, tracker, and MIDI, DPMI page release, and load/unload log lines. Isolated guest under `build/snddxe-test-*`

`make test-fs` writes `C:/README.TXT` in its fresh temporary sandbox and checks that creating `DESKTOP` does not copy it. The repo `dosroot/C` is a different tree. Its linker wrappers test destination-specific 8.3 fallback, volume name limits, and premature directory EOF during prescan or transfer.

`make clean` removes the binaries above and `build/linux`, `build/dos`, `build/linux-install`, `build/dos-install`, and `build/gen`. `make distclean` also removes the fetched MGRX, DJGPP and NASM trees. Neither deletes `dosroot/`.

## Where code lives

- `src/launch/launch.c` is the DOS `FINDER.EXE` launcher for sibling `FINDUI.EXE`; do not embed or extract the UI. `src/shell/main.c` is the Finder UI loop. `src/install/install.c` is `INSTALL.EXE`. `src/uitest/gallery.c` is the UI gallery
- `src/ui/` owns generic chrome and widgets. `src/shell/window.c` applies Finder window-kind defaults and the 16-folder limit. `src/shell/desktop_model.c` owns desktop filesystem metadata; drag destinations stay private to the drag controller. `src/fileui/` owns filesystem-specific fields, pickers, icon classification, and progress formatting; `src/res/resources.h` declares application art. `src/fs/` is logical DOS paths and mutations. OS calls go through `src/platform/plat_linux.c` and `plat_dos.c`. `src/apps/editor/`, `src/apps/viewer/`, `src/apps/picture/`, and `src/zip/zipio.c` are the text editor, file Viewer, Picture Viewer, and ZIP boundary. `src/apps/sound/` is the WAV, MP3, MIDI, and tracker-module (MOD, S3M, XM) player. Those formats sit behind `src/apps/sound/clip.h`; a new format is a `SndFormat` row in `src/apps/sound/formats.c`. On DOS the decoders are `MODULES\SND\WAV.DXE` (`wav.c`), `MP3.DXE` (`mp3dec.c`), `MOD.DXE` (`moddec.c` and `ibxm.c`), and `MIDI.DXE` (`midi.c` and `gm_bank.c`). Opening a file loads that format's module and releases it when the last clip of that format closes. Linux still links the decoder sources. Get Info stays in the program. `src/apps/cd/cdplay.c` is the audio CD player. The two do not share a window. PCM is `plat_audio_linux.c` (ALSA, `-lasound` on `finder-linux` only) and `plat_audio_dos.c` (Sound Blaster 16). The installer and the gallery do not link the player. The mixer is `src/apps/mixer/mixer.c` and shares `src/apps/sound/volume.c` with the player. The sound window is a position slider, a Play/Pause button (`gfx/glyphs/play.png` while stopped or paused, `pause.png` while playing), a Stop button (`stop.png`), the status in PC6x8, and the elapsed/total time in PC8x8. When that window is front, the menu bar is the DF menu, File, Controls, Window, and Help. Controls is Play or Pause (Space) and Stop (Ctrl+S). The row reads Pause while the file is playing and Play while it is paused or stopped. File is Open (Ctrl+O), Close (Ctrl+W), and Sound information (Ctrl+I). When the CD window is front, the menu bar is the DF menu, File, Controls, Tracks, Window, and Help. File is Open (a submenu of CD-ROM drives), Close (Ctrl+W), and Track information (Ctrl+I). Controls is Play or Pause (Space), Stop (Ctrl+S), Previous (Ctrl+Left), and Next (Ctrl+Right). Tracks lists the playable tracks of the selected drive. The CD window adds icon-only Prev and Next (`prev.png`, `next.png`) and one row with a CD-ROM list a quarter of that row wide beside a wider track list. The closed window is 320 px wide. An empty CD-ROM list or an empty track list is dotted, and a click does nothing. Play/Pause and Stop are dotted then too, and a click does nothing. Prev is disabled when there is no previous track, and Next when there is no next track. The mark is dotted, and a click does nothing. The sound window does not have those controls and is shorter. Opening the CD-ROM list or the track list does not change the window height. The list is drawn with its own clip (`UiWindow.draw_popup` and `pop_x`, `pop_y`, `pop_w`, `pop_h`) and can hang past the frame. When the rows do not fit under the button, the list shifts up and can hang above the window. It stays under the menu bar. Rows scroll only when the list is taller than that screen space. A click on the hanging list reaches the window. A click outside the window and outside the list closes it. The drive plays the disc. When a playing track finishes, the next track starts from the beginning when the disc has one. The last track returns to its start and shows Stopped. `FINDER.INI` `soundbg` defaults to 0: a file pauses while that window is not front and resumes when it is front again. `soundbg` 1 keeps a file playing. A disc keeps playing either way. **Continue playing out of focus** is the last row of the sound player Controls menu, under a separator, and choosing it saves immediately. Dialogs, the folder picker, and progress call optional `UiHandlers` `idle_tick` / `idle_wake` so an alert keeps both players going. Copy, Move, and Delete pause a file until the operation ends. Search pauses a playing file until the walk ends and then resumes it. A file that was already paused stays paused. A disc keeps playing during a search. The disc pauses only while a Copy reads that disc. A paused disc stays paused. Move and Delete leave the disc playing. Get Info on a WAV, MP3, MIDI, MOD, S3M, or XM file adds a Sound group (`src/apps/sound/sndmeta.c`). It does not decode samples, synthesize MIDI, or run the module replayer. WAV, MP3, and MIDI show the length. A module shows its title. Get Info on an audio CD track adds a Track group with Length and Start. Kind is Audio track. The same window opens from a folder, from Search, and from the CD player's Track information. While that disc is playing or paused, Info and a new folder window use the table of contents already read and do not search the disc
- `src/platform/plat_memory.c` owns releasable byte blocks behind `plat_memory.h`; picture `pic_block_*` calls are compatibility wrappers. `plat_input.c`/`plat_input.h` own BIOS repeat, hardware driver cursor hide/show, and cursor presentation timing. Keep DOS includes and conditionals out of UI/codec code.
- `src/shell/app.c` coordinates initialization, quit/session saves, and video-mode changes. Selection/navigation is `selection.c`, ordinary file commands are `file_commands.c`, ZIP commands are `archive_commands.c`, file clipboard state is `file_clipboard.c`, Finder-bar enablement is `menu_state.c`, and drag/marquee state is `dragdrop.c`. The Finder bar is `finder_menu.c`. Bars that replace it are chosen in `src/host/menubar.c`. `operation_ui.c` supplies shared filesystem progress/confirmation hooks. Internal interfaces are `selection.h`, `file_clipboard.h`, and `operation_ui.h`; keep module state private.
- `src/apps/editor/buffer.h` exposes `EditorBuffer` and character-based operations without UI/platform dependencies. `EditorDoc.text` embeds that buffer; document identity and pixel scroll state stay in `editor.h`. Pixel hit testing, content sizing, and caret scrolling live in `src/apps/editor/view.c`/`view.h`.
- Folder windows store `FolderView *` from `src/shell/folder_state.h` in `UiWindow.model`. Filesystem `FolderModel`/`FolderEntry` contain listing data only. Keep selection, sorting, icon layout, and view mode in the application state; picker seeding uses `UiWindow.location`.
- Finder and the gallery share objects in `build/linux` and `build/dos`. The installer is a second compile into `build/linux-install` and `build/dos-install` with `-DFINDER_INSTALL`
- The gallery does not compile the shell application files (`app.c`, `finder_menu.c`, `desktop.c`, `info.c`, `prefs.c`), `src/apps/`, or `src/host/`. Finder, the gallery, and the installer register optional `UiHandlers` after `ui_init`. Keep application policy behind those callbacks and document input in `UiWindow.event_content`; do not add direct calls from `src/ui/` into Finder, the shell, or an application.
- Sources listed in both `APP_SRCS` and `INSTALL_SRCS` (`ops.c`, `folder.c`, `ui_core.c`, `ui_cursor.c`, `icons.c`, and the rest of `INSTALL_SRCS`) must compile with `FINDER_INSTALL` set. That flag drops zip, the Open/Save picker, folder models, and every icon except disk, alert, info, and error. `INSTALL.EXE` always opens 640×480 and ignores `FINDER_RES` and the geometry flags

## Hosted applications

Build each new Finder application as `bin/APPS/<ID>.APP/` with a
`MANIFEST.INI` and a loadable `MAIN.APP` DXE. Use a stable DOS 8.3 bundle
name. Linux links the provider for development. On DOS, keep the app
implementation out of `FINDUI.EXE`. A menu entry, a window under `src/apps/`,
or a Linux build alone does not satisfy an application request.

Search, Settings, Help, About, and Get Info are existing resident Finder
features. Keep ordinary shell commands and dialogs in their owning feature.
Use a resident implementation for a new application only when the user
explicitly requests it. Sharing the Finder menu bar does not imply residency.
Sound Mixer is a bundled app that uses the Finder bar.

### Public app SDK versioning

Use one public app ABI version per Finder release cycle. Check
`sdk/finder_app.h` at the latest Finder release tag on the current
release line before proposing a bump. When the first compatible SDK
addition needs a new minimum host minor, increment the tagged minor
once. Use that unpublished ABI version for subsequent compatible additions
until the next Finder release tag.
Finder release versions and app ABI versions advance independently.
The `v1.1.0` tag shipped app ABI `1.0`. The next release cycle uses app
ABI `1.1` for all compatible additions made since that tag.

Append fields to sized records and preserve the layout of tagged
interfaces. Check record sizes before using appended fields, especially
when testing against intermediate development builds. Keep the SDK
header, apps' minimum host versions, compatibility fixtures, and SDK
documentation in sync.

### New application checklist

1. Choose a working example. Use Calculator and `sdk/calculator.mk` for the
   public SDK. Use the SDK's document and session services for new document
   apps. Existing bound-window apps use the same DOS entry point and
   declare `NativeABI=1` for the matching Finder build's internal imports.
2. Add the manifest, SDK build rules, and Linux and DOS build integration.
   Check the DOS object list, bundle dependencies, and clean target in
   `Makefile`. Update `scripts/run-dosbox.sh`, `scripts/release.py`,
   `src/install/files.c`, and installer and DOS test fixtures together.
3. Discover the installed bundle through `src/host/app_catalog.c`. Support
   **DF > Applications**, pinning in Settings, and opening the bundle.
   Never synthesize a DOS catalog entry or fall back to resident code
   when a bundle is missing. Keep linked fallbacks Linux-only.
4. For file apps, define supported types, **Open With**, default associations,
   and session restore behavior. Route file commands through the same provider.
   A general-purpose viewer can accept any file by explicit choice without
   taking over defaults. Restore eligible documents with **Remember open
   windows** using the original app and view state.
5. Document launch paths and limitations in Help and `docs/APPS.md`.
   Include a **Keyboard shortcuts** table in every new application's Help
   topic and link it from General Shortcuts. Follow the Help rules below.
6. Run `make linux`, `make dos`, and the affected test groups. Verify the
   actual bundle in native DOSBox tests. Check discovery without loading,
   launch, missing bundle and recovery, shared ownership across windows
   where supported, and memory release after the last window closes and
   callbacks finish. Exercise file routing and session restore when applicable.
   See `tests/app_memory_test.c` and `tests/picture_app_dos_test.c` for
   examples. Report the bundle path and test results.

### Window ownership and menus

Built-in and SDK apps must use the same runtime memory tracking. The
app host assigns ownership handles at runtime and uses them to attribute
allocations. The platform allocator treats handles as opaque. Keep
app-specific IDs and names out of the platform allocator. Count shared
resources once under **Finder and shared**.

`docs/APPS.md` is the boundary. The shell, the desktop, and folder windows live in `src/shell/` and start every window. The other windows live under `src/apps/`. These directories own their windows, and a menu file when that window replaces the bar:

- Text editor: `src/apps/editor/`, menu `src/apps/editor/menu.c`. It opens text only (`editor_open_file`). `editor_open_path` and `editor_open_text` in `src/host/open.c` route a path.
- Viewer: `src/apps/viewer/`, menu `src/apps/viewer/menu.c`. File > View file (F3) inspects files without executing them. DOS loads `APPS/VIEWER.APP/MAIN.APP`.
- Picture: `src/apps/picture/`, menu `src/apps/picture/menu.c`.
- Sound player: `src/apps/sound/`, menu `src/apps/sound/menu.c`.
- CD player: `src/apps/cd/`, menu `src/apps/cd/menu.c`.
- Calculator: `src/apps/calc/`, menu `src/apps/calc/menu.c`.
- Search window: `src/apps/search/`. The walk stays `src/fs/search.c`. Finder bar.
- Mixer: `src/apps/mixer/`. Levels stay `src/apps/sound/volume.c`. Finder bar.
- Settings: `src/apps/settings/`. `FINDER.INI` stays `src/shell/prefs.c`. Finder bar.
- Help: `src/apps/help/`. Finder bar.

Shared menu rows are built in `src/host/menuutil.c`. Finder chooses the bar
in `src/host/menubar.c` and supplies DF for every bar. Bundles register their
menus through the SDK or through private callbacks for bound windows. Sound
Mixer requests the Finder bar through the SDK. Search, Settings, Help,
About, and Get Info keep the Finder bar. Shared command IDs stay in
`src/shell/menus.h`. App-specific IDs stay with the app. An application
includes another application only through that application's public header.
Keep direct MGRX calls out of `src/apps/` and route them through Finder's host or UI toolkit APIs.
Do not split these into separate programs unless a later task asks.

UI controls used in more than one place must come from the UI toolkit in
`src/ui/`. Share their drawing and common interaction helpers there; keep
window layout, data, and application actions in the caller. Do not create
part-specific copies of a shared control. A control used only once may
stay with the part that uses it; move it into the toolkit when reused. Keep application rules outside
`src/ui/`: use capabilities, generic callbacks, and caller-supplied text or
art. Toolkit sources must not include `shell/`, `apps/`, `fs/`, or `fileui/` headers.
Use `app_window_create` for Finder defaults; raw `ui_window_create` does
not interpret kind tags or enforce the folder limit. Keep service state
private, and use generic modal/overlay routing instead of changing modal
ownership flags to dispatch a window's input.

## C dialect

Application sources are `-std=gnu11`. No `//` comments, mixed declarations, `for (int ...)`, `stdbool.h`, or VLAs.

## C style

- Indent with four spaces. In a function definition, put the return type,
  function signature, and opening brace on separate lines. Put the opening
  brace for a control statement on the same line as the statement.
- Put local declarations at the start of their block, with a blank line
  before the first statement. Aim for 88 columns and break long expressions
  before binary operators.
- Use braces for loops, `if`/`else` chains, and multiline conditions or
  bodies. A standalone `if` with a simple early `return`, `break`, or
  `continue` may fit on one line.
- Use `FINDER_TRUE` and `FINDER_FALSE` from `src/shell/types.h` for explicit
  boolean values in application code. Toolkit code uses `0` and `1` for
  boolean literals to keep the toolkit independent of the shell. Use
  numeric values for counts, indices, and status codes. Predicates can
  return a comparison directly. DJGPP `<dos.h>` already defines `TRUE`
  and `FALSE`.
- Group standard and external headers before project headers where include
  dependencies allow it. Keep dependency-sensitive order intact.

### Formatting workflow

Use **clang-format 22.1.8** with the root `.clang-format`. Check
`clang-format --version` before formatting. Run `clang-format -i` on the C
sources and headers you edit in `src/`, `sdk/`, and `tests/`. Review brace
choices, declaration spacing, boolean literals, and include groups by hand.
The formatter preserves include order. Generated and vendored C stay
outside the formatter's scope.

Run the full formatting check from the repository root.

```sh
clang-format --version | grep -Eq '(^| )version 22\.1\.8( |$)' &&
    git ls-files -z -- 'src/*.[ch]' 'sdk/*.[ch]' 'tests/*.[ch]' |
    xargs -0 clang-format --dry-run --Werror
```

## C library boundaries

These units include a C11 header and keep their own include paths. `src/apps/picture/pic_stb.c` includes `third_party/stb/stb_image.h` with `STBI_NO_JPEG`. `src/apps/picture/pic_jpeg.c` uses IJG libjpeg 10 in `third_party/libjpeg/` for full RGBA and streamed viewer rows. DOS loads it through `MODULES/PIC/JPEG.DXE`. `src/apps/picture/pic_tiff.c` includes `tiffio.h`. The vendored libtiff objects in `third_party/libtiff/libtiff` build `-std=gnu11` into `build/*/libtiff.a`. `src/zip/zipio.c` and `third_party/zip/` build with `-std=gnu11 -DZIP_HAVE_SYMLINK=0`. `src/apps/sound/mp3dec.c` includes `third_party/minimp3/minimp3.h` (CC0). `src/apps/sound/moddec.c` includes `third_party/micromod/ibxm.h` (BSD-3-Clause). Other application files do not include `ibxm.h`. `src/apps/sound/opl3.c` includes Nuked OPL3 (`third_party/nuked-opl3`, LGPL-2.1) and is Linux-only. `src/platform/cpuid_name.c` is the only application file that includes `libcpuid.h` (that header includes `<stdbool.h>`). The x86 identify objects in `third_party/libcpuid` build `-std=gnu11` into `build/*/libcpuid.a`. Finder and the gallery link that archive. The installer does not. Other application files leave those headers alone. The zip recipe passes `-include unistd.h` because symlink support is off and the vendored file would otherwise call `ftruncate` undeclared. Leave `third_party/zip/` unchanged for that.

A native picture codec is a `PIC_IMAGE_EXTS` row in `src/apps/picture/picext.h`, a format-to-module mapping in `picdxe.c`, and source in `PIC_CODEC_SRCS`. DOS picture windows hold a reference to their decoder. One-shot decoding takes a temporary reference. Linux links the codecs directly. Get Info reads picture metadata without a decoder.

## Generated files and fetched trees

Gitignored: `build/`, `bin/`, `tools/djgpp/`, `tools/nasm/`, `tools/cwsdpmi/`, `third_party/mgrx-1.5.1/`, `dosroot/C/`, `dosroot/D/`.

| Edit | Rebuild writes |
| --- | --- |
| `gfx/icons/*.png`, `gfx/icons/icons.txt` | `build/gen/icons_data.h` |
| `gfx/icons/install.png`, `src/install/icon.txt` | `build/gen/install_icon.h` |
| `gfx/cursors/*.png`, `hotspots.txt` | `build/gen/cursors_data.h` |
| `gfx/glyphs/*.png` | `build/gen/glyphs_data.h` |
| `LICENSE` | `build/gen/license_text.h` (`g_license_text`) |
| every compile of `src/shell/about.c` | `build/gen/build_info.h` (`FINDER_BUILD_STAMP`, `FINDER_BUILD_HASH`, via `scripts/build_info.py`) |
| `src/platform/kbdhook.S` | `build/gen/kbdhook_bytes.h` (DJGPP `as` / `objcopy`) |
| `third_party/mgrx-1.5.1/fonts/pc8x14t.fnt` | `build/gen/pc8x14t.c` (editor text; `scripts/gallery_fonts.py --symbol`) |

`install.png` is absent from `icons.txt`. Opaque icon pixels must be exact MGRX EGA colors. Alpha below 128 is transparent. `make linux` and `make dos` run `scripts/fix-icon-ega.py` before `scripts/png2icon.py`. `#808080` snaps to `#AAAAAA`. Menu glyphs stay at most 15 px tall. Delete `build/gen/icons_data.h` to force the icon arrays to regenerate.

MGRX exists only in the fetched tree. `scripts/patch-mgrx.sh` applies `patches/mgrx-1.5.1-makedefs.env` and patches `grev_x11.c` so Linux reports Ctrl+Shift+arrow and Ctrl+0 through Ctrl+9. Leave MGRX `CCOPT` at `-std=gnu11`. JPEG, PNG, zlib, and GrGUI stay off. `scripts/build-mgrx-djgpp.sh` parses upstream `makefile.dj2`. DOS objects go in `src/dj2obj/`. A host `.o` inside `libmgrx.a` will not link into `FINDER.EXE`. `GrSetDriver("stdvga")` is a DOS fallback.

## Paths and copies

Linux file ops use logical paths such as `C:/DESKTOP/NOTE.TXT`. `plat_host_path` maps them under `dosroot/<letter>/`. Open that host path. `dosroot/C` is DOS `C:\`. `scripts/run-dosbox.sh` mounts that directory as `C:` and mounts `dosroot/D` as `D:` when the directory exists.

`A:` and `B:` are floppies. An empty `dosroot/<letter>.CD` next to `<letter>.VOL` marks a CD-ROM on Linux. `plat_disk_space` and `plat_volume_label` return empty for floppy and CD-ROM and do not touch the disc. `plat_media_space` and `plat_media_label` read the disc. On DOS an empty drive can hang or raise Abort/Retry.

New names go through `fs_valid_name(dir, name)`: DOS probes `_use_lfn(path)` per volume; Linux enables LFN. Without LFN, require `fs_valid_83`. Finder name fields hold 255 bytes and scroll; installer fields remain 12 characters. Logical/DOS path buffers are 260 bytes; Linux host buffers include the sandbox prefix and hold 4096. A `.ZIP` file is a folder through `src/fs/zipfs.c`. Copying the archive file itself is an ordinary file copy.

On DOS, `FindNext` is one global search. `dir_names_load` in `src/fs/ops.c` reads every name and closes the directory before creating or deleting children. Keep progress and cancellation callbacks outside this search. Even a nested `stat` can end it early without an error. `copy_file` opens both sides with `O_BINARY` so a Ctrl-Z byte is kept.

`fs_ensure_desktop` creates `DESKTOP` and does not copy a file into it. `assets/README.TXT` (CRLF, at most 50 columns) is copied to the install directory only.

## INI files

- Use the shared [INI API](src/fs/ini.h) for Finder-owned INI files. Resolve
  logical paths with `plat_host_path` before passing them to the API. Read
  with `ini_open` and `ini_read_line`. Use `ini_section` and `ini_value`
  to split records. Handle read errors separately from EOF and apply the
  format's policy for malformed and overlong lines.
- Keep each file's defaults, validation, key and section matching,
  duplicate handling, and migrations in its owning module. Preserve
  existing file formats and line endings. Bundle `MANIFEST.INI` files
  are read-only at runtime. Hosted apps use the SDK settings service for
  `APPDATA/<app>.APP/SETTINGS.INI`. [Public app SDK](sdk/finder_app.h)
- Save through `ini_save` with a sibling DOS 8.3 `.BAK` path. In the
  callback, use `ini_write_section`, `ini_write_key_value`, and
  `ini_write_int` for records. Use `ini_write_line` for comments and
  blank lines. The shared writer stages the update, checks writes and close
  before replacing the live file, and keeps the backup available if rollback
  fails. Load from the backup only when the primary is missing.
- For changes to the shared INI code, run `make test-ini` and
  `make test-ini-dos` along with the affected caller groups. Cover existing
  file formats, malformed records, and preservation of the prior file when
  a save fails.

## Logging

Add useful diagnostics when adding or changing blocking work: disk and archive
operations, startup, video mode changes, and drive queries. Use `plat_log` and
`plat_log_step` from `platform/plat.h`; keep logging opt-in through `--log`
(DOS also `/log`). Do not open separate files or print routine diagnostics
directly to stderr. Keep the installer build working.

Record the operation and relevant paths, its result, and numeric error plus
error text where available. Use `plat_msec` to time work, including failures
and cancellation. For compress/extract, distinguish the overall operation
from file processing; time individual archive entry reads/writes, including
temporary extraction during compression. Record drive-query entry before a
potential media wait. Do not add extra media probes just to populate a log.

Keep logs concise: no mouse moves, key repeats, paints, or per-buffer progress.
Never log file contents or passwords. Preserve operation errors and cleanup;
logging must not change behavior when disabled or when the log cannot open.
Check meaningful new logging behavior with the appropriate headless tests.

## Product constraints

Keep Help in sync when users need new information to use a feature or
interpret what Finder shows. Update only the most relevant topics in
`assets/help/`. Document controls, shortcuts, workflows, and limitations
users encounter, and maintain links to related topics. Create and register
a topic for a new user-facing feature or window. Update `install.md` when
the installer changes in ways users see.

Every application Help topic must include a `## Keyboard shortcuts` section
with a two-column `Shortcut` and `Action` table. Follow
[`viewer.md`](assets/help/viewer.md). Check the menu bindings and keyboard
handlers, including keys that change with focus or mode. Link back to
`[General Shortcuts](shortcuts.md)` and add the app to the **Application
shortcuts** list in `assets/help/shortcuts.md`. Keep both topics current
when shortcuts change.

Edit `assets/help/about.md` only when users need new information about
the About window itself. Put explanations of memory readings in
`assets/help/mem.md` when they help users interpret the numbers. Keep
developer-facing details such as allocation tracking, caching, internal
data structures, and code paths in `docs/`. Implementation-only changes
do not require Help edits.

Keep topics ASCII and use the supported Markdown syntax. Run `make test-help` after Help changes, and `make test-help-ui` when Help navigation or routing changes.

Homage is chrome and metrics. Leave Apple ROM fonts, `ICN#` icons, and trademarks in `docs/references/ui/` as references. Icon credits stay in the README License section. Application source is MIT (`LICENSE`). MGRX, DJGPP libc, CWSDPMI, `third_party/zip`, `third_party/stb`, `third_party/libtiff`, `third_party/libcpuid`, and `third_party/micromod` keep their own licenses. The About window shows `LICENSE` from `g_license_text`, so a license edit needs a rebuild.

When adding a third-party library, review its upstream license and attribution
notices. Check whether the root `LICENSE` needs an update and make any required
changes in the same task. Include required notices in the release archives.

`TODO.md` is the backlog. Implement the item the user names. When an item is complete and its checks pass, mark it `[x]` and move the entire entry from the open backlog to `# Done`, under the matching category (create that category there if needed). Include completed follow-ups in the entry. Do not leave checked items above `# Done` or duplicate them in both sections. Before reporting completion, verify that every item completed in this task appears once under Done and no completed item remains in the open backlog.

Pulldowns stay open after the click (`src/ui/ui_menu.c`). `UI_TRACK_MENU` is only for the press. Leaving it set after release busy-polls. Desktop focus is `active_win == -1`. Keep that when a window is still top of the z-order.

On DOS, Ctrl+0, Ctrl+1 and Ctrl+3 through Ctrl+9 arrive through the INT 15h hook in `src/platform/kbdhook.S`. The same hook stores Ctrl+[ and Ctrl+] as scans 0xD0 and 0xD1 (`getkey` 0x01D0 and 0x01D1) so they are not Escape or Alt+]. DOSBox Staging does not call INT 15h AH=4Fh, so those chords insert nothing there; Ctrl+[ and Ctrl+] still arrive as ASCII 27 and 29. `make test-kbd` injects the scans with `__dpmi_int`.

On bare DOS the stub loads `CWSDPMI.EXE` from beside `FINDER.EXE`. DOSBox supplies its own DPMI and skips that file. CWSDPMI r7 pages to `C:\CWSDPMI.SWP` unless it is started as `cwsdpmi -p -sD:\CWSDPMI.SWP` with `-s` last. `plat_mem_remaining` ignores the swap file. DJGPP `free` usually keeps the pages. Picture buffers use `pic_block_alloc` wrappers over `plat_block_alloc`; blocks of 32 KB and up prefer separate DPMI allocations so close can return them with `__dpmi_free_memory`, with malloc fallback on allocation failure. Module images use `plat_block_alloc_pages`, which prefers a DPMI block at every size, including the sound decoders under 32 KB. The DOS loader is `src/platform/dxe_dos.c`. `finder-linux` does not load modules.
