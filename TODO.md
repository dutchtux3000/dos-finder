# DOS Finder — post-v1 TODO

Steps 1–4 (PR1–PR15) are implemented. This file is the backlog after v1.
Authoritative look: [docs/references/ui/](docs/references/ui/). Metrics:
[docs/UI-SPEC.md](docs/UI-SPEC.md). Follow-ups listed in
[docs/DESIGN.md](docs/DESIGN.md) and [docs/BUILD-PLAN.md](docs/BUILD-PLAN.md).

Homage is chrome and metrics. Do **not** copy Apple ROM fonts, `ICN#` icons,
or trademarks. Keep the DF monogram (not a fruit) and original icons.

Open items are listed first. Done items are under the Done heading, in the same categories.

## Visual fidelity

- [ ] **Match the UI to the screenshot references.** Walk every PNG in
      `docs/references/ui/` against a live `make linux` / `make dos` frame
      and close the gaps in chrome, spacing, and widget drawing (not
      item-for-item File menu contents — that delta is Key Decision 22).
      At least:
      - `Desktop.png` — dither, 20 px menu bar, right-column icons, Trash
        at the bottom, label wrapping
      - `Files Window.png` / `Multiple Files Window.png` — striped vs
        inactive title, close box, zoom box, info strip, icon grid, scroll
        arrows, grow box overlapping both bars
      - `Menu.png` — pulldown border, 2 px shadow, inverted title, dotted
        disabled items, Command-key column
      - `Alert Dialog.png` / `Confirm Dialog.png` — left icon
        (double-line frame, rounded buttons and default-button ring are done)
      - `Open Dialog.png` / `Save dialog.png` — list + Drive/Open
        (or Save)/Cancel column, name field on Save
      - `About Dialog.png` — historical reference; shipping About is a
        single column (icon, version, credits, MGRX, mode, memory,
        DOS version, CPU)
      - `Text Editor Or Viewer.png` — 440×280 document chrome, File+Edit
        while the editor is frontmost, both scrollbars always drawn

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

- [ ] **Chicago-like original `.fnt`.** Load an original proportional
      bitmap (MGRX `.fnt` via `GrLoadFont`). Do not dump Chicago from a
      ROM or a copyrighted font file. v1 stays on `PC8x14`.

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

# Done

## Architecture

- [x] **Allocate compact folder listings and grow work buffers on demand.**
      Replaced the eight embedded 2,048-entry listing arrays with growing
      buffers, retaining both limits. Native directory and ZIP reads grow in
      one walk. Owned records keep names in a growing arena at their actual
      length. Folder view rows allocate for the current listing; search
      results grow as hits arrive, compact after completion, and preserve
      partial hits on Cancel or allocation failure. Search scratch listings
      use compact records without consuming folder-cache slots. Refresh
      reduces oversized listings, and the final reference releases storage.
      Folder views, search results/scratch listings, ZIP listing scratch,
      editor text, row indexes, and local file buffers use releasable platform
      blocks.
      Editor loads now normalize incoming local and ZIP text in place and
      adopt that same buffer, with payload capacity excluding its NUL byte.
      Caller-buffer ZIP reads preserve method, size, and CRC checks; failed
      loads preserve the previous document. Encrypted ZIP decoding retains
      its separate vendored workspace. Added editor allocation-peak,
      line-ending, file-growth, failure, capacity, guarded ZIP-read, CRC,
      and native caller-buffer page-release regressions.
      Editor allocation remains caller-supplied so its core has no platform
      dependency. Added growth/failure/recovery, sharing, limit, allocator,
      arena relocation, long-name/ZIP metadata, live search publication,
      log, and native DOS folder/ZIP/search page-release regressions. Updated
      Help and repaired headless test link dependencies. Linux and DOS builds,
      filesystem, folder-state, application, ZIP, editor/view, platform,
      native platform/LFN, installer, session, picture-info, and Help checks
      passed. AddressSanitizer and UndefinedBehaviorSanitizer checks passed
      with leak detection disabled under the sandbox. Removed the original
      approximately 4.19 MiB static listing pool.


- [x] **Separate toolkit mechanisms from application policy.** Window kind
      constants, Finder defaults, folder limits, and pool error reporting
      live in `app/window.c`/`window.h`; toolkit scrolling, wheel movement,
      and cursors use explicit capabilities. Desktop filesystem metadata
      lives in `app/desktop_model.c`; drag destinations remain private to
      application controllers. The toolkit receives only visual marks and
      highlights. Resource APIs are declared separately in `res/resources.h`.
      Moved LFN/8.3 and volume-label filters/validation, file icon selection,
      picker state/listings/seeding/media notifications, and file-operation
      progress formatting into `src/fileui/`. Plain fields use explicit
      capacity and optional filters. Generic progress panels receive text,
      range, cancellation availability, and owner identity. Keyboard code
      no longer includes preferences. Generic modal surfaces and overlay
      dispatch let Help keep the picker open without changing its ownership.
      Updated the design, UI specification, affected Help, and AGENTS rules.
      Linux/DOS Finder, installer, and gallery builds pass. Toolkit tests
      link without application/filesystem objects and cover arbitrary kind
      tags, capabilities, overlays, and progress ownership. `test-fileui`
      covers filesystem progress formatting; `test-session` verifies the
      application limits. All sixteen relevant headless targets passed:
      ui-handlers, fileui, help-ui, gallery, settings, mixer, calc, menu,
      app, session, install, platform, picture-info, ui-controls, help,
      and progress.

- [x] **Use toolkit controls across application windows.** Moved repeated
      checkbox, horizontal/vertical slider, glyph-button, disabled-button,
      disabled-popup, and choice-list drawing into `src/ui/ui_controls.c`.
      Settings, Info, Sound, CD Player, Mixer, Help, Progress, and the gallery
      use the shared controls. Choice lists share clipped labels, check
      columns, and border-safe row hit testing. Application layout and
      actions remain in callers. Added shared checkbox/thumb metrics,
      control pixel/range/clipping tests, UI specification and Help notes,
      and the toolkit reuse rule in `AGENTS.md`, with a one-use exception.
      Linux/DOS Finder, installer, and gallery builds pass, as do
      `test-ui-controls`, `test-ui-handlers`, `test-gallery`, `test-settings`,
      `test-mixer`, `test-picture-info`, `test-progress`, `test-help`, and
      `test-help-ui`.

- [x] **Avoid BIOS disk reads during DOS drive enumeration.** Replace
      `getmntent`, which reads floppy boot sectors through INT 13h,
      with DOS IOCTL 4409h logical-drive queries. Keep equipment-word
      floppy detection and MSCDEX CD-ROM discovery, including empty
      drives, SUBST/network letters, and timed opt-in scan diagnostics.
      `make test-volume-dos` covers the scan without media reads,
      capacity limits, transport failures, native DOS queries, and logs.
      Installer tests and Linux/DOS builds pass. The user confirmed
      that launching the rebuilt installer from CD-ROM works in 86Box.

- [x] **Move DOS memory and low-level input behind platform interfaces.**
      `plat_memory.c`/`plat_memory.h` own DPMI near-pointer setup,
      allocation handles, heap fallback, block resizing, and page release;
      picture allocation APIs remain thin compatibility wrappers.
      `plat_input.c`/`plat_input.h` own BIOS repeat configuration,
      hardware-repeat capability, mouse-driver cursor ownership, and
      presentation timing. UI retains focus, draft filtering, and sprite
      policy. Removed DOS conditionals and DPMI includes from UI and
      picture code; kept Finder, installer, and gallery builds working.
      Added `make test-platform` and `make test-platform-dos` for byte
      preservation, thresholds/overflow, input policy, mocked native
      interrupt requests, and real guest DPMI page release. The native
      2 MiB allocation returned all 512 consumed pages on free.


- [x] **Split application orchestration by responsibility.**
      Reduced `src/app/app.c` to startup, quit/session coordination, and
      video-mode transitions. Extracted selection/navigation, ordinary
      file commands, archive commands, file clipboard, menu policy,
      drag/drop and marquee tracking, and the filesystem-to-UI adapter
      into focused modules. Kept clipboard and gesture globals private;
      shared only selection queries, paste availability, and fresh
      operation hook tables through narrow internal headers. Preserved
      public command entry points, logging, cancellation, and cleanup.
      Added `make test-app` with real sandboxed file transfers, duplicate
      paste, cancelled cut retry, rename retargeting, deleted-folder
      closure, drag copy/move, archives, and operation policy checks.


- [x] **Give the editor buffer an independent interface.**
      `src/editor/buffer.h` exposes `EditorBuffer` and `editor_buffer_*`
      operations for text mutation, wrapping in character columns, line
      indexing, caret/selection, and word motion without MGRX, UI, or
      platform dependencies. `EditorDoc.text` embeds the buffer while
      paths, titles, and pixel scroll state stay with the document/view.
      Moved mouse pixel conversion, content sizing, and caret scrolling
      into `src/editor/view.c`/`view.h`; removed duplicated private
      declarations. Updated editor I/O, dirty/read-only consumers, and
      session tests. `make test-editor` now builds without MGRX headers;
      `make test-editor-view` covers hit testing, wrap resizing, content
      dimensions, caret reveal, and scroll clamping headlessly.


- [x] **Separate filesystem listings from folder view state.**
      `FolderEntry` and `FolderModel` hold filesystem data only.
      Graphics-free `src/app/folder_state.c` owns per-view selection,
      primary/anchor, icon positions, sort order, view mode, and title.
      Sorted item references leave shared listing records in canonical
      name order without duplicating filenames. Updated folder commands,
      refresh, drag/drop, and session persistence. Picker seeding uses
      `UiWindow.location`, without casting a window model. Migrated
      selection/sort cases to `make test-folder-state`; added independent
      view, layout, full-length name, reload/lifetime, and picker location
      regression checks.


- [x] **Isolate UI application actions behind registered handlers.**
      Finder, installer, and gallery register optional `UiHandlers` after
      `ui_init`. Core events, menu commands/checks, and picker media updates
      no longer call Finder/editor functions directly. Editor keys and
      selection drags use the window content callback. Removed empty
      application/editor stubs from installer and gallery. Added headless
      handler routing and toolkit-link checks with `make test-ui-handlers`.


## Visual fidelity

- [x] **Consistent confirmation button order and sizing.** Standard
      confirmation and prompt dialogs put Cancel first and confirmation
      last, with alternate actions between them. Labels grow buttons
      beyond their existing minimum widths; wider rows grow the dialog.
      Keyboard traversal follows the visible order while action results
      stay unchanged. File pickers, Settings, and progress layouts stay
      unchanged. Updated Help and the UI contract; headless dialog,
      toolkit, picker, and Help checks passed.
      Follow-up: Copy and Move overwrite questions use No and Yes in
      place of Cancel and OK, preserving No to all and Yes to all and
      existing action behavior. Updated folder Help; application and
      Help checks passed.

- [x] **Keep scrollbar tracks gray after resolution changes.** Rebind
      scrollbar and stripe patterns alongside the desktop pattern when
      graphics colors are rebuilt. Cached black/white handles no longer
      refer to old cells that picture palettes can recolor. Added a
      headless color-handle regression and updated Settings Help.
      Follow-up: match the supplied scrollbar pattern with staggered
      dark gray dots on EGA light gray, every row with a 2 px stagger
      (bitmap rows 22 88); keep idle tracks white. Updated the
      shared pixel contract, Help, and pattern/color regression.
      Shared control and Help tests, Linux and DOS builds passed.

- [x] **Dotted group borders.** Use a shared 1 px dotted frame for
      File attributes, Image, Settings groups, and the UI gallery,
      preserving the title gap and existing group dimensions.

- [x] **Alert dialog border thickness.** Match `Alert Dialog.png`:
      1 px black outer line, 2 px white gap, and 2 px black inner line.
      Keep the shared Confirm, Prompt, Progress, and bootup frames
      consistent, including the installer's bootup dialog. Open, Save,
      and choose-folder dialogs use the same border and gap.

- [x] **Rounded push buttons and default-button ring.** Match the
      normal outline in `Confirm Dialog.png` and the rounded 3 px
      default ring with a 1 px white gap in `Alert Dialog.png`.
      Pressed buttons keep the same rounded silhouette. Shared button
      rendering covers Finder, the gallery, and the installer.

- [x] **Square pulldown controls.** File directory and screen selectors
      have square corners in their idle, pressed, and focused states.
      Push buttons retain their rounded outlines and default rings.

- [x] **Tighter Mouse and Keyboard settings.** Reduce slider row spacing
      to 44 px, shorten group boxes, and bring the double-click test and
      keyboard test field closer to their sliders. Keep labels, focus
      borders, and hit targets clear and update page scroll extents.
      Follow-up: balance Keyboard group padding, give repeat labels room
      below the title, shorten Blink rate, and leave 12 px below the test
      field. Keep 16 px between groups and update the scroll extent.

## Rendering

- [x] **Keep local controls from invalidating the screen.** Settings section
      switches, scrolling, focus, draft controls, popups, and test fields
      repaint Settings only. Shared tracked-button release and field gestures
      use their window or a generic modal invalidation callback. Open/Save
      pickers bound navigation and field updates to the picker and ancestor
      menu; closing menus records the old hanging bounds before reset. Help
      popups, About buttons, Info feedback/refresh, and window setup use local
      damage too. Settings Apply uses local damage when desktop/date/time
      appearance and mode stay unchanged, and Cancel avoids a full redraw
      when no clock preview needs restoring. Retain full updates for shared
      formatting, desktop/mode changes, screen recovery, global refreshes,
      and full-screen scenes. Regression checks cover section switching with
      a maximized document behind Settings, button release, fields, modal
      routing, and hanging-popup cleanup. Settings, UI handlers, Help/UI,
      controls, installer, app, picture-info, Linux, and DOS checks pass.

- [x] **Skip covered window painting.** Subtract higher window bodies and
      solid offset shadows before painting lower frames/content. Fully
      covered content callbacks are skipped; partial windows paint through
      exposed clips. Preserve shadow corner gaps, hanging popup layers,
      desktop focus, and clipped caret registration. Generic popup callbacks
      remain conservatively transparent for occlusion. Pixel comparisons
      against the original painter cover stacked/combined occlusion,
      partial damage, popup visibility, movement/close, and 16-window stacks
      in `make test-ui-handlers`. Settings, help/UI, editor-view, Linux, and
      DOS checks pass. Debug rectangles still describe screen copies.

- [x] **Partial redraws for maximized editor edits.** Typing, deletion,
      equal-length replacements, Cut, Paste, and Clear invalidate changed
      rows instead of the whole window. Wrapped edits stop at the affected
      hard-line range when row counts stay fixed; row-count changes include
      shifted text and vacated rows. Update layout before collecting damage,
      repaint title/scrollbars separately, and skip no-op boundary deletion.
      Caret reveal still repaints the viewport when scrolling is necessary.
      Includes editor help and headless command/damage regression checks in
      `make test-editor-view`; editor, damage, help, Linux, and DOS checks pass.

- [x] **Optional redraw diagnostics.** `--debug-redraw` (DOS `/debug-redraw`) flashes final merged
      regions for 200 ms, marks full updates in red with their reason, and
      shows frame/rectangle counts, painted area, and paint/copy timings.
      F12 forces a full repaint, including in dialogs. Screen-only overlays
      restore from the backbuffer without adding damage, preserve drag
      outlines, and expire through idle deadlines. Includes help and headless
      pixel restoration, expiry, damage-reason, and modal-shortcut checks.

- [x] **Dirty-rect updates instead of a full-frame blit.** v1 redraws
      the whole 640×480 backbuffer and `GrBitBlt`s it to the screen on
      every dirty frame (`ui_frame`). Only invalidate and blit the
      regions that actually changed (moved window, caret, menu, dialog,
      icon invert). Keep the off-screen context if it still helps with
      flicker, but do not composite the entire desktop + all windows
      when a small rect is enough. Overlapping windows, drop shadows,
      and pulldowns must still clip correctly.

## Features (from the v1 follow-up list)

- [x] **Type-to-select** in folder windows and on the desktop.
      Typing selects the first case-insensitive prefix match in the current
      view order. Folder icon and list views scroll to the selection. A
      one-second pause starts a new prefix, and a miss keeps the selection.
      Updated Desktop and Folder Help. Verified Linux and DOS builds and
      headless application, folder state, UI routing, and Help checks.

- [x] **View pictures fullscreen.** Enter with Image > Fullscreen or F4
      to fit the picture against black. Hover at the top to reveal the
      menu bar. Previous, Next, and rotation work in fullscreen. Esc,
      F4, and Image > Exit fullscreen return to the window. Updated
      Pictures Help. Checked the Linux and DOS builds, menu and toolkit
      routing, and image fit and rotation with the MGRX memory driver.

- [x] **Play a fullscreen picture slideshow.** Image > Slideshow sits
      beneath Fullscreen and offers 5 sec, 10 sec, 30 sec, and 1 min.
      Playback follows Next image and wraps, waits for menus and dialogs,
      and stops on a failed advance or on leaving fullscreen. Stop
      slideshow keeps the current image fullscreen. Updated Pictures Help
      and checked timing, menu routing, automatic advancement, and the
      Linux and DOS builds.

- [x] **Remember Files window view options by location.** On close and
      confirmed quit, save view changes that differ from the configured
      default in `VIEWS.INI` beside `FINDER.INI`. Leave the file untouched
      when a view ends as it opened. Returning to the default removes its
      entry. General > Files Windows offers the five View menu choices,
      Remember open windows, and a confirmed clear for all locations or
      only FTP, floppies, and CDs. Performance moves to Screen. DOS paths
      include the drive and ZIP member path and match case-insensitively.
      FTP uses the profile ID and case-sensitive remote path. A removable
      drive marker permits clearing saved entries after it disappears.
      Startup-restored windows use the same saved views and default.
      Keep the launch snapshot's view when returning from another program.
      Align Settings pulldowns and Clear saved views at the right group
      inset. Put Clear saved views above Remember open windows in visual
      and Tab order.
      Temporary ZIPs opened from FTP and their member folders use the
      configured default and keep changes only while each window is open.
      Verify path matching, defaults, invalid entries, interrupted-save
      recovery, session behavior, and Settings confirmation and routing.

- [x] **FTP folders through libcurl.** Finder opens explicit
      FTPS and plain FTP folders. curl builds for this
      toolchain: DJGPP 2.04 or newer, which this tree has,
      plus the [Watt-32](https://github.com/gvanem/Watt-32)
      TCP/IP stack on DOS. The Linux build uses the host
      sockets and does not link Watt-32.
      Vendor a curl that still documents that DOS build.
      The curl license stays with the sources. Name curl,
      and Watt-32 on DOS, in the README. Finder stays
      `-std=gnu11`. Build libcurl with its own DOS flags.

      SMB is not this item. curl 8.23.0 removed `smb://`
      and `smbs://`. The older code spoke SMB1 only, needed
      NTLM from a TLS library, and could download or upload
      one named file. It could not list a share, so a
      window could not open it as a folder. Do not pin a
      curl older than 8.23.0 to get that back.

      Build FTP only. Leave out zlib and every other
      protocol. Explicit FTPS uses TLS through
      [Mbed TLS](https://github.com/Mbed-TLS/mbedtls), not
      OpenSSL. DJGPP OpenSSL stops at 1.0.2, which is why
      an OpenSSL build stays out. Vendor Mbed TLS under
      `third_party/mbedtls`. Pin the 3.6 LTS release
      v3.6.7 (Apache-2.0). The license stays with those
      sources. Name Mbed TLS in the README License section.
      Do not relicense it. Do not take 4.x: that line moves
      cryptography into TF-PSA-Crypto, and curl's Mbed TLS
      backend used here is the 3.6 line. Finder stays
      `-std=gnu11` and does not include `mbedtls` headers
      or call the TLS API. libcurl is the only caller.
      Build libcurl with the Mbed TLS backend and no other
      TLS library. The installer and the gallery do not
      link curl or Mbed TLS.

      TLS covers the control connection and the data
      connection (explicit AUTH TLS on the `ftp` transfer).
      A server that refuses TLS alerts and adds no volume.
      Do not fall back to cleartext. Verify the server
      certificate by default. On DOS
      there is no system CA store, so read a CA bundle
      beside the program. A missing bundle fails the
      connect the same way. Linux uses that bundle when it
      is present, and the host store otherwise. Lock each
      transfer to `ftp` and allow no redirect. A server
      must not send the program at a `file://` path or at
      another scheme. Use passive mode and binary type.
      Read and write the local file in binary mode.

      At startup, check local network support without waiting
      for the network. On DOS, detect a compatible packet
      driver. On Linux, try to create a TCP socket and close
      it immediately. Leave DHCP, DNS, server reachability,
      and TLS to Connect or Reconnect. Continue startup and
      show the local drives even when the check fails.

      Special → Manage Connections… opens the saved profile
      list with New…, Edit…, Delete…, and Connect. Keep the
      manager and its editing actions available offline.
      Connect remains enabled, rechecks local support, and
      shows a specific error if networking is unavailable.
      Store all profiles in a separate, versioned `CONNECT.INI`
      beside the executable. Each profile has a stable ID,
      display name, connection type, host, port, starting
      folder, and username. New and Edit offer FTP (explicit
      TLS) and FTP (no TLS). Explicit TLS stays the default and
      existing profiles keep their TLS setting. Renaming a profile
      keeps its ID. An empty username
      uses anonymous login. Prompt for a password when needed,
      keep it in memory until disconnect, and omit it from
      settings, window state, and logs. Disconnect before
      deleting a profile or changing its server settings.

      Connect verifies the certificate for explicit TLS and loads the starting
      folder before placing a connection icon below the local
      drives and opening its folder window. Failed or cancelled
      attempts leave the saved profile available for retry and
      add no icon or window. Connecting to an active profile
      raises its window, or opens its starting folder if all
      its windows are closed. Opening its desktop icon also
      opens the starting folder.

      Special → Eject is the disconnect command. It targets the
      frontmost remote folder's connection, a single connection icon
      selected on the desktop, or the connected profile selected in
      Manage Connections. All three use the same confirmation.
      Confirming ends the connection,
      removes its icon, and closes all its folder windows. Cancel
      leaves the connection open. Closing one folder window keeps
      the connection active.

      With Remember open windows enabled, `FINDER.WIN` records
      each remote folder's profile ID, remote path, and usual
      window state. Once the desktop is visible, ask once per
      profile whether to reconnect. Reconnect uses the same
      checks and password prompt as Connect and restores that
      profile's saved windows. Skip leaves them closed. A failed
      reconnect reports the error and leaves no connection icon
      or windows. Skip windows whose profile was deleted.

      The listing opens a folder window. Descending opens
      the next directory. Copy out downloads and copy in
      uploads, both through the existing progress dialog.
      Cancel aborts the transfer from the progress
      callback. Delete sends `DELE` for a file and `RMD`
      for an empty directory. Rename sends `RNFR` and
      `RNTO`. Names and sizes come from the `LIST`
      response. `NLST` is not enough: some servers omit
      directories. A line that cannot be parsed is skipped.
      One libcurl easy handle serves the live connection and
      its windows, with one transfer at a time. Closing a window
      can leave the connection live. `curl_global_init` runs once,
      on the first Connect.

      Preserve remote names within `FS_NAME_N`. A joined local
      path must fit `FS_PATH_N` and obey the destination volume's
      naming rules.

      Verify the pinned DJGPP build in DOSBox Staging with
      NE2000/Slirp and a guest packet driver. Verify a strong
      Mbed TLS entropy source for DOS, including in Staging.
      Test certificate-verified login, directory listing,
      download, and upload against a local explicit-FTPS server
      from the guest. Check that Finder still starts and the
      connection manager works with the packet driver absent.

      Add and register an ASCII connection topic in `assets/help/`
      and link it from the Special menu and window restore help.
      Cover managing profiles, connecting, the Eject contexts,
      the disconnect confirmation, reconnecting or skipping on
      restore, and the startup check versus server checks when
      connecting. Document the DOS packet driver, DOSBox Staging
      setup, CA bundle, and supported remote folder operations.
      Run `make test-help` and `make test-help-ui` when updating
      Help and its navigation.

      Verified with `make linux`, `make dos`, `make test-ftp-dos`,
      `make test-session`, `make test-help`, and `make test-help-ui`.
      The native Staging test checks binary transfer in both
      directions, spaces and punctuation in paths, rename, delete,
      cancellation, profile editing with the packet driver missing,
      and untrusted certificate rejection. Staging uses live host
      entropy when launched with the NE2000 package in `dosroot/C/driver`. Download
      files with File → Copy To. Upload files with Edit → Copy in
      the local folder and Edit → Paste in the remote folder.
      Local files can also be dropped into an FTP folder window,
      onto a folder icon inside it, or onto the active connection
      icon to upload to its starting folder. Paste and drops use
      the same overwrite confirmation, cancelled-upload cleanup,
      and destination refresh. Updated Connections and Folder Help.
      Verified the upload routes with `make test-app` and a
      255-character upload name in the server root with
      `make test-ftp-dos`. Both builds and the Help and progress
      tests passed.
      The plain FTP regression runs without a CA bundle or TLS entropy.
      The FTPS regression also checks refusal by a plain FTP server
      and failure when TLS entropy is missing.
      Dragging FTP files to a local drive, folder, or the desktop
      downloads copies. Drag and Copy To use the same destination
      name planning, including 8.3 names and collision suffixes.
      Verified with `make test-app`, and checked 255-byte remote
      file names over FTP and FTPS with `make test-ftp-dos`.
      `make test-app` checks Eject from the desktop, a remote
      folder, and Manage Connections, including cancellation and
      cleanup of the selected connection's windows.
      Active FTP and FTPS connections use an original server-and-globe
      desktop icon.
      Double-click or File → Open downloads an 8.3-safe temporary copy.
      Pictures and sound open in their viewers, ZIPs open as read-only
      folders, and text opens in the editor with Save As for local edits.
      Finder removes temporary copies after their last window closes and
      skips them when saving the window session. The Connections Help
      topic documents this workflow. Verified with Linux and DOS builds,
      `make test-app`, `make test-session`, and the Help tests.
      Previous image (Ctrl+Left) and Next image (Ctrl+Right) browse the
      source FTP folder in name order, wrap at the ends, and download
      each chosen image into the same viewer. The folder window can be
      closed while the connection remains active. Verified menu routing,
      cancellation, and temporary-file cleanup with `make test-calc`
      and `make test-app`. Updated the Pictures and Connections Help.
      Connecting and reading FTP folders show indeterminate progress
      with the current step and the latest FTP command verb. Command
      arguments stay hidden, and Cancel stops the request. Verified
      with `make test-app` and plain FTP and FTPS in DOSBox Staging.
      File → Get Info (Ctrl+I) displays the kind, connection and folder,
      file size, and available modification date from the FTP listing.
      It reads the selected listing entry without downloading the item
      or scanning remote folders. Image and sound groups are omitted.
      Verified long-name routing with `make test-app` and listing dates
      over FTP and FTPS with `make test-ftp-dos`. Updated Connections
      and Info Help.
      The manager buttons read New, Edit, Delete, and Connect.
      New and Edit use a Type pulldown for explicit TLS and plain FTP.
      The current choice is visible when closed, and the list supports
      keyboard selection and Escape. Verified with `make test-app`
      and the shared UI control tests. Updated Connections Help.
      DOS diagnostic logging records Watt-32 assertions and the data
      segment limit before Watt-32 shuts down. Verified logging and
      idle FTP and FTPS reconnects in DOSBox Staging.
      On DOS, Watt-32 handles DNS timeouts without curl arming a
      DJGPP alarm. The old build left an alarm pending after a successful
      listing. DOSBox Staging regression checks verify that FTP and FTPS
      listings and cancellation leave no alarm armed.
      Dragging a single desktop connection icon to the Trash uses the
      same disconnect confirmation and cleanup as Special → Eject.
      Verified with `make test-app` and documented in Help.
      LICENSE names libcurl, Mbed TLS, and Watt-32 in About. Both DOS
      release archives include their upstream notices. The README
      credits the original FTP connection icon.

- [x] **FTP download batches and recursive folders.** Copy To and
      drag-and-drop download the selection with one progress dialog.
      Selected folders include empty subfolders. Finder asks once when it
      discovers a direct subfolder of a selected folder. Cancel at that
      prompt leaves the destination untouched.
      Finder asks before changing destination names and gives colliding
      folder names a new name. Cancelling a transfer removes the partial
      file and keeps completed copies. Updated Folder and Connections Help.
      Verified with the Linux and DOS builds, the application, progress
      and Help tests, and the DOS FTP and FTPS transport tests.

- [x] **FTP Files window clipboard.** Cut, Copy, and Paste transfer
      files and folders between FTP or FTPS windows and writable local
      folders, and between open connections. Folders include nested and
      empty subfolders. A move within one connection uses a server
      rename. Other moves copy before removing their sources. A cut
      keeps unfinished items on the clipboard. Updated Folder and
      Connections Help. Verified with Linux and DOS builds and
      `make test-app test-help test-menu` and `make test-ftp-dos`.

- [x] **Per-connection FTPS certificate settings.** New and Edit can
      save a local PEM file for each explicit TLS profile or skip
      certificate and hostname verification while still requiring TLS.
      Clear restores the default trust store for that profile.
      New and Edit open separate modal windows over Manage Connections.
      The movable editor blocks input only to Manage Connections.
      The desktop, menus, and other windows remain available. The
      `...` button sits next to the PEM path. Save, Cancel, Esc, and
      the close box return focus to the manager.
      Editable fields show an I-beam when the pointer is over them.
      Updated Connections Help. Verified both builds, the headless
      application and Help tests, and `make test-ftp-dos`.

- [x] **Play MPEG-1 movies with pl_mpeg.** Tried and removed. Video
      files are a bridge too far for DOS Finder. Sound does not work.
      The picture is too glitchy. Playback is not performant on a
      Pentium 2, and it is unhandlable. Do not add MPEG playback back.

- [x] **Real Trash directory.** Each connected hard disk has a `TRASH`
      folder at its root (Linux `C:/TRASH`, and `D:/TRASH` when D: is a
      hard disk). Floppy disks and CD-ROM drives do not, and a zip file
      does not. A drop asks, then moves each item into the Trash on
      that same disk. A name already there is kept under the duplicate
      name (`NOTE (1).TXT` with long names, `NOTE.001` without).
      `TRASH.MAP` inside that Trash folder records each original path. The
      Trash window does not list it. A file already named `TRASH.MAP` is
      kept under another name. A map left at the disk root is moved into
      the folder. File → Put Away returns for a Trash window only: it sits after
      Duplicate, its shortcut is Ctrl+Y, and it is disabled elsewhere.
      A missing origin or a missing original folder leaves the item and
      explains why. Special → Empty Trash asks, then deletes the
      contents of every hard-disk Trash and clears those maps. Each
      folder stays, and the command is disabled while every Trash is
      empty. The folder is created when the first item is moved there.
      Startup does not create an empty Trash folder. Double-click opens
      the Trash on the disk where Finder is installed when that folder
      exists, and reports that the Trash is empty otherwise. File → Delete asks, then
      moves a hard-disk file or folder into that disk's Trash. A zip entry, a floppy,
      and a CD-ROM are still deleted after confirm. Shift+Delete asks, then
      deletes the selection. A hard-disk file or folder is removed and is
      not moved to the Trash. Disks are refused. A zip entry dropped on
      Trash is deleted after confirm and is not kept. The icon stays
      pinned at the bottom of the desktop column and shows paper in the
      can while any Trash folder has something in it. The earlier removal
      of Put Away from the rest of the File menu stays in the history
      below.

- [x] **Run EXE / COM / BAT** from Open / double-click, desktop,
      search, picker, and startup paths, with Confirm before running.
      BAT adds Edit for the built-in editor. The DOS build ships a
      small FINDER.EXE supervisor and separate sibling FINDUI.EXE. Before launch, Save /
      Don't Save / Cancel handles documents and an independent temporary
      window snapshot commits. The UI exits completely, releasing its
      graphics, pictures, audio, documents, heap, and archive spills;
      only the small supervisor remains. It runs the target in its
      folder without arguments, discards typeahead, and waits for a
      fresh key after success or failure before reloading Finder.
      Restore preserves available folder, saved document, and picture
      windows, their frames/stacking/focus, views/sorts, scale, scroll,
      caret, and screen mode, even with remember-windows disabled.
      Utility windows, playback, clipboard, selections, unsaved changes,
      and picture rotations are excluded. BAT documents restore as text.
      Archive programs must be extracted first. Linux supports Edit only.
      Temporary files clean up on normal exit; failed restart retains
      the snapshot. Added opt-in startup/launch/result/error timing
      logs, help, and headless policy, snapshot, and native DOS fixtures.
      Checked with make test-run, test-run-dos, test-session, test-app,
      test-help, test-platform, test-editor, test-settings, test-install,
      test-picture-info, make linux, and make dos.
      Follow-up: show loading, starting, and restoring messages in text
      mode before graphics. After a program exits or fails to launch,
      show only "Press any key to return to DOS-finder..."; completion
      status and errors stay in the opt-in log. Checked with make dos, test-run-dos,
      and test-help.
      Follow-up: keep FINDER.EXE and FINDUI.EXE as separate files; remove
      UI embedding/extraction. Always start FINDER.EXE; direct UI startup
      prints that instruction and exits. Installer, release, and DOSBox
      staging include both files. Checked with make linux, make dos,
      test-install, test-help, test-run-dos, and release packaging.
      Follow-up: DF > DOS Command Shell runs COMSPEC from Finder's startup
      directory. EXIT returns through the same window and video-mode restore.
      The row is disabled on Linux. Checked with make linux, make dos,
      test-calc, test-run, test-run-dos, test-session, and test-help.
      Follow-up: place DOS Command Shell immediately above Settings and
      label the last row Quit to DOS. Checked with make linux, make dos,
      test-calc, and test-help.

- [x] **Tab among windows.** Alt+Tab and Ctrl+Tab cycle through
      open windows in stable slot order; Shift reverses the cycle.
      Closed slots are skipped. From the desktop the shortcuts focus
      an open window; click the desktop background to return there.
      Switching closes menus and popup lists, and stays disabled
      during modal dialogs, pickers, progress, and mouse tracking.
      Plain Tab and Ctrl+I keep their existing behavior. The MGRX
      X11 patch distinguishes Ctrl+Tab from Ctrl+I in both legacy
      and UTF-8 input, including Shift. Linux users can use Ctrl+Tab
      when the host desktop reserves Alt+Tab. Updated Desktop and
      Folders help and the design contract. Checked with
      `make test-ui-handlers test-help test-help-ui test-menu`,
      `make linux`, and `make dos` (including both installers).

- [x] **Markdown help for every window.** One short text
      topic for each application window, plus Open, Save,
      and choose-folder pickers. Alerts, errors, confirmations,
      prompts, and progress dialogs do not have help. The words
      are Markdown. The window draws that formatting. It
      does not leave the marks on screen the way the editor
      leaves them in `WELCOME.TXT`.

      The files live in `assets/help/`. ASCII. `make linux`
      and `make dos` compile them the way `scripts/txt2c.py`
      compiles `LICENSE`, so the text is inside
      `FINDER.EXE`. A DOS machine does not need loose help
      files. The release zip does not gain a file. The
      gallery is not a user window and keeps its own F1
      guide.

      The marks that draw are a title (`#`), a section
      (`##`), a blank line between paragraphs, a bullet
      (`-`), and bold (`**`). Bold is the same PC8x14 face
      drawn again 1 px to the right. There is no bold font.
      Lines wrap on spaces to the content width. A mark
      the drawer does not know stays as characters. No
      pictures or tables. Internal links use `[label](topic.md)` and
      draw underlined; malformed, external, or unknown targets stay literal.

      The window is the license kind (`UI_WK_TEXT`): title
      "Help", close, grow, and zoom, both scrollbars,
      PC8x14, 560×320, centered. Up, Down, Page Up, Page
      Down, Home, and End scroll. It is not an editor and
      it is not saved with open windows. Choosing Help
      again raises it.

      The last menu on the Finder, editor, picture, and
      calculator bars is **Help**, containing **Help**,
      shortcut F1. `CMD_HELP`
      sits just before `CMD_WINDOW_BASE`. The installer
      has File > Exit followed by Help > Help. Help and F1 open the
      install topic at the current page; Exit keeps the Ctrl+Q action.

      F1 and the menu show the topic for the front window.
      The desktop (`active_win` -1) is the desktop topic
      even when another window is still on top of the
      stack. A topic list at the top of Help, the same
      sticky pulldown as Settings, lists every Finder
      topic. The open one is checked. Picking one loads
      that text and scrolls to the top.

      While the Open, Save, or choose-folder picker is
      up, F1 opens this same window on that topic and leaves
      the picker up. Esc closes Help first. Other keys stay
      with the picker until Help is front. F1 does nothing
      in other dialogs, including progress.

      Topics, one file each:

      - `desktop.md` — the desktop
      - `folder.md` — a folder window, with a short
        section for a zip and one for an audio CD
      - `editor.md` — a text file
      - `picture.md` — a picture
      - `sound.md` — the sound window. Match the player,
        not the file-name title
      - `cd.md` — the CD player
      - `search.md` — Search
      - `calc.md` — Calculator
      - `settings.md` — Settings
      - `about.md` — About DOS Finder
      - `license.md` — License and Attribution
      - `info.md` — Info
      - `open.md` — Open
      - `save.md` — Save
      - `pickdir.md` — choose a folder
      - `help.md` — the Help window. F1 while Help is
        front shows this topic

      The boot screen is not a topic. Each topic says what
      the window is, what you do there, and how you close
      it.

      `INSTALL.EXE` links the same drawer and only
      `install.md`. That file has a section for the
      License, Location, and Finished pages. F1 scrolls
      to the section for the page on screen. Finder's
      list does not include it. The installer build still
      compiles with `FINDER_INSTALL`.

      `make test-help` checks the drawer without MGRX: a
      title, a section, a bullet, bold, wrap, and an
      unknown mark left as text. It also checks that every
      Finder file is non-empty and starts with `#`, and
      that each window above maps to one file.

      Completed follow-ups: Sound mixer has `mixer.md` and its own
      topic. Unknown marks and unbroken words stay intact; long words
      can scroll horizontally. The topic list supports mouse and
      keyboard selection. Installer F1 positions each page section at
      the top, including short topics. Help keeps picker input and
      focus separate, and Esc leaves the underlying picker open.
      Follow-up: removed generic dialog and progress topics; only
      Open, Save, and folder selection retain dialog help. Registered
      topic-button and row presses with toolkit button tracking so
      mouse releases reach Help and selections load their topics.
      Headless tests cover real press/release routing, including a
      hanging list row and selection over an open picker.
      Follow-up: position the topic list over its selector like
      Settings, constrain its shadow to the screen, and keep the arrow
      cursor over Help and hanging list rows. Headless checks cover
      placement, screen edges, picker overlays, and text-window cursors.
      Follow-up: moved Help from the DF menu into a final Help menu
      with one Help item on all four application menu bars. Menu
      checks cover placement, the item, and its F1 shortcut.
      Follow-up: added File > Exit and Help > Help to the installer,
      in that order. Installer checks cover both menu commands,
      shortcuts, and help positioning for every page.
      Follow-up: expanded all topics with task instructions, shortcuts,
      examples, limitations, and troubleshooting. Related topics link
      through embedded Markdown targets. Mouse press/release and
      Tab/Shift+Tab plus Return follow wrapped links in the same window.
      Backspace and Alt+Left restore topic and scroll position through
      a bounded history, including topic-list choices. Checks validate
      every authored target, literal fallback, wrapped layout, click
      cancellation, keyboard reveal, history limits, and picker isolation.
      Linux/DOS and gallery builds pass, along with help, installer,
      toolkit, menu, and calculator tests. Clang address and undefined-
      behavior checks pass for the renderer (leak checks disabled under
      the host debugger).
      Follow-up: Previous and Next buttons stay at the top of Help,
      including the installer. Dotted directions are inactive. Back and
      forward both restore scroll positions; a new topic after going
      back discards the old forward route. Alt+Right also moves forward.
      Headless checks cover real button presses/releases, disabled ends,
      cancelled presses, forward branching, and picker isolation.
      Follow-up: compact Previous and Next icon buttons now share the
      selector row on its left, using the existing previous/next glyphs.
      Disabled icons are dotted. Selector drawing, popup placement,
      and hit testing share the same rectangle; layout checks verify
      the single-row alignment and spacing.
      Follow-up: replaced the audio-track marks with original Help
      back/forward arrows (`help_back.png`, `help_forward.png`), mirrored
      13 by 11 pixel black masks with transparent backgrounds. The glyph
      pipeline validates EGA pixels and embeds both for Finder/installer.
      Follow-up: added an original pointing-hand cursor for Help links,
      with its hotspot at the raised fingertip. It uses the existing
      compiled cursor pipeline and appears in the gallery preview.
      Link wrapping/scrolling hit tests choose the hand; controls,
      popups, and ordinary text keep the arrow. Headless checks cover
      wrapped links, picker overlays, popup suppression, and busy policy.
      Follow-up: a full-width black/white/black separator closes the
      Help toolbar. Its lower rule starts the vertical scrollbar, like
      the Files window. Fixed-header and scrolling-body rectangles keep
      thumb size, drag range, page steps, wheel limits, and resize clamps
      aligned. Headless checks cover toolbar hits above the shortened bar,
      live/deferred thumb dragging, wheel clamping, and folder geometry.
      Follow-up: added `firstuse.md`, a linked beginner walkthrough,
      and Help > First time use on all Finder menu bars. Startup opens
      it once after normal startup windows, then saves `firsthelp=1`
      in FINDER.INI. The marker is independent of Settings drafts/defaults.
      Headless checks cover fresh/missing-key INIs, persisted repeats,
      preservation of existing settings, full window limits, failed opening, write failure,
      direct menu placement, the compiled guide/link target, and opt-in
      startup/save success and failure diagnostics. Linux/DOS and gallery
      builds pass with help, settings, menu, installer, mixer, application,
      and session checks.
      Follow-up: ordered the selector by beginner guide, desktop/file
      tasks, editing/saving, media, tools/settings, and reference topics.
      Explicit row-to-topic mapping preserves link targets, checked rows,
      and keyboard selection; tests cover ordering and uniqueness.
      Follow-up: background Help respects picker coverage when routing
      pointer events. Clicking an overlapping Open, Save, or folder-picker
      item leaves the picker front; uncovered Help can still be raised.
      Headless checks cover presses, releases, wheel, motion, keyboard
      routing, and returning to Help in all three picker modes.
      Checked with `make test-help`, `make test-help-ui`,
      `make test-ui-handlers`, `make test-menu`, `make test-calc`,
      `make test-settings`, `make test-app`, `make test-install`,
      `make test-session`, `make linux`, `make dos`, and `make uitest`.
      Follow-up: repaint the full Help window after the topic-selection
      blink and clear the hanging popup's shadow. The headless Help UI
      check runs the blink against a memory framebuffer. Help, UI handler,
      and damage checks passed, along with the Linux and DOS builds.

- [x] **Sound volume mixer.** One window sets the
      loudness of the master output, PCM, MIDI, and
      the CD player. The sound window and the CD
      window do not grow a slider. Those items stay
      as they are.

      DF menu, on the Finder, editor, picture, and
      calculator bars: **Sound mixer**, under CD-Player, no
      shortcut. The gallery and the installer do not
      get the row. `CMD_MIXER` sits just before
      `CMD_WINDOW_BASE`. Choosing it opens one
      modeless `UI_WK_DIALOG` titled "Sound mixer", 240 px
      wide, close box, no grow and no zoom, centered.
      Choosing it again raises that window. Remember
      open windows does not save it. Esc and the close
      box close it and leave the levels where they
      are. The installer and the gallery do not link
      the window.

      Four vertical sliders, left to right: Master, PCM,
      MIDI, and CD. Each channel label is PC8x8 underneath
      its slider. Vertical lines separate each adjacent
      pair of channels. The thumb is the sound window's position thumb
      rotated to 16 by 11 px, snapped to 32 steps, 0 through
      31. Quiet is the bottom end. Full is the top end.
      Full is as loud as playback is today. Zero is the
      minimum hardware gain on DOS and silence on Linux. Left and Right move between channels.
      Up and Down raise and lower the one with the ring.
      Home is 0 and End is 31. The level is written as the
      thumb moves. There is no OK button.

      Store them in `FINDER.INI` as `volmaster`,
      `volpcm`, `volmidi`, and `volcd`. A missing
      file, and a missing key, stay at 31.
      `prefs_sanitize` clamps each one to 0..31. The
      thumb writes the card or the samples at once.
      Releasing the thumb saves the four keys. A
      failed save uses the existing "Cannot save
      Finder settings." alert once, not on every
      step. Startup writes the saved levels after
      `plat_init`, before the first play, even when
      the window is closed.

      On DOS the card is the Sound Blaster 16 mixer.
      The port is `A` from `BLASTER`, the same base
      `plat_audio_open` uses. The mixer index is
      base+4 and the data port is base+5. Write the
      level in bits 7..3 (`level << 3`) to both
      channels. Master is 0x30 and 0x31. PCM (voice)
      is 0x32 and 0x33. MIDI is 0x34 and 0x35. CD is
      0x36 and 0x37. Level 31 is `0xF8` and level 0
      is `0x00`. Do not write register 0x00. That
      resets the mixer. IRQ and DMA are not required
      for this write. A missing `BLASTER`, or no `A`
      field, skips the write and does not alert at
      boot. The sliders still move. The CD slider is
      the card's CD input, which is where the drive's
      audio cable arrives. Do not also set the MSCDEX
      channel volume. That would quiet the disc
      twice. PCM does not scale the samples in
      software on DOS. MIDI does not scale the OPL3
      registers. The card does both.

      On Linux there is no mixer chip. Scale the
      samples Finder writes. PCM multiplies WAV and
      MP3 frames. MIDI multiplies the OPL3 frames
      before they are written. Master multiplies both
      of those. Level 31 leaves a sample as it is.
      Level 0 writes silence. The CD slider is stored
      and drawn, and it does not open a sound device,
      the same way the CD window plays nothing on
      Linux. Do not open the ALSA mixer, and do not
      change another program's volume.

      A playing file and a playing disc keep going
      while a slider moves. Master on DOS changes the
      card output, so PCM, MIDI, and CD all follow
      it. Master on Linux changes PCM and MIDI only.
      The PCM slider does not change MIDI. The MIDI
      slider does not change a WAV or an MP3.

      Log the four levels once at startup, and log a
      slider when its thumb is released: the name,
      the level, and a failed port write. Do not log
      each step of a drag, and do not log samples.
      `make test-audio` checks the scale and the
      register byte without a card: 31 copies a
      sample, 0 writes silence, and the register byte
      for 31 is `0xF8`. `make test-settings` checks
      the default, a missing key, and the clamp.

      Implemented with headless `make test-mixer` checks for
      singleton/close behavior, keyboard and drag updates,
      save-on-release and failure alerts, and Linux PCM/MIDI
      separation. Linux/DOS Finder and installer builds pass.
      The DOS gallery also links the shared platform memory
      helper required by its existing memory query.
      Renamed to Sound mixer, with vertical sliders, labels
      underneath, and dividers between all channels in a
      compact 240 px wide window. Added per-channel Mute
      checkboxes that retain slider levels, with mouse and
      Tab/Space/Return control. Saved `mutemaster`, `mutepcm`,
      `mutemidi`, and `mutecd` default off. Linux writes silent
      samples; DOS writes zero for Master/PCM/MIDI and toggles
      only the CD output bits in 0x3C for CD mute. Headless
      register tests verify both channels, CD bit preservation,
      restoring volume, and failed readback. Settings tests cover
      mute defaults, normalization, and INI round trips.

- [x] **Search for files from the DF menu.** Put **Search**
      above Calculator, on
      the Finder, editor, picture, and calculator DF menus
      (`menus_build_finder`, `menus_build_editor`,
      `menus_build_picture`, and `menus_build_calc` in
      `src/app/menus.c`). The gallery DF menu stays About and
      Boot screen. The installer does not gain this item.
      Alt+F7 opens it. The same menus label About and
      Settings without an ellipsis. `CMD_SEARCH` calls
      `app_search()`.

      One modeless window, titled "Search", with a close
      box, a grow box, and a zoom box. It opens at 600×420,
      which fits on 640×480, and can shrink to 360×220.
      Choosing
      Search again raises that window. The Window menu lists
      it. Remember open windows does not save it. The Finder
      menu bar stays while it is in front, so File → Open
      and File → Get Info still apply to the selection.

      A 32×32 icon, gfx/icons/search.png, sits to the left
      of the labels, aligned with the top of the first field.
      Replacing that PNG and rebuilding changes it.

      The window searches with three fields:

      - Find filename. A case-insensitive substring of the
        file or folder name. `*` and `?` match the whole
        name, so `*.txt` lists every name ending in `.txt`.
        An empty field matches every name.
      - Location. The folder to search, including the folders
        inside it. The user can change it to another logical
        path. A square button with the folder icon on that row, 8 px
        from the field and lined up on the right with the fields
        above and below, opens the folder
        picker, seeded with Location when that path is a
        folder or a zip folder. When a files window is open, the default is
        the last one: the front window when it is
        `UI_WK_FOLDER`, otherwise the topmost open files
        window. That default is the window's folder. When
        no files window is open, the default is the drive
        Finder is installed on. `plat_install_dir` is the
        install directory (`C:/` on Linux; on DOS the
        directory of `FINDER.EXE`). Use that path's drive
        root, so an install in `D:/FINDER` starts at `D:/`.
      - Search in text. A case-insensitive substring of the
        file's bytes. An empty field does not open files.
        A folder matches by name only.

      A hit has to match every field that is filled in.
      Filename and text together both have to match. When
      both are empty, beep and do not search. Stay inside
      the chosen location. A `.ZIP` file matches by name
      like any other file. Search its entries only when
      the location is already that zip folder. Read a
      floppy or a CD-ROM only when the location is on that
      disc, and log that drive query before the read.

      The walk blocks. Show the wait cursor and a progress
      headline “Found in N of the M files.” N is the hits
      found so far and M is the files and folders examined
      so far. Let Cancel stop it. Keep the hits found
      before Cancel. Put each hit into the results list
      as soon as it is found, in the current sort order,
      and scroll that row into view. Clear the previous
      results when the search starts. When the walk
      finishes, select the first row and scroll to the
      top. A playing sound file pauses for the walk and
      resumes when it ends, including Cancel. A file that
      was already paused stays paused. A disc keeps
      playing. Stop at
      `FS_MAX_ENTRIES` and mark the list truncated, the
      same way a folder listing does. Log the location,
      the hit count, the elapsed time, and any error with
      `plat_log`. Leave the search text and the file
      contents out of the log.

      Show the hits in details view, flush to the left,
      right, and bottom of the content, 16 px below the
      buttons. Two 1 px lines with 1 px between them run
      across the top of the
      list: the folder list
      (`FolderModel.view` 1, Name, Size, Kind, and Date in
      `src/app/folder_view.c`) plus a Location column.
      Click a header to sort. A new column sorts ascending
      and the same column toggles direction. Folders stay
      above files. The active column is underlined.
      Location sorts by the parent path. The default is
      Name ascending.
      Name is the file name. Location is the folder that
      holds it, the full logical path of the parent,
      ellipsized with `fs_fit_path`. Each row stores that
      path. Two files with the same name stay distinct
      because Location shows where each one is.
      Double-click and File → Open open that path the
      same way a folder window does
      (`app_open_document` / `editor_open_path` for a file,
      `app_open_folder` for a folder). File → Get Info
      opens the Info window for that hit. Nothing
      selected alerts. An audio-CD track beeps. The search window
      stays open. Locate and Search sit at the right,
      10 px under the text field, Locate then Search. Locate, and File → Locate under
      Open, opens the folder that
      holds the selected hit and selects that name. A
      folder hit opens its parent and selects the folder.
      Nothing selected leaves the button dithered and the
      menu row disabled. Search stays open behind the
      folder.

      `make test-fs` checks the name match, the text match,
      a hit that needs both, the location limit, Cancel
      keeping earlier hits, and the default location (open
      files window, otherwise the install drive) without
      graphics.

- [x] **Play an audio CD in the sound window.** An
      audio-only CD lists its tracks in the folder
      window. A hybrid disc lists its files and does
      not list the tracks. Opening a listed track plays
      it from the disc. The CD player plays the audio
      tracks of either disc. The control surface is
      the sound window (`src/sound/sound.c`), with
      Previous, Next, a drive list, and a track list
      added. Put
      **CD-Player** directly under **Calculator** on the
      Finder, editor, picture, and calculator DF menus
      (`menus_build_finder`, `menus_build_editor`,
      `menus_build_picture`, and `menus_build_calc` in
      `src/app/menus.c`). The gallery DF menu stays
      About and Boot screen. The installer does not gain
      this item. No shortcut. `CMD_CD` calls
      `app_cd_player()`.

      One window, the existing modeless `UI_WK_DIALOG`.
      A file and a CD track share it. Opening a WAV,
      MP3, or MIDI stops the disc. Opening a track stops
      the file. Choosing CD-Player again raises the
      window. The Window menu lists it. Remember open
      windows does not save it. Close stops the disc.

      The window keeps the position slider, Play/Pause
      (`gfx/glyphs/play.png` and `pause.png`), Stop
      (`stop.png`), the status in PC6x8, and elapsed/total
      time in PC8x8 as `MM:SS/MM:SS` for the current track. Prev and
      Next are icon buttons (`gfx/glyphs/prev.png` and
      `next.png`), the same kind of button as Play and
      Stop, with no caption, in the order Prev,
      Play/Pause, Stop, Next. The CD-ROM list and the
      track list share one row of `ui_draw_popup`
      controls, the same control as Settings Resolution.
      The closed window is 320 px wide. The CD-ROM list
      is a quarter of that row and lists
      every CD-ROM letter, so a machine with more than
      one drive can select the disc. A letter that
      already has a volume label shows `D: (LABEL)`.
      Follow-up: the open drive list widens to fit the full labels
      and checkmark, shifting left when needed to stay on screen.
      The track list is wider and lists that disc's
      audio tracks. Those four controls are drawn only
      while the window is the CD player or a track is
      loaded. A WAV, MP3, or MIDI file hides them and
      the window is shorter. Choosing a drive
      stops the disc that was playing, reads the new
      one, and opens on track 1, stopped. Choosing a
      track loads it and plays from the start.
      Previous is disabled on the first track, and Next
      on the last. The mark is dotted, and a click does
      nothing. When a playing track finishes, the
      next track starts from the beginning when the disc
      has one. The last track returns to its start and
      shows Stopped. It does not beep and it does not
      wrap. One CD-ROM still shows that
      letter. No CD-ROM leaves the drive list empty.
      That control is dotted, and a click does nothing.
      No audio tracks do the same for the track list.
      Play/Pause and Stop are dotted in that case, and
      a click does nothing. The window still fits on 640×480.

      Opened from the menu, the selected drive starts
      as the CD-ROM of the front folder when that
      folder is on a CD-ROM. Otherwise it is the first
      CD-ROM letter that already has a track list, and
      otherwise the first CD-ROM letter. The drive
      pulldown can change that choice. Reading the
      selected disc is allowed here: the user asked
      for the player. Log the query before it runs.
      When that disc has audio tracks, the window
      opens on track 1, stopped, titled "Track 01".
      When it does not, the title stays "CD-Player",
      the status says there is no audio CD, and Play
      beeps. A hybrid disc is included: its files stay
      out of this window, and its audio tracks are
      what the track pulldown plays.

      The folder list shows audio tracks only for an
      audio-only disc, and only at that volume's root.
      An audio-only disc has at least one audio track
      and no data track. Its window lists those tracks
      and does not list a directory. A hybrid disc
      (Mixed Mode or CD Extra) has a data track. Its
      folder windows list the files only and never
      list tracks, at the root or in a folder inside
      it. A data file still opens as it does now. A
      data-only disc has no audio tracks and shows no
      track rows. On DOS a failed directory read of an
      audio-only disc still shows the tracks and does
      not alert. When the table of contents also fails,
      keep the existing error. Skip a data track and
      do not list the lead-out.

      An audio track uses `gfx/icons/track.png`
      (`track_16.png` in the list) and `fs_kind`
      5 (Sound) without a fake extension. The label is
      `Track 01` through `Track 99`. The size is the
      track length at 44.1 kHz, 16-bit stereo. The date
      stays blank. A track is not a file. Copy, Move,
      Delete, Rename, Duplicate, Compress, and a drag
      that would write it beep and write nothing.
      Double-click and File → Open play that track.
      They do not open the editor and they do not copy
      the audio off the disc.

      Do not read the table of contents at boot or
      during the desktop scan. Read it when that
      volume's root is listed, or when CD-Player opens.
      Log that call once, with the drive, the track
      count, and any error. Do not log each position
      poll. While a track is playing, do not start a
      directory read on that drive. A refresh uses the
      list already stored. A new window of an audio-only
      root still lists the tracks from the table of
      contents.

      On DOS, play through MSCDEX or SHSUCDX with the
      same INT 2Fh AX=1510h request `plat_eject` already
      uses (`src/platform/plat_dos.c`). IOCTL input 10
      is the disc (first track, last track, lead-out).
      IOCTL input 11 is one track (start address and
      the control byte). The control byte keeps CONTROL
      in the high 4 bits. A data track is high bits
      `01xx` (`(control & 0xC0) == 0x40`). Two-channel
      and four-channel audio are tracks. Addresses are
      Red Book time, 75 frames per second. The length
      of a track is the next start minus this start.
      The lead-out is the end of the last track.
      Command 132 plays a range and returns at once.
      Command 133 stops. One stop while audio is
      playing pauses at the current position. Command
      136 resumes that pause. The Stop button and Close
      stop twice, so the drive is not left paused, and
      the slider returns to the start of the track.
      Play/Pause uses one stop, then resume. The slider
      seeks on release and plays from there to the end
      of the track. The idle tick reads IOCTL input 12
      (Q channel) for the position. Finder does not
      read audio sectors and does not send the disc
      through `plat_audio`. The drive plays. A missing
      driver, an empty drive, or a drive that cannot
      play alerts and does not hang. The same
      not-ready rule as the other CD-ROM queries
      applies.

      On Linux there is no MSCDEX. A `dosroot/<letter>.CD`
      file still marks the drive. Tracks come from
      `dosroot/<letter>.CDA` beside it. Each line is a
      track number and a start `mm:ss:ff`. A line
      `lead mm:ss:ff` is the lead-out. A line
      `NN data mm:ss:ff` marks a data track. An empty
      `<letter>/` directory plus audio lines and no
      `data` line is an audio CD, and the folder lists
      those tracks. A `data` line, or files in the
      directory, is a hybrid: the folder lists the
      files and does not list tracks. The player still
      reads that letter's audio lines when the drive
      pulldown selects it. No `.CDA`
      file is a data-only CD. Every `<letter>.CD`
      drive is a row in the drive pulldown. Play,
      pause, Previous, Next, the drive pulldown, and
      the track pulldown update the window and do not
      open a sound device.

      An alert treats this window as the sound window.
      A copy keeps a playing disc going unless the
      files are read from that disc. A paused disc
      stays paused. Move and Delete still pause it. Continue playing out
      of focus does not: a playing disc keeps going
      when the window is not front. Pause is
      one stop. Resume is command 136. The installer
      and the gallery do not link the player.
      `FINDER_INSTALL` does not append tracks.

      `make test-fs` checks a data-only list, an
      audio-only list that is tracks and no files, a
      hybrid list that is files and no tracks, and a
      hybrid folder that has no tracks. The drive
      choice is checked with two CD-ROM letters: the
      pulldown lists both, and choosing the second
      loads that disc's tracks. A headless DOS check,
      in the same style as `make test-volume-dos`,
      feeds audio disc info, track info, play, stop,
      and resume without a disc. It does not need a
      sound card.

      Ripping a track to a file, CD-Text titles, a
      volume slider, and playlists are out of scope.

      Follow-up: the CD player and the sound player are separate
      windows (`src/cd/cdplay.c` and `src/sound/`). Opening one does
      not stop the other. Both can play at the same time. Copy, Move,
      and Delete still pause a file. A disc pauses only while a Copy
      reads that disc. Move and Delete leave the disc playing.

- [x] **Play WAV, MP3, and MIDI files.** Double-click, File → Open,
      a desktop icon, a command-line path, and a sound
      inside a zip currently fall through `editor_open_path`
      (`src/editor/editor.c`). A `.WAV`, `.MP3`, `.MID`, or
      `.MIDI` is not text, so it must not open in the
      editor. Match those extensions in any case, before
      the text load. Get Info and list view say "Sound".
      `.WAV` and `.MP3` use the original 32×32 16-color
      icon `gfx/icons/sound.png` (and `sound_16.png` for
      the list). `.MID` and `.MIDI` use
      `gfx/icons/midi.png` and `midi_16.png`. Both are
      built by `scripts/png2icon.py` like the other
      icons. No Apple speaker artwork.

      WAV is a native parser, the same kind of codec as
      PCX. Accept a RIFF `WAVE` with a PCM `fmt` (format
      1) and a `data` chunk. Skip other chunks. 8-bit
      unsigned and 16-bit little-endian signed, mono or
      stereo. Sample rates from 8000 to 45454 Hz, which
      is the Sound Blaster 16 range. ADPCM, float, and
      any other WAV compression use the existing failure
      alert and do not open an empty window.

      MP3 is not parsed by hand. Vendor
      [minimp3](https://github.com/lieff/minimp3) (CC0;
      keep the notice and name it in the README) under
      `third_party/minimp3`. Finder stays `-std=gnu89`
      and does not include `minimp3.h`. The boundary is
      `src/sound/mp3dec.c`, compiled `-std=gnu11`. Decode
      with `mp3dec_decode_frame`, one frame at a time.
      MPEG-1 and MPEG-2 Layer III. ID3 tags are skipped
      by that decoder. A file that is not an MP3 uses
      the same alert.

      MIDI is a native parser, the same kind of codec as
      WAV. Accept a Standard MIDI File, format 0 or
      format 1, with a ticks-per-quarter-note division.
      Format 2, and a file that uses SMPTE division,
      alerts and does not open an empty window. Honor
      the tempo meta event. The default is 120 beats per
      minute. Channel 10 is the drum channel. Program
      change selects a General MIDI instrument. Note on,
      note off, pitch bend, and the volume and pan
      controllers are played. System exclusive is
      skipped. A file that is not a MIDI file uses the
      same alert.

      MIDI is FM synthesis on the OPL3, not a sample
      and not an external MPU-401 synth. Map the 128
      programs and the drum channel through one vendored
      patch bank under `third_party/`. The bank's
      license stays with the file. Name it in the
      README. Do not relicense it. Do not take a bank
      from a GPL-only program or from a game WAD. On
      DOS, write the OPL3 registers on the Sound
      Blaster 16 (AdLib port `0x388`). On Linux, run
      [Nuked OPL3](https://github.com/nukeykt/Nuked-OPL3)
      (LGPL-2.1, C; keep the notice and name it next to
      MGRX) and mix its samples into the same ALSA
      buffer as WAV and MP3. Finder stays `-std=gnu89`
      and does not include the emulator header. The
      boundary is `src/sound/opl3.c`, compiled
      `-std=gnu11`. A missing card on DOS, or an OPL3
      that does not answer, uses the same "There is no
      sound card." alert.

      Do not decode the whole song into memory. A
      44.1 kHz 16-bit stereo buffer is about 176 KB per
      second, and a long file will not fit on the
      Pentium 2. Keep two small PCM buffers and fill the
      idle one when the card finishes the other. WAV
      reads the next slice from the file. MP3 decodes
      the next frames into that slice. The file is read
      through `plat_host_path` in binary mode. The
      decoder does not call `fopen` on a logical path.

      Playback is a platform layer, `plat_audio` in
      `src/platform/plat.h`. The window does not know
      the device. On DOS, play on a Sound Blaster 16.
      Read the `BLASTER` environment variable for the
      port, IRQ, 8-bit DMA, and 16-bit DMA. Reset the
      DSP and program the output rate (DSP command
      `0x41`). The IRQ handler only sets a flag; the
      event loop refills the buffer, the same way the
      clock already wakes that loop. A missing
      `BLASTER` setting, or a DSP that does not answer,
      alerts "There is no sound card." and does not
      play. `plat_beep` stays the short beep. The PC
      speaker is not the player. On Linux, play through
      ALSA (`libasound`) to the default device.
      `snd_pcm_writei` is one period and does not block
      the UI. While a sound is playing, the idle wait
      wakes often enough to refill before the buffer
      runs out. `make linux` links `-lasound`. The DOS
      link does not. The installer does not link the
      player.

      The window is modeless, not a document, and it
      fits on 640×480. The title is the file name.
      Close box, a position slider, Play/Pause, Stop,
      a status word, and the elapsed time over the
      length. The status is PC6x8 and the time is PC8x8.
      Play starts at the beginning. Play/Pause
      pauses and resumes without rewinding. Stop stops
      and returns to the start. The slider seeks.
      Closing the window stops playback.
      The Finder menu bar stays. Only one sound window
      can be open. A second file does not open a second
      window and does not alert. Double-click, File →
      Open, a desktop icon, or a command-line path
      loads that file into the open window, sets the
      title to the new name, stops whatever was
      playing, and plays the new file from the start.
      The same file plays again from the start.
      Switching from a sample to MIDI silences the DSP.
      Switching from MIDI to a sample releases every
      OPL3 note. Show the wait cursor while the first
      frames are decoded. A 16-color screen can still
      play. The window does not record, and it does
      not edit the file.

      Inside a zip, extract one entry to a temp the
      way a picture does (`fs_zip_extract_temp`).
      `.WAV`, `.MP3`, and `.MID` are already 8.3, so
      the extension stays. `.MIDI` is written as
      `.MID`, the same way `.JPEG` is written as
      `.JPG`. Replacing the file deletes the previous
      temp. Close deletes the temp and does not write
      the entry back. OGG, WMA, a playlist, and a
      volume slider are out of scope. `make test-audio`
      decodes a PCM WAV, rejects a non-PCM WAV, decodes
      a few MP3 frames, rejects a text file renamed
      `.MP3`, plays a format 0 MIDI file far enough to
      produce OPL register writes, and rejects format 2.
      It does not need a sound card. `make dos` links
      the same player.

      Follow-up: `make test-audio`, `make test-session`, `make linux`,
      and `make dos` pass. `bin/finder-linux` links Nuked OPL3 and
      `-lasound`. `FINDER.EXE` links the same player and the GM bank.
      The installer and the gallery do not. The not-a-sound alert
      adds a second line that says why. An alert keeps playback
      going. Copy, Move, and Delete pause it and resume afterward.
      The window is a position slider, Play/Pause
      (`gfx/glyphs/play.png` while stopped or paused, `pause.png`
      while playing), Stop (`stop.png`), the status, and the elapsed
      time over the length. Settings → General → Performance has
      **Continue playing out of focus**, off by default
      (`FINDER.INI` `soundbg`). Off pauses while the sound window
      is not front and resumes when it is front again. On keeps
      playing. An alert does not change the front window.

- [x] **Rename floppy and hard-disk labels.** Select one disk icon and
      use File → Rename or F2. The prompt selects the current label,
      allows internal spaces, and enforces 1–11 FAT label characters;
      labels are stored uppercase. CD-ROM labels stay read-only.
      DOS creates an absent label or renames an existing label in place;
      Linux atomically replaces the sandbox `.VOL` sidecar. Refresh
      desktop captions, folder windows, and drive Info after success.
      Preserve drive paths and the old label on failure. Include opt-in
      operation timing and errors. Checked Linux/application/field tests,
      native headless DOS creation/rename and write-failure tests, and
      Linux/DOS Finder and installer builds.
      Follow-up: reproduce FreeDOS FCB rename failure (DOS error 0)
      when launched from a subdirectory. Run label writes from the
      target drive root and restore that drive's directory on success
      or failure without changing the default drive. Close the FCB
      after real DOS label creation. Check the root at the interrupt
      boundary, and verify against a booted FreeDOS 1.4 kernel as well
      as DOSBox-X, including open-directory and failure cases.
      Show the wait cursor while reading the current floppy label and
      while writing a label and refreshing the affected views. Restore
      the normal cursor before the prompt or an error dialog.

- [x] **Simple screensaver, off by default.** After the
      desktop is up, a stretch with no key, mouse button,
      or mouse move fills the screen black and hides the
      pointer. The next key, button, or mouse move brings
      the desktop back with `ui_frame` and is not delivered
      to the window under the pointer. The video mode stays
      as it is. The Finder menu bar, the clock, and window
      paints stay off the screen while it is black. Linux
      and DOS both do this. The installer and the gallery
      do not.

      The timeout is a whole number of minutes from 1 to
      60. The default is 15. Off means the screen stays
      up, including at 15 minutes. On means the black
      screen starts when the idle time reaches that many
      minutes. `GrMsecTime` in the main loop
      (`src/app/main.c`) is the clock. A drag or an open
      menu counts as activity.

      Put the controls on the Screen page in Finder
      Settings (`src/app/settings.c`), in a Screensaver
      group under the Screen group. A checkbox labeled
      "Screensaver" starts unchecked. Next to it, the
      minutes control shows the number and accepts 1
      through 60. Add both to the Tab walk. OK and Apply
      save them and use them in this session. Cancel, the
      close box, and Esc put the saved choice back.

      Store them in `FINDER.INI` as `saver` (0 or 1) and
      `savermin` (1..60), the same way `seconds` and
      `livedrag` are stored (`src/app/prefs.c`). A missing
      `FINDER.INI`, and a missing `saver` key, stay off.
      A missing `savermin` is 15. `prefs_sanitize` clamps
      a value below 1 up to 1 and a value above 60 down
      to 60.

      `make test-settings` checks the defaults, a missing
      key, the clamp at 1 and 60, and the idle comparison
      without waiting: 14 minutes and 59 seconds stays
      up, and 15 minutes goes black.

      Implemented on Linux and DOS, including popup-menu activity,
      wake-input consumption, and full desktop repaint. Added Screen-page
      checkbox and editable minutes field with digit entry, selection,
      caret navigation, deletion, Up/Down adjustment, draft rollback,
      INI defaults/clamps, and headless timeout/rollover checks.
      Align the minutes control and unit label to the Screen pulldowns'
      right inset and verify the field and button hit regions.
      `make test-settings`, `make linux`, `make dos`, `make uitest`, and
      `make uitest-dos` pass.

- [x] **Selectable Random Icons screensaver.** The Screen page's
      Screensaver group has a Style popup with Blank and Random Icons.
      Random Icons shows one Finder icon at a random position on black
      and replaces it with a different icon every two seconds.
      The style saves in `FINDER.INI` as `saverstyle`, which defaults to
      Blank. The idle delay and wake behavior apply to both styles.
      Each icon sits on the current desktop color and pattern with two
      pixels of padding on all sides. The entire patch moves with the icon.
      Blank and Random Icons have their own source files under
      `src/saver/` and share one timer.

- [x] **Long filenames when DOS LFN is enabled.** Plain DOS stores
      8.3 names only. A long name is possible when the DOS
      long-filename API is present: a Windows 9x DOS session, or a
      TSR such as DOSLFN on MS-DOS or FreeDOS. The DJGPP libc in
      this tree already calls that API. `_use_lfn(path)` in
      `<fcntl.h>` is 1 for a path on such a volume and 0 otherwise
      (plain MS-DOS, FreeDOS with no TSR, classic DOSBox, or
      `LFN=n` in the environment). Check the path, not the
      `_USE_LFN` macro, so a CD-ROM without long names stays 8.3
      while a hard disk with the driver does not.
      `_get_volume_info` reports that volume's max component length
      (255 on VFAT) and max path length (260). `readdir` then
      returns the long name in `d_name` (256 bytes). `mkdir`,
      `rename`, and `open` accept it. `FS_PATH_N`, `PLAT_PATH_N`,
      and `UI_PATH_N` are already 260, which matches DJGPP
      `MAXPATH`. Do not add a private INT 21h AH=71h layer.

      When the probe is 0, keep today's rules: show the 8.3 name,
      and reject a create or rename that fails `fs_valid_83`.
      `FINDER.EXE`, `CWSDPMI.EXE`, `FINDER.INI`, `DESKTOP`, and
      `WELCOME.TXT` stay 8.3 names so a disk with no LFN driver
      still has them. Volume labels stay the 11-character FAT
      label (`Volume.label`).

      When the probe is 1, list, open, copy, move, delete, and
      rename use the long name. `FolderEntry.label` is 32 bytes,
      and `fill_dir_ents` cuts `d_name` at 31, so the rest of the
      name is dropped and later joins use the cut text. Store the
      whole component. `FolderModel.title` is 64, and `fs_rename`
      compares `base[64]`. Widen those so two names that differ
      only past the cut stay distinct. `name83` is not read after
      it is filled. Leave the on-disk 8.3 alias to the filesystem.

      New Folder, Rename, and Save accept a long name in that
      case. The prompt and the Save field are `UI_FIELD_N` (13)
      with `maxlen` 12 (`ui_field_set`, `fs_mkdir`, `fs_rename`).
      Let the field hold one component and scroll it inside the
      existing dialog. Do not widen the dialog to fit 255
      characters. Reject an empty name, `.` and `..`, control
      characters, and `\ / : * ? " < > |`. Reject a trailing space
      or dot. The joined path must still fit in 259 characters
      plus NUL. A name the volume cannot store alerts and creates
      nothing. Letters outside the active DOS code page are out
      of scope: DJGPP converts the UCS-2 directory entry through
      that code page.

      The Linux sandbox has no `_use_lfn`. Treat it as enabled.
      The host directory already stores long names. Use the same
      checks, without the code-page limit.

      Duplicate (`fs_duplicate_name`) still builds `STEM.001` in
      a 16-byte name from an 8-character stem. When LFN is on,
      build the numbered copy as `Name (1).ext`, `Name (2).ext`,
      retaining the full stem and extension, unique in that folder,
      and still inside the path limit. Duplicate and same-folder
      copy/paste share this rule only when LFN is detected.
      When LFN is off, keep `NAME.001`. `fs_mkdir_newfolder`
      stays `NEWFOLDR` / `NEWFOLD1` / `NEWFOL%02d`.

      Icon labels (`ui_draw_label`) keep two lines of 15
      characters inside the icon cell. A longer name ellipsizes
      on the second line. Do not grow the icon grid. List view
      clips the name to the name column. The horizontal scrollbar
      reveals the rest of a clipped name while holding the icons
      and other columns in place. All names scroll together, and
      shorter names can scroll out of view.

      Completed follow-ups: preserve full archive components and folder
      selection names; copy Duplicate directly to its numbered destination;
      allow the Linux host-path prefix without reducing the logical path
      limit; log timed New Folder/Rename results. Added LFN, per-volume
      8.3 fallback, boundary, collision, field scrolling, and logging tests;
      seed the filesystem test’s own WELCOME.TXT fixture.
      Corrected the DOS host-path mapper’s remaining 12-byte component
      truncation, which broke image open/Get Info and shortened Save names.
      DOS path translation is now shared with headless path and filesystem
      tests, including Long filename.TXT, long image names, deep paths, and
      exact length limits. Picture navigation retains the full name, and
      archive lookups no longer accept a truncated component as an alias.
      Checks: Linux/DOS Finder and installers, UI gallery, test-fs, test-zip,
      test-settings, test-install, test-picture-info, test-plat, and test-editor pass.
      Fixed ZIP extraction error 15 in DOSBox-X: create directories with
      writable mode 0755 instead of mode zero, which sets Read only.
      Existing locked extraction folders now return the permissions error;
      their attributes are preserved. Added detailed entry/source/destination
      failure logging and `make test-zip-lfn`, a headless native DJGPP test
      of writable folders, long filenames, nested/empty directories, large
      entries, and locked-folder handling. Reproduced the failure using
      Long filename test.ZIP, then extracted every entry in DOSBox-X and
      verified CRCs. The native regression test passes with LFN enabled.
      Added preflight naming for ZIP Extract: if component/path limits or
      8.3-only media require renaming, ask Cancel / Continue before any
      destination changes. Continue retains full source entry names and
      maps unique destination components, preserving directory ancestry,
      extensions where possible, and valid names already in the archive.
      Replacement names avoid both planned and existing names; ordinary
      overwrite prompts remain for unchanged names. Compact converted LFN
      names and a DOS quoting margin avoid DOSBox-X buffer-limit crashes.
      Added host tests for all name limits, unsupported characters, root
      folder conversion, collisions, raw source names beyond 260 bytes,
      Cancel without writes, and no warning for valid names. Extended the
      native DOSBox-X tests to verify both choices with LFN on and off;
      both modes pass. Dragging files/folders out of ZIPs now shares this
      preflight and asks once for the whole drop. Cancel copies no items;
      Continue copies only the selection directly into the drop target,
      retaining the archive. Name reservations cover merged selected trees
      and separate archives, and source archives cannot be overwritten.
      Added host and native LFN-on/off drop tests for both answers, valid
      names, folder descendants beyond the UI path limit, collisions,
      selection boundaries, and unchanged source archives.
      The rename-warning confirmation button is labeled Extract for both
      File → Extract and drag-and-drop.
      A real DOSLFN TSR on bare DOS remains a manual check.

- [x] **Installer command-line help and direct installation.**
      Added console help and Finder's redraw, performance, and memory
      diagnostics to the graphical installer. `/d` starts a copy at the
      chosen destination, `/y` authorizes replacement, and `/noui` requires
      both switches and reports its exit status on the console. Added Help
      and checks for switch validation, existing folders, and replacement.
      Linux and DOS installers build. Headless installer and Help checks
      passed, as did DOSBox-X console and graphical install checks.
      Follow-up: console mode prints each filename as it is copied,
      once per file. Verified multi-buffer and empty files in a headless
      install and checked output with and without WELCOME.TXT.

- [x] **Install wizard, with the license before the copy.**
      `INSTALL.EXE` opens on the location window
      (`draw_install` in `src/install/install.c`): the
      install icon, "Copy DOS Finder onto a hard disk.",
      the Folder field, the hard-disk list, Cancel, and
      Install. Make that one dialog with three pages. No
      new icons or pictures. Use the text, buttons,
      field, and list the installer already draws. The
      title stays "Install DOS Finder". The window stays
      centered and fits on 640×480. It may grow so the
      license page can show several lines. License and
      Location share a frame; Finished uses a shorter one.

      Before the first page, still require `FINDER.EXE`
      next to the installer and at least one hard disk.
      Those failures still alert and quit. Floppies and
      CD-ROM drives stay off the list. The copy still
      writes `FINDER.EXE`, `CWSDPMI.EXE`, and
      `WELCOME.TXT` when that file is there. It still
      leaves `FINDER.INI` and `DESKTOP` behind.

      License is the first page. It shows the `LICENSE`
      text, `g_license_text` from
      `build/gen/license_text.h` (`scripts/txt2c.py`).
      The installer does not link `about.c`. Depend on
      that header the way `about.o` does. The text
      scrolls in the page. Icon credits stay in the
      README. Nothing is copied here. There is no Back.
      Next opens the location page and is the
      default button. Cancel, Esc, and the close box
      quit and write nothing.

      The location page is the current screen: the
      icon, the sentence, the Folder field (default
      `FINDER`), and the hard-disk list. Back returns
      to the license and does not copy. Cancel, Esc,
      and the close box quit and write nothing.
      Install stays the default. Return in the folder
      field still starts the install. The Replace
      confirm, the progress window, the 8.3 check, and
      the same errors stay. A failed or cancelled copy
      stays on this page.

      Finished is the last page, in a centered 420×180
      window with the installer icon left of the text.
      After a successful
      copy, show it instead of the success alert in
      `report_copy`. It names the drive and the folder,
      and the start command (`D:\FINDER\FINDER` for
      drive D and folder FINDER). Done is the only
      button and the default. Done, Esc, and the close
      box quit. There is no Back. The `atexit` hint
      still prints that command after text mode
      returns. A failed or cancelled copy does not
      show this page and does not print the hint.

      Fixed the Location folder field to show the text cursor
      on hover and while dragging a selection.
      Cancel now asks for confirmation with No and Yes;
      No keeps the page, destination, and license position.
      Esc, the close box, File > Exit, and Ctrl+Q now share that
      confirmation until installation succeeds, including after a failed
      or cancelled copy. Dismissing it also keeps the installer open;
      completed installations quit without confirmation. Headless wizard
      tests cover each exit path and confirmation response.
      Removed the Welcome page so License opens directly.
      Completed with wrapped license text, keyboard scrolling,
      mouse scrollbar paging and thumb dragging. Headless
      wizard checks run in `make test-install` alongside the
      copy-rule tests; Linux and DJGPP installer builds pass.

- [x] **Calculator on the DF menu.** Put **Calculator** below
      About and a separator, followed by Settings… on the Finder,
      editor, and picture DF menus (`menus_build_finder`,
      `menus_build_editor`, and `menus_build_picture` in
      `src/app/menus.c`). The gallery DF menu stays About
      and Boot screen. The installer does not gain this
      item. `CMD_CALC` calls `app_calc()` in
      `src/app/calc.c`.

      One modeless window, `UI_WK_DIALOG`, titled
      "Calculator", built like Finder Settings: a close
      box, no grow box, and no zoom box. Choosing
      Calculator again raises that window. It is listed
      in the Window menu with the other windows. The
      Remember open windows item does not save it.

      Draw it with the widgets the rest of the program
      already uses. The readout is `ui_field_draw`
      (`src/ui/ui_field.c`). The caret sits at the end
      of that text, so the blink setting applies. Do
      not pass keys through `ui_field_key`: that widget
      only accepts an 8.3 name. Every calculator key is
      `ui_draw_button`, with regular keys 24×24 px. Zero spans
      the columns under 1 and 2; Equals spans the bottom two rows.
      Removed the duplicate division key above Plus and extended
      Plus upward to span the rows beside 7–9 and 4–6.
      Keyboard input flashes the matching pressed face for 100 ms.
      Equals is the default button, so Return runs it.
      The pressed face is the same flag the dialog
      buttons use. No new glyphs and no new button
      drawing.

      Four columns, then Clear:

      ```
      [             readout ]
      [ C ] [ / ] [ * ] [ - ]
      [ 7 ] [ 8 ] [ 9 ] [ + ]
      [ 4 ] [ 5 ] [ 6 ] [   ]
      [ 1 ] [ 2 ] [ 3 ] [ = ]
      [ 0       ] [ . ] [   ]
      ```

      Size the window to that grid plus the field and
      the frame. It fits on 640×480.

      The arithmetic is immediate. `2 + 3 * 4` is
      `(2 + 3) * 4`. Digits append to the current
      entry. One decimal point per entry. The readout
      holds at most 12 characters, and a further digit
      is ignored. An operator stores the entry and the
      operator. A second operator replaces the pending
      one. Equals, and an operator after a complete
      entry, both combine the pending operation with
      the entry. The operations are `+`, `-`, `*`, and
      `/` only. Divide by zero beeps and shows
      `Error`. A result that does not fit in 12
      characters shows `Error`. The next digit starts
      a new entry. C clears the entry, the pending
      operator, and `Error`. Backspace deletes the
      last character of the current entry and does
      not undo an operator.

      When this window is front, the same keys work:
      digits, `.`, `+`, `-`, `*`, `/`, `=` and Return,
      Backspace, and C or Esc for clear. Other keys
      stay with the menus, so Ctrl+Q still quits and
      Ctrl+W still closes. The field does not take
      letters. The calculator has File → Close and Edit → Cut
      (disabled), Copy, Paste, Clear, Select All. Copy copies the
      readout; Paste accepts a signed decimal entry up to 12
      characters; Select All highlights it for replacement.
      Percent, square root, memory, and parentheses
      are out of scope.


- [x] **Boot screen with status.** Show a startup screen after graphics
      mode is up, with a short status line for each step (set video
      mode, sandbox/volumes, load icons and cursors, scan Desktop
      folder, build the desktop). Stay on that screen until the Finder
      is ready to draw the desktop, then dismiss it. Keep it 1-bit
      homage chrome (no Apple marks).

- [x] **Live desktop: drives plus a Desktop folder.** Show every present
      volume as a disk icon (not only hardcoded `C:` / `D:`). Let the
      user put files and folders on the desktop; those items come from a
      `DESKTOP` directory in the Finder installation folder (the
      directory that contains `FINDER.EXE`, e.g. `C:\DESKTOP` next to
      the binary). Dropping onto empty desktop copies or moves into that
      folder; removing a desktop icon deletes or moves the file there.
      Refresh the icon list when the folder or volume set changes. Keep
      The Trash icon stays pinned at the bottom of the column.

- [x] **Compile-time 16-color icons.** Mouse cursors stay as they are
      (`gfx/cursors/`, baked by `scripts/png2cursor.py`). Icons are
      32×32 16-color PNGs in `gfx/icons/` (exact VGA/EGA colors,
      transparent background). `scripts/png2icon.py` writes
      `build/gen/icons_data.h` and the program links that in. Nothing
      is loaded from disk at runtime. Replace a PNG and rebuild.
      List view uses `name_16.png` when that 16×16 file is present,
      otherwise a 2×2 reduction. Original art, not Apple `ICN#`.
      The DF monogram and command glyph stay in `glyphs.c`.

- [x] **I-beam cursor** in the editor (`GrMouseSetCursor`). Baked from
      `gfx/cursors/` at compile time with arrow and wait shapes.

- [x] **XOR-outline window drag.** A title-bar drag draws a 1 px XOR
      outline and moves the window when the button is released. The
      window stays where it was during the drag. The grow box uses
      the same outline and changes the size on release. Finder
      Settings, in the Performance group: **Show window while dragging**
      restores the old behavior and moves or resizes the window every
      frame. That box starts unchecked. `FINDER.INI` `livedrag` is 1
      for the live window and 0 for the outline. The checkbox takes
      effect immediately, the same way Show seconds does. Cancel, the
      close box, and Esc put the saved choice back. OK and Apply save it.

- [x] **Yes to all / No to all** on overwrite Confirm during multi-item
      copy/move. Cancel still aborts the whole op. OK still replaces
      this name and asks again. **Yes to all** replaces this name and
      every later conflict without asking. **No to all** skips this name
      and every later conflict (leave the existing destination) and
      continues the rest of the copy/move. A single file stays
      Cancel / OK. A directory counts as multi-item, because names
      inside it can conflict one by one.

- [x] **Show Copy/Move progress immediately on drop.** `fs_copy` walks
      the whole tree (`scan_one`) to count files, folders, and bytes
      before `ui_progress_begin`, so dropping a large folder looks frozen
      until the scan finishes. Open the Copy/Move window right after
      drop, with a discovering status (files and folders found so far)
      while the tree is scanned, then switch to the existing determinate
      progress for the actual copy/move. Cancel should work during
      discovery too. Same pattern for Copy To… / Move To… (and Delete,
      which also scans before the dialog).

- [x] **Truncate long paths in the Copy window.** Copy, Move, and Delete
      draw the current path on the progress window (`p->filename` in
      `ui_draw_progress`, `src/ui/ui_progress.c`) with `ui_text` and no
      width check. A long location runs past the 360 px window and
      paints over the frame. Fit the path to the text inset (`p->w - 24`)
      and truncate it from the middle, keeping the start of the location
      and the file name, with an ellipsis between them. A path that
      already fits stays unchanged.

- [x] **Copy, Move, Delete, and Discovering dialogs.** Replace the
      progress window in `ui_draw_progress` (`src/ui/ui_progress.c`).
      Today it draws one title or path, then "N of M items" or
      "Discovering: N files, M folders", then a bar, then Cancel
      centered underneath. Use the four layouts below. The headline
      is the verb plus "N of the M files". Copy and Move show From
      and To, with the colons lined up. Delete and Discovering show
      one "File :" line. Cancel sits on the bar's row, at the right,
      and the bar stops before it. The Discovering bar is indeterminate.
      Copy, Move, and Delete fill the bar as they do now. A long
      path on any of these lines still truncates from the middle.
      Copy and Move must pass both paths; `ui_progress_update` stores
      only the destination today. Discovering must pass the path
      being scanned; the hook currently passes only the title and
      the file and folder counts.

      Copying files:

      ```
      +----------------------------------------------------+
      | Copying 5 of the 10 files                          |
      | From: C:\Testfile.txt                              |
      | To : D:\testfile.txt                               |
      | [===========================        ]  [ Cancel ]  |
      +----------------------------------------------------+
      ```

      Moving files:

      ```
      +----------------------------------------------------+
      | Moving 5 of the 10 files                           |
      | From: C:\Testfile.txt                              |
      | To : D:\testfile.txt                               |
      | [===========================        ]  [ Cancel ]  |
      +----------------------------------------------------+
      ```

      Deleting files:

      ```
      +----------------------------------------------------+
      | Deleting 5 of the 10 files                         |
      | File : D:\testfile.txt                             |
      | [===========================        ]  [ Cancel ]  |
      +----------------------------------------------------+
      ```

      Follow-up: discovery fills the bar with light gray and black diagonal
      lines moving right by 1 px every 100 ms. Detail lines in discovery
      and Copy/Move/Delete use the smaller PC8x8 font, keeping the
      headline unchanged. Headless
      `test-progress` checks pixels, motion, timing, fonts, and the
      transition back to determinate progress.

      Discovering files:

      ```
      +----------------------------------------------------+
      | Discovering 5 of the 10 files                      |
      | File : D:\testfile.txt                             |
      | [ / / / / / / / / / / / / / / / / / ]  [ Cancel ]  |
      +----------------------------------------------------+
      ```

- [x] **Floppy and CD-ROM size and label.** Opening a floppy or CD-ROM
      leaves "in disk" and "available" wrong. On DOS, `plat_disk_space`
      and `plat_volume_label` skip `A:`, `B:`, and CD-ROM so a missing
      disc does not hang or raise Abort/Retry (`src/platform/plat_dos.c`).
      The folder info strip (`fmt_info`) copies those zeros, and Get
      Info on the drive (`fmt_volume_size` in `src/app/info.c`) does
      the same. Keep the boot and desktop scan from touching the media.
      When a double-click opens the drive, or Get Info is opened on
      the drive, and the listing succeeds, read total and free space
      and, when the disc has one, the volume label. Store them on the
      `Volume` so the folder strip, the desktop caption (`A: (LABEL)`),
      and the drive Info window all show them. A 512-byte cluster
      counts as half a kilobyte, so a floppy does not show 0 in disk
      and 0 available. A later open refreshes the numbers. No media
      still leaves the icon unlabeled and the sizes empty.
      Follow-up: query size before the label so DOS refreshes media state
      on the first open. A failed size query no longer discards a readable
      label. If DOS FindFirst cannot supply a CD label, read the primary
      ISO 9660 or High Sierra descriptor through MSCDEX, keeping the
      existing 11-character label limit. Startup and desktop scans still
      avoid media. `make test-volume-dos` covers the query order, partial
      failures, descriptor fallback, bounded reads, and opt-in logging.

- [x] **Close a folder window when its folder is deleted.** File → Delete
      and a drop on Trash remove the folder, then `app_refresh_folders`
      reloads every open folder (`fs_model_reload`). If that path is
      gone the window stays on the desktop, empty. Close it, and close
      any folder window whose path is inside the deleted folder.
      Destroy goes through the existing close path so the model is
      released. Other folder windows stay open. A cancelled delete
      closes only the folders that were actually removed.

- [x] **Wait cursor on a long file read or write.** On 86Box a file
      read or write is in progress (the emulator shows disk activity)
      while the pointer stays the arrow. The wait cursor is only
      requested at a few call sites: `ui_cursor_begin_wait` around
      folder open, the picker reload, and editor load/save, plus
      `progress_open` during copy/move/delete. Other transfers never
      ask for it. On DOS `GrSleep(0)` inside `ui_cursor_begin_wait` is
      `delay(0)`, so the software cursor is not painted before a
      blocking `read`, `fread`, or `write`, and the arrow stays up for
      the whole transfer. Detect a long file read or write and show
      the wait cursor for it. Paint that cursor before the blocking
      call so it is visible while the disk is busy, not only after the
      call returns. A short read or write keeps the current cursor.
      Restore the arrow or I-beam when the transfer ends. The byte
      loops to cover include `copy_file` in `src/fs/ops.c` and editor
      load/save in `src/editor/fileio.c`.

- [x] **Install DOS Finder on a hard disk.** A separate application,
      `INSTALL.EXE`, not a command inside Finder. It links `finderui`
      and uses that chrome (dialog, buttons, hard-disk list, copy
      progress, Confirm), the same way `UITEST.EXE` is its own
      program. It is not a text-mode installer. It asks which hard
      disk to use. Floppies and CD-ROM drives are not destinations.
      It copies the Finder files that sit next to itself: `FINDER.EXE`
      and `CWSDPMI.EXE` (required on FreeDOS), plus `WELCOME.TXT`
      when that file is there so the first `DESKTOP` seed still works.
      Leave `FINDER.INI` and `DESKTOP` behind; the installed copy
      creates those for itself. Default folder name is `FINDER`. If
      that folder already contains `FINDER.EXE`, Confirm before
      replacing it. Cancel leaves the disk unchanged. Show the copy
      progress while the files are written.

- [x] **Ask for the folder name before creating it.** File → New Folder
      (Ctrl+N) calls `app_new_folder`, which calls `fs_mkdir_newfolder`
      and creates `NEWFOLDR`, then `NEWFOLD1`, `NEWFOL%02d`, with no
      prompt. Ask for the name first, with `ui_prompt`, the same name
      field as Rename. Create the folder only after the user gives a
      valid 8.3 name (`fs_valid_83`). Cancel creates nothing. An empty
      name creates nothing. If that name already exists, alert and do
      not invent a numbered name. The new folder is still selected
      afterward. Duplicate keeps using `fs_mkdir_newfolder` for its
      temporary directory and does not ask.

- [x] **Open a .ZIP as a folder.** Double-click and File → Open
      on a `.ZIP` file send it to the editor (`app_open_entry`
      treats anything that is not a directory as a document).
      Open it as a folder window, the way Total Commander enters
      an archive. The window lists one directory level of the
      archive. A directory inside it opens the next level.
      Entry names use `/`. Show only the next component. A
      folder still appears when the archive has `dir/file.txt`
      and no separate directory entry. A real directory whose
      name ends in `.ZIP` stays a directory. Match `.zip` in
      any case. An empty archive is an empty folder. A file
      that is not a zip archive alerts and does not open an
      empty window. The file uses the zip icon (`gfx/icons/zip.png`). The window
      title is the archive name, then the path inside it.

      Use [kuba--/zip](https://github.com/kuba--/zip) (the
      miniz wrapper, MIT). Vendor `zip.h`, `zip.c`, and
      `miniz.h` under `third_party/zip/` and keep that
      `LICENSE.txt` plus the miniz notice in the header. Name
      the library in the README third-party paragraph. Do not
      relicense it. Those sources are C99 (`//` comments,
      mixed declarations, `static inline`). Finder stays
      `-std=gnu89`. Compile the library with `-std=gnu11`,
      the same split as MGRX, and define `ZIP_HAVE_SYMLINK`
      as 0. Do not include `zip.h` from a gnu89 file. A small
      wrapper is the boundary.

      List with `zip_entries_total` and
      `zip_entry_openbyindex` (`zip_entry_name`,
      `zip_entry_isdir`, `zip_entry_size`). Do not extract
      the archive just to draw the window. Open the file
      through `plat_host_path` and `zip_cstream_open` on that
      `FILE`. The library already uses `"rb"` / `"wb"` /
      `"r+b"`. Do not call `zip_extract`: it creates
      directories with `lstat` and `/`, and it does not know
      DOS drive letters or the Linux sandbox. Extract one
      entry at a time onto a path Finder has already checked.

      Copy and move out of the archive extract the selected
      files, and the contents of the selected folders, with
      the existing progress dialog. Copy and move in add
      entries (`zip_entry_write` / `zip_entry_fwrite`).
      Delete removes entries (`zip_entries_delete`). Rename
      and New Folder change the archive through that same
      write and delete. Saving a text file that was opened
      from the archive writes that entry back. A symlink
      entry is shown as a file and is never created on the
      host, so it cannot escape the sandbox. Reject an entry
      name that is absolute, has a drive letter, or contains
      `..` before joining it to a destination. More than
      `FS_MAX_ENTRIES` (2048) names in one level uses the
      existing too-many alert.

      Traditional PKWARE encryption prompts once with
      `ui_prompt` and opens through
      `zip_open_with_password`. WinZip AES is not supported
      by this library; alert and leave the archive unchanged.
      DJGPP `fseek` / `ftell` are 32-bit. An archive or an
      entry that does not fit in that seek alerts and is not
      opened. A `.ZIP` stored inside another archive stays a
      file. This library opens a real file, not an entry.

- [x] **View BMP, PCX, JPEG, PNG, GIF, TGA, and Photo CD pictures.** Double-click,
      File → Open, a desktop icon, and a path on the command
      line all end in `editor_open_path`. A picture is not
      text, so it opens in a picture window instead. Match
      `.BMP`, `.PCX`, `.JPG`, `.JPEG`, `.PNG`, `.GIF`, `.TGA`, and `.PCD` in
      any case. Get Info says "Picture". The icon is already
      `gfx/icons/image.png`.

      MGRX cannot load these. `GrLoadContextFromJpeg` and
      `GrLoadContextFromPng` are the `NOJPG_1` / `NOPNG_1`
      stubs (`HAVE_LIBJPEG=n`, `HAVE_LIBPNG=n`,
      `NEED_ZLIB=n`, Key Decision 13). The BMP addon was
      removed from MGRX. There is no PCX loader. Leave that
      build as it is. Do not link libjpeg, libpng, or zlib.

      JPEG, PNG, BMP, GIF, and TGA come from
      [stb_image](https://github.com/nothings/stb) (MIT or
      public domain; keep the notice and name it in the
      README). It inflates PNG itself. GIF is the first
      frame. A transparent GIF pixel is alpha, composited
      onto white the same way as PNG. TGA is uncompressed
      or RLE, true-color, gray, or color-mapped. A 32-bit
      TGA whose descriptor names attribute bits uses that
      alpha byte, composited onto white the same way. A
      32-bit file with no attribute bits stays opaque.
      PCX is not in
      stb_image. Decode PCX in Finder: ZSoft, encoding 1
      (RLE), 1-bit, 16-color
      planar, 8-bit with the 256-color palette after the
      `0x0C` marker, and 24-bit (3 planes). Compile the
      decoder as `-std=gnu11`. Finder stays `-std=gnu89`,
      and the gnu89 sources do not include `stb_image.h`.
      Read the bytes through `plat_host_path` in binary
      mode and pass that buffer to `stbi_load_from_memory`.
      Do not let the decoder call `fopen` on a logical path.
      Kodak Photo CD (`.PCD`) is base resolution only.
      `PCD_IPI` sits at offset 2048. The 768×512 PhotoYCC
      block starts at offset 0x030000, stored as row pairs
      (two Y rows, then C1, then C2). Byte 0x0E02, masked
      with 3, turns the picture upright: 0 as stored, 1
      90 degrees counter-clockwise (512×768), 2 by 180
      degrees, 3 90 degrees clockwise (512×768). 4Base and
      16Base are not decoded. It is a native codec, the
      same way as PCX.

      The window is not `UI_WK_DOCUMENT`. A document in
      front swaps the menu bar to the editor (`menus_apply_front`).
      The Finder menus stay. Close closes the picture.
      Text Cut, Copy, and Paste do not apply. Use the
      document chrome: title is the file name, close box,
      zoom box, and both scrollbars. Draw the picture 1:1
      on a white content area. Scroll when it is larger
      than the content. Composite alpha onto white.

      Open a picture only when the screen already has 256
      colors or more (`GrNumColors()` is at least 256:
      256 colors, 16-bit, or 32-bit). The Settings choice
      "16 colors" alerts and does not open the window. Do
      not switch video mode to make a picture viewable.

      Do not call `GrResetColors` or `GrSetRGBcolorMode`.
      In 256-color mode the 16 EGA colors stay allocated
      and keep their RGB. Those are the colors `icons_ega`
      holds (`EGAR_*` in `mgrxcolr.h`): black, blue, green,
      cyan, red, magenta, brown, light gray, dark gray,
      light blue, light green, light cyan, light red, light
      magenta, yellow, and white. Icons, the desktop
      pattern, and chrome that use them still paint those
      colors. A picture pixel of one of those RGBs uses
      that same entry. The other palette slots belong to
      the picture window that is in focus. That picture's
      own colors are written there with `GrSetColor`.
      Opening another picture does not mix the two
      palettes. Focusing the other picture replaces those
      slots. Colors past the free slots use the nearest
      color already chosen for that same picture. 16-bit
      and 32-bit modes have no palette; `GrAllocColor` is
      the pixel value. Show the wait cursor while decoding.
      If the picture cannot
      be stored, or the file is not a picture of that
      type, alert and do not open an empty window.
      Animated PNG, animated GIF past the first frame,
      JPEG 2000, and JPEG XL are out of scope. A JPEG,
      BMP, GIF, or TGA that stb_image rejects, or a PCX with
      another encoding, uses that same alert. The viewer
      does not save or edit the picture.

- [x] **Full year in the list-view date column.** List view dates are
      `MM/DD/YY`. `fmt_date` in `src/app/folder_view.c` prints
      `y % 100`, so 14 March 2026 shows as `03/14/26`. Show the full
      year: `03/14/2026` (`MM/DD/YYYY`). An unknown date stays `-`.
      The column is `UI_LIST_COL_DATE` (72). Widen it if the four
      digits do not fit in the row. The header label stays "Date".

- [x] **Ctrl+C must not quit on DOS.** Pressing Ctrl+C in `FINDER.EXE`
      closes the program. DJGPP turns that key into `SIGINT`, and the
      default handler exits before Finder sees it. Stop that abort
      (`plat_init` in `src/platform/plat_dos.c`) so the program stays
      up. The key should still arrive as `GrKey_Control_C`: editor
      Copy, and file Copy in a folder window (see the next item).
      Quit stays Ctrl+Q, with the Confirm. Linux is unchanged.

- [x] **Cut, Copy, and Paste files.** A folder window and the desktop
      have Cut, Copy, and Paste disabled. `menus_build_finder` marks
      those Edit items disabled, `menus_shortcut_command` maps
      Ctrl+X, Ctrl+C, and Ctrl+V only while a document is front, and
      the handlers beep otherwise. Enable them for a folder window
      and for desktop files, with the same keys as the editor:
      Ctrl+X Cut, Ctrl+C Copy, Ctrl+V Paste. Copy remembers the
      selected files and folders. Cut remembers them and Paste moves
      them (one Paste, then the cut is spent). Paste writes into the
      front folder, or into the Desktop folder when the desktop is
      front. Use the existing copy/move progress, overwrite Confirm,
      and Cancel. A disk cannot be cut or copied. Nothing selected,
      or Paste with nothing copied, beeps. Pasting a folder into
      itself, or into a folder inside the selection, is refused.
      Keep this off the text clipboard (`plat_clip`): a file copy
      does not replace editor text, and pasted text does not become
      a file.

- [x] **`finder --help` prints the options and exits.** `pick_startup_mode`
      in `src/app/main.c` reads the arguments and then `main` always
      enters graphics mode. `--help` (and `-h`, `/help`, `/?` on DOS)
      prints the options to stdout and exits 0 before `plat_init` and
      before any video mode. The desktop does not start. List what
      the program already accepts:
      - `--640x480`, `--800x600`, `--1024x768` (also `--640`, `--800`,
        `--1024`, and the DOS forms `/640`, `/800`, `/1024`). One
        session only. Falls back to 640×480 if the mode fails.
      - `--about` opens the About window. On DOS, `/about` does the same.
      - A path opens that file or folder.
      - `FINDER_RES` is the same size override from the environment.
      On DOS, FINDER.EXE handles all four help switches before checking
      for FINDUI.EXE, creating a temporary directory, or opening a log.
      The UI gallery keeps its own arguments.

- [x] **Switch windows from the menu.** A Window menu lists every open
      window, and choosing a row brings that window to the front.
      Put the menu on both bars (`menus_build_finder` and
      `menus_build_editor` in `src/app/menus.c`). On the Finder bar
      it sits after View, and Special follows it. On the editor bar
      it sits after Edit. It stays available when the desktop is front, when
      a folder or dialog is front, and when a document has swapped
      in the editor menus. Each row is one `in_use` window in
      `ui->windows` (at most `UI_MAX_WINDOWS`, 16, which fits
      `UI_MAX_ITEMS`). Show that window's title. Order the rows
      from the front of the stack down (`z` high to low). Two
      windows with the same title are two rows: the row is that
      window. A title longer than the menu label
      (`UiMenuItem.label`, 31 characters) is cut to fit. A check
      marks the focused window or Desktop (`active_win` is -1).
      Choosing a window row
      calls `ui_window_raise` on that window, the same as clicking
      it, and the menu bar follows (`menus_apply_front`). With no
      windows open the menu is still there and shows one disabled
      row, Empty.
      Rebuild the rows when a window opens, closes, or its title
      changes, on whichever bar is showing, including while a
      document is front.
      Maximize is the first row, followed by Desktop and a separator.
      Maximize is enabled when
      the front window has a zoom box, the same moment the title bar
      can zoom it. Choosing it fills the screen the way that box does.
      When that window is already zoomed the row reads Restore and
      choosing it returns the previous size.
      Desktop returns keyboard focus to the desktop and preserves its
      selection. It restores maximized windows covering desktop items
      and moves remaining overlapping windows left. Growable windows
      can narrow to make room down to their minimum width.

- [x] **Optional VESA 800×600 and 1024×768** (keep 640×480 as the default).
      Command line `--800x600` / `--1024x768` (or `/800`, `/1024`);
      `FINDER_RES`; Finder Settings. Falls back to 640×480 if the mode fails.

- [x] **Finder settings window.** A modeless window to change Finder
      preferences, opened from the DF menu (Settings…, with About).
      Persist in an INI file next to `FINDER.EXE` (same installation
      folder as `DESKTOP/`; 8.3 name `FINDER.INI`). Load on boot before
      the first desktop paint so the saved mode and desktop look apply
      immediately. When this window exists, drop the Special menu
      resolution items (`640 x 480` / `800 x 600` / `1024 x 768`).
      Command line / `FINDER_RES` remain as session overrides. Cover
      at least:
      - Screen resolution and color depth (the live VESA sizes plus
        bpp; keep 640×480 as the default if the INI is missing or the
        mode fails).
      - Mouse speed.
      - Mouse double-click speed, with an on-window test (click the
        sample twice to see whether the current threshold counts as a
        double-click). v1 is a fixed 500 ms.
      - Desktop background color and pattern (replace the hardcoded
        50% dither in `patterns.c`). Preview in the window; apply to
        the desktop on OK/Apply.

- [x] **Boot with a log.** Finder and the installer stay
      quiet unless they are started with `--log`. On DOS,
      `/log` is the same switch. The match ignores case,
      the same way `--help` does. The choice is this run
      only. `FINDER.INI` gains no key. A start without the
      switch writes no log file.

      `--help` still prints the options and exits before
      the file is opened. `print_help` in `src/app/main.c`
      lists `--log`. The installer has no help text. It
      reads the switch and still opens 640×480 only.

      The file sits beside the program
      (`plat_install_dir`). Finder writes `FINDER.LOG`.
      The installer writes `INSTALL.LOG`. Each start
      replaces that file, so the text is this run. Open
      it after `plat_set_exe` and before `plat_init`, so
      a failure to start is in the file. When the file
      cannot be opened, start anyway. On Linux, print one
      line to stderr. Do not show an alert.

      The calls live in `plat.h` and
      `src/platform/plat_common.c`. Finder, the installer,
      the gallery, and the tests already link that file.
      With the switch off, a log call returns without
      opening a file. `FINDER_INSTALL` keeps the calls.
      On Linux, each line is also written to stderr. On
      DOS the screen is graphics once the mode is set, so
      the file is the log.

      Elapsed time comes from a new `plat_msec` in that
      same file. Linux uses `gettimeofday`. DOS uses
      `uclock`. The menu bar keeps `GrMsecTime`, which
      starts with the video mode. A line begins with the
      milliseconds since the file was opened, then the
      text. A timed step also records how many
      milliseconds it took.

      Leave mouse moves, key repeats, and paints out of
      the file. Log the work that waits on the disk or
      the mode.

      Finder (`src/app/main.c` and the calls it already
      makes) records `plat_init`, loading prefs, the
      video mode (size, depth, and a fallback to
      640×480) and how long the mode took, `ui_init`,
      icons and cursors, the desktop scan, and menus.
      The boot-screen lines stay as they are. A folder
      listing (`fs_model_reload`) records the path, how
      many names came back, and the time. Copy, move,
      and delete (`fs_copy`, `fs_copy_as`, and
      `fs_delete` in `src/fs/ops.c`) record the path,
      the bytes written when that count is known, the
      time, and the error text when it fails. Opening a
      document, a picture, or a zip records the path and
      the time. A Settings mode change records the size
      asked for and whether the previous mode came back.
      Quit writes one line. Lines already sent to stderr
      (`plat_init failed`, a saved mode that failed) are
      written to the log as well.

      The installer (`src/install/install.c`) uses the
      same calls. It records `fs_init`, the 640×480 mode,
      `ui_init`, whether `FINDER.EXE`, `CWSDPMI.EXE`, and
      `WELCOME.TXT` were found, the hard disks, and the
      result of Install, Cancel, or a failed copy. The
      copy itself is `fs_copy_as` inside `install_copy`,
      so those file times cover it. `INSTALL.LOG` is not
      a file `install_sources` copies onto the hard disk.

      `tests/plat_info_test.c` (`make test-plat`) checks
      that logging stays off until it is turned on, that
      one timed line is written, and that a second open
      replaces the file.

### Settings window

- [x] **Network Info.** Add a Network section with an original EGA
      Ethernet icon. On DOS it shows the MAC address, IPv4 address,
      subnet mask, default gateway, and DNS servers from Watt-32
      without opening an FTP connection. Show a status message when
      the DOS network is unavailable or in the Linux build. Checked
      DHCP, static settings, a missing packet driver, and FTP after
      reading Network Info.

      Completed follow-up: show the values directly in Settings on
      first selection, show the Network icon beside the values, and
      put **Refresh** below them. The icon table includes all six
      sections. Settings tests cover the compiled icon, button
      placement, mouse and keyboard access, and the full DNS list.
      DOS and Linux builds, Settings Help, and gallery checks pass.

- [x] **Date and Time section and scrolling section list.** Move Time
      format, Date format, and Show seconds from General into a fifth
      Settings section, Date and Time, below Keyboard. Keep the window
      at 448×380. Give the section list its own standard scrollbar,
      fixed-height clipped icon rows, wheel scrolling, arrow repeat,
      track paging, and live/deferred thumb dragging. Keyboard Up/Down
      selects and reveals all five sections; Page Up/Down scrolls the
      list while it has focus. Preserve independent page scroll offsets,
      draft values, previews, and save/Cancel behavior. Defaults resets
      only the selected section; General leaves date/time choices alone.
      Checked with `make test-settings`, `make linux`, and `make dos`.
      Headless checks cover the unchanged geometry, section hit targets,
      keyboard navigation, both thumb policies, scrollbar repeat/paging,
      independent scrolling, Defaults isolation, and format persistence.
      Completed follow-ups: add an original EGA calendar-and-clock
      section icon (`gfx/icons/settings_datetime.png`), replacing the
      General icon reuse, and remove the section list focus ring.
      Keep the selected row inverted, keyboard navigation active, and
      other controls’ focus rings intact. Linux/DOS builds and settings
      tests pass.

- [x] **Separate Date and Time settings group.** On Settings → General,
      place Time format and Date format in their own framed **Date and
      Time** group above Performance, separate from Desktop. Move **Show seconds** from
      Desktop into that group too. Keep the existing live previews,
      save/Cancel behavior, and keyboard focus order aligned with the
      new layout. This is the layout follow-up to the completed date
      and time format settings. Checked with `make test-settings`,
      `make linux`, and `make dos`; geometry and Tab checks cover
      group spacing, control hit targets, and the new focus order.

- [x] **Date and time format settings.** Settings → Date and Time
      offers 24-hour time (default) or 12-hour time with AM/PM, and
      DD-MM-YYYY (default), DD/MM/YYYY, MM/DD/YYYY, YYYY-MM-DD,
      DD.MM.YYYY, and YYYY/MM/DD dates. Save `hour12` and `dateformat`
      in FINDER.INI. Preview immediately in the menu clock, folder
      lists, Search, and open Get Info windows; Cancel, Esc, and the
      close box restore saved formats. OK and Apply save them, and
      Date and Time Defaults restores the defaults. File dates use local
      time consistently; unknown timestamps stay `-`. Info keeps raw
      timestamps so format changes need no new disk queries. Keep
      Show seconds for the menu clock. All date choices fit the
      existing list columns, and both popups support mouse and Tab.
      Checked with `make test-settings`, `make test-menu`,
      `make test-ui-handlers`, `make test-app`, `make linux`, and
      `make dos`. Settings tests cover defaults/missing keys, invalid
      values, INI round trips, every format, midnight/noon, local dates,
      popup geometry/focus, Apply, Defaults, and Cancel rollback.
      Completed layout follow-up: both format controls and Show seconds
      now share the Date and Time section below Keyboard.

- [x] **Resolution and color-depth pulldowns.** Replace the Screen
      radio rows in Finder Settings with pulldowns like the folder
      control in the Open and Save dialogs. One pulldown lists the
      screen resolutions. One lists the color depths. Keep the same
      choices and the same fallback when a mode fails.

- [x] **Square double-click test.** Make the Test control a square and
      place it next to the Speed and Double-click sliders. Clicking
      it twice still reports whether the draft threshold counts as a
      double-click.

- [x] **Desktop preview square.** The background preview is a simple
      square of the chosen color and pattern. A small white bar across
      the top of the square stands in for the menu bar.

- [x] **Group the settings in boxes.** Put each settings section in a
      framed group, the same way the Info window boxes File attributes.
      The group name sits on the top edge of the frame. One box for
      Screen, one for Mouse, and one for Desktop. Show seconds goes
      in the Desktop box.

- [x] **Settings lists only graphics modes the machine has.** The
      Screen group always offers 640×480, 800×600, and 1024×768, and
      always offers 16 colors, 256 colors, 16-bit, and 32-bit, as two
      independent lists (`k_res_w`, `k_res_h`, `k_res_name`, `k_bpp`,
      and `k_bpp_name` in `src/app/settings.c`). A pair the card does
      not have is still a choice. `GrSetMode` then returns a similar
      mode instead of the one that was asked for (MGRX manual,
      [Setting the video mode](https://www.fgrim.com/mgrx/mgrxpm.htm#svm)).
      `try_bpp_chain` in `src/app/video.c` already sees this: asking
      for 800×600 at 4 bpp often comes back as stdvga 640×480×4.
      The pulldowns must list only modes the current driver reports,
      so the user cannot pick a size or a depth the screen will not
      keep.

      After the video driver is current, collect the modes the way
      that page shows. `GrFirstVideoMode` and `GrNextVideoMode` skip
      entries with `present == 0` and walk drivers the current driver
      inherits, so stdvga modes are included when VESA is current:

      ```
      for (fm = GR_firstGraphicsFrameMode;
           fm <= GR_lastGraphicsFrameMode; fm++) {
          mp = GrFirstVideoMode(fm);
          while (mp != NULL) {
              /* mp->present, mp->width, mp->height, mp->bpp */
              mp = GrNextVideoMode(mp);
          }
      }
      ```

      Keep a mode when `present` is set, both sides are at least
      640×480, and `bpp` is 4, 8, 15, 16, 24, or 32. `bpp` is the
      bits-per-pixel value the driver stored. The struct comment
      says "log2 of # of colors"; the VESA driver writes
      `BitsPerPixel` and stores a 32-bit mode as 24. Map 4 to
      "16 colors", 8 to "256 colors", 15 and 16 to "16-bit", and
      24 and 32 to "32-bit". A banked mode and an LFB mode with the
      same width, height, and depth are one row. Text modes stay
      out because the walk starts at `GR_firstGraphicsFrameMode`.
      Sizes below 640×480 stay out because the chrome does not fit.
      A larger size the card reports (for example 1280×1024) is a
      row. The desktop already sizes from `GrScreenX` and
      `GrScreenY`.

      Resolution lists each distinct size, smallest first, with the
      same kind of caption (`640 x 480`). Colors lists only the
      depths present at the size that is chosen. Changing the size
      keeps the depth when that size has it, and otherwise selects
      the first depth that size has. The opening click still does
      not choose. A size that is on screen but missing from the
      table still reads Custom and is not a row.

      On DOS the walk has to see the VESA table. `select_driver` in
      `src/app/video.c` calls `GrSetDriver("VESA")` only when the
      requested size is not 640×480, so a 640×480 boot can leave
      stdvga current and hide every larger mode. Install VESA
      before the walk when that driver detects, without a
      `GrSetMode` probe and without changing the mode already on
      screen. When VESA does not detect, the list is the stdvga
      modes that are present (640×480, 16 colors).

      Linux X11 sets `GR_DRIVERF_USER_RESOLUTION`, so a size does
      not have to be in the fixed table. Keep 640×480, 800×600, and
      1024×768 there. Keep a depth only when the driver marks that
      depth present. Do not add other sizes on Linux.

      `FINDER.INI` still stores `width`, `height`, and `bpp`.
      `prefs_sanitize` (`src/app/prefs.c`) currently accepts only
      the three sizes and only bpp 4, 8, 16, and 32. A detected
      size must survive that check. Store the label's bpp (4, 8,
      16, or 32): a 15-bit mode saves as 16, a 24-bit mode saves
      as 32. Applying 16 accepts a present 15-bit or 16-bit mode.
      Applying 32 accepts a present 24-bit or 32-bit mode. A saved
      size or depth that is not in the list uses the existing
      fallback (640×480, then a depth that is present).
      `--640x480`, `--800x600`, `--1024x768`, and `FINDER_RES`
      stay session overrides and still fall back when that mode is
      absent. They do not add a row the driver did not report.
      OK and Apply call `finder_try_mode_bpp` only for a listed
      pair. A failed set still restores the previous mode. The
      installer stays at 640×480 and does not show this list.

      **Follow-up.** List packed 24-bpp and padded 32-bpp modes
      separately in Screen Colors, and save the selected depth.
      Older INIs saved both depths as 32, so startup can still use
      24 bpp at the saved resolution if 32 bpp fails. Verified
      distinct 800×600 modes in DOSBox-X and the Settings INI round trip.

- [x] **Split Finder Settings into four pages.** The centered
      Settings window is 448×380. The normal title bar,
      close box, and Settings… menu item stay in place.
      A narrow framed page list fills the height above
      the footer and selects General, Screen, Mouse,
      and Keyboard. Four evenly spaced cells use the
      file window's 32×32 icons with centered PC6x8
      names underneath and an inverted selected cell.
      General opens first. Clicking a row closes an
      open pulldown; Up and Down change pages when the
      list has the ring.

      The right side uses titled groups and stacked
      controls. General has Desktop and Performance;
      Screen stacks Resolution and Colors in a Screen
      group; Mouse has Mouse and Double-click test,
      with the test below the sliders; Keyboard has
      Key repeat, Blink rate, and Test. Color and
      pattern swatches use two rows beside the preview.

      A full-width separator sits under the icon box
      and the components, the same line the window
      already draws above the buttons. OK, Cancel, and
      Apply stay on the right, in that order, on every
      page. Defaults sits on the left and loads factory
      settings for the visible page only. General live
      previews apply immediately; the other values stay
      draft until OK or Apply. Cancel restores saved
      values. OK stays the default. Tab walks the icon
      box, then the controls on the current page, then
      Defaults, OK, Cancel, and Apply. The ring still starts on
      OK.

      General is the current Desktop group. The
      Performance group moves onto this page instead of
      keeping a page of its own. Color swatches, pattern
      swatches, the preview square, and Show seconds
      move here. Under those sit Show window while
      dragging and Show contents while scrolling. Show
      seconds and both checkboxes still apply
      immediately, and Cancel, the close box, and Esc
      still put the saved choice back. The swap-file
      checkbox and Remember open windows, when those
      items are built, go on General after Show window
      while dragging.

      Screen keeps the Resolution and Colors pulldowns,
      listing only the modes the machine has.

      Mouse keeps the Speed slider, the Double-click
      slider, and the Test square. The square stays
      mouse only. The draft threshold still decides
      the test. Slow and Fast stay as they are.

      Keyboard is new. Three sliders, drawn like the
      mouse sliders:

      - **Delay until repeat.** Long on the left, Short
        on the right. Steps are 1000, 750, 500,
        250 ms, and Off. The default is 250.
      - **Key repeat rate.** Slow on the left, Fast on
        the right. Steps are 2, 6, 10, 15, 20,
        30 per second, and Off. The default is 20.
      - **Blink rate.** Slow on the left, Fast on the
        right. The leftmost step is Off. The other
        steps are 800, 500, 300, and 200 ms. The
        default is 500. The caret is drawn for that
        long, then hidden for the same time. Off
        leaves the caret drawn.

      Store them in `FINDER.INI` as `keydelay` (ms),
      `keyrate` (per second), and `blink` (ms). Zero
      means Off for each slider. Delay and rate Off
      independently remove Finder's throttling; the
      fastest available input depends on the host.
      DOS maps Off to the BIOS minimum delay of 250 ms
      and maximum rate of 30 per second. A missing key
      uses the default.
      `prefs_sanitize` clamps each one to its steps.
      A one-line test field sits under the sliders and
      is in the Tab chain. Holding a key there uses the
      draft delay and rate. Its caret blinks at the
      draft rate. The rest of Finder keeps the saved
      values until OK or Apply. Cancel, the close box,
      and Esc drop the draft.

      OK and Apply save the three keys and put them to
      work. On DOS, set the BIOS typematic with
      INT 16h, AH=03h, AL=05h. The delay steps use BIOS
      delays BH 3, 2, 1, and 0. Map the rate to
      the nearest BIOS rate, about 2 through 30 per
      second. Do this at startup from `FINDER.INI` as
      well, after `prefs_load`. Quitting leaves that
      rate in place. On Linux, MGRX reports a press
      (`GREV_KEY`) and no release, and it does not
      export the Display, so Finder does not change
      the X server. The first press of a key is used
      at once. Further presses of that key are dropped
      until `keydelay` has passed, and then kept only
      as often as `keyrate` allows. A different key, or
      a quiet gap longer than the delay (250 ms when
      delay is Off), starts over.
      The rate cannot be faster than the repeats the
      system already delivers.

      Blink applies to the editor caret (`GrVLine` in
      `src/editor/editor.c`) and the text-field caret
      (`src/ui/ui_field.c`). The idle wait that already
      wakes for the clock and the scroll arrows also
      wakes for the next blink. A selection draws no
      caret, so it does not blink. The scrollbar arrow
      timings (`UI_SCROLL_ARROW_DELAY` 250 and
      `UI_SCROLL_ARROW_REPEAT` 50) stay as they are.
      Menu blink is a separate control on the General
      page.

- [x] **Blink a chosen menu item before it closes.**
      Releasing the mouse on a menu row, or pressing
      Return on the highlighted row, runs `menu_invoke`
      in `src/ui/ui_menu.c`. That function closes the
      menu and then runs the command. Before the close,
      blink the chosen row. The count is Off, 1, 2, or
      3. The default is 3.

      The row is already drawn inverted (`ui_draw_pulldown`
      fills it black when `menu_hilite` matches). One
      blink draws that row normal, paints the pulldown,
      waits 50 ms, draws it inverted again, paints, and
      waits 50 ms. Three blinks wait 300 ms in total.
      Repeat that for the count. The menu
      stays open through the blinks, including the
      inverted title. Then `ui_menu_close` runs and the
      command runs, as it does now. Paint each phase
      with the pulldown path in `paint_region`
      (`src/ui/ui_core.c`). Marking the item dirty is
      not enough: the handler has not returned, so the
      idle loop will not flush it. Off skips the blink
      and closes at once.

      A disabled row still beeps and closes, with no
      blink. A separator, Esc, a click on the menu
      title, and a release outside the pulldown close
      with no blink. A shortcut that never opens the
      menu (`menus_shortcut_command`) still runs at
      once and does not blink. Mouse release and
      Return both go through `menu_invoke`, so both
      blink. The caret blink rate does not time this.

      The control is on the General page, in the Menu
      blinking group. It is a slider: Off on the
      left, then 1, 2, and 3. Store it in `FINDER.INI`
      as `menublink` (0, 1, 2, or 3). A missing key is
      3. `prefs_sanitize` clamps it to those four.
      OK and Apply save it. Cancel, the close box, and
      Esc drop the draft. The next chosen menu item
      uses the saved count. The window remains 448×380;
      compact group spacing fits the slider above the footer.
      Completed layout follow-up: Menu blinking sits directly below
      Desktop, followed by Date and Time and Performance. Tab order
      follows that layout. Checked with `make test-settings`,
      `make linux`, and `make dos`.

### Editor

- [x] **Word wrap.** Add a word-wrap command on the Edit menu (editor
      menu bar). The choice is saved in `FINDER.INI` and restored on
      boot.

- [x] **Move by word.** Ctrl+Left and Ctrl+Right move the caret to the
      previous or next word. Ctrl+Shift+Left and Ctrl+Shift+Right
      extend the selection by that word.

### Info window

- [x] **Fit the frame to the visible Info groups.** Drives, FTP items,
      and other items showing General alone open at 400 by 198. The
      frame fits the visible groups on open and refresh. Verified the
      layouts and refresh with headless rendering at 640 by 480.

- [x] **DOS file attributes.** Remove the Locked checkbox. Under the
      Modified label, add a group named "File attributes" with
      checkboxes for Read only, Hidden, System, and Archive. Each box
      reads and writes that DOS attribute on the item.

### UI chrome

- [x] **Focus windows opened from the desktop.** Double-clicking a drive
      or file keeps focus on the new or raised window instead of returning
      it to the desktop after opening. Single clicks and failed opens keep
      desktop focus. Updated Desktop help and added headless checks for
      opening, raising, keyboard routing, and returning to the desktop.
      Checked with `make test-ui-handlers test-help` and Linux/DOS builds,
      including both installers.

- [x] **Simplify picker drive controls.** Removed the inactive Eject
      button from Open, Save, and Select dialogs and their keyboard
      focus order. Drive occupies its former position with the current
      drive icon and a single-line PC8x8 caption above it, formatted
      as C: (MS-DOS), or just C: when no volume label is available.
      Uses cached volume metadata and follows the current directory
      without extra drive queries. Checks: test-ui-handlers and Linux/DOS
      Finder, installer, and gallery builds.

- [x] **Label folder picking Select.** The choose-folder action button
      says Select; file Open and Save retain their labels. Updated the
      gallery guide and picker documentation. Checks: test-ui-handlers
      and Linux/DOS gallery builds.

- [x] **Complete the UI gallery.** Controls has one example of each
      application control, including working buttons, stepper, selection
      list, and a slider-driven progress bar, in a scrolling window.
      Placed the progress bar directly below the slider in the same
      group so both remain visible while changing the value.
      Follow-up: added simulated media transport and Help navigation,
      disabled button/pulldown states, a working folder browse button,
      a mixer-style vertical slider with Mute, and a guide link with
      the hand pointer. The pulldown list can hang outside the frame
      within screen bounds. Headless checks cover transport/history
      limits, disabled clicks, canceled presses, volume drag clamping,
      mute, link/field cursors, and hanging-popup dismissal.
      Renamed Widgets to Icons and Glyphs. It contains all 23 Finder
      icons in both sizes, including Sound, MIDI, Search, and Date/Time,
      plus all 13 glyphs (including Help back/forward) in labeled normal
      and inverted pairs, labels, and fills. Wrapped glyphs into rows and
      sized the scrollable content to reach every sample. Added a cursor
      selector with a scoped preview and a font viewer for all seven
      built-in fonts, marking the three used fonts
      and showing samples, metrics, and byte glyph maps. Added headless
      gallery interaction checks. Checks: Linux/DOS gallery builds,
      test-gallery, test-ui-handlers, test-settings, and test-progress.

- [x] **Remember open windows.** On quit, save the open windows.
      On the next launch, after the desktop is ready and before
      the boot screen goes away, open them again. Finder
      Settings, on the General page, has a checkbox **Remember
      open windows**. It starts unchecked, so a quit writes
      nothing until the user turns it on. OK and Apply save the
      choice. Cancel, the close box, and Esc put the saved
      choice back. It sits under Show seconds in the Desktop group
      and follows it in the Tab order.
      The choice and the window list go in `FINDER.WIN`
      beside the program, the same directory as `FINDER.INI`
      (`plat_install_dir`). `FINDER.INI` gains no key for this.
      The file is 8.3. Quit with the box checked rewrites the
      list from the windows still open. Quit with it unchecked
      does not restore those windows on the next launch.
      Save folder, document, and picture windows: path, position,
      and size. A folder also saves view and sort. A picture
      also saves its scale. About, Info, Settings, Calculator,
      the license window, and the progress dialog are not saved.
      The front
      window comes back in front. A path that is gone is skipped.
      A picture is skipped when the screen has fewer than 256
      colors. A picture inside a zip opens by the temp-file rule
      above. A saved position that falls off the screen after a
      mode change is moved back on.

      Implemented in `src/app/session.c`: versioned `FINDER.WIN`,
      Settings draft/commit/cancel behavior, saved stacking order and
      desktop focus, folder sort direction, picture scale and original
      archive paths, maximized frames, and screen clamping. Quit confirms
      every document before capturing the list or freeing a document;
      Save As paths are included and Cancel leaves the windows open.
      If saving the window list fails, offer Cancel and Quit: Cancel leaves
      Finder open; Quit continues shutdown without saving window positions.
      The quit tests cover both choices and successful session saves.
      Unnamed documents have no path to restore and are omitted.
      Temporary writes and a rollback copy preserve the saved list on
      failure. Session operations and per-path restoration are logged
      through `--log`. Checked with `make test-session`,
      `make test-settings`, `make test-picture-info`, `make test-editor`,
      `make linux`, `make dos`, `make uitest`, and `make uitest-dos`.
      Layout follow-up: put the control groups in a clipped scrolling pane
      with a fixed selector and footer. Tighten the control and group spacing,
      and put Remember open windows directly below Show seconds in Desktop
      in both visual and Tab order. Support wheel,
      Page Up/Down, held arrows, track paging, live/deferred thumb dragging,
      per-page offsets and focus reveal. Headless Settings tests cover
      scrolling, focus, clipping hit tests, fixed chrome and arrow repeat.
      Hide the scrollbar and disable its hit target when the page fits.


- [x] **Image group on Get Info.** Picture files add a framed
      Image group below File attributes; other files and volumes
      keep the original height. Pixel size comes from the source
      header without decoding; unreadable headers show a normal dash (`-`).
      File → Image information (Ctrl+I) opens or raises the same modeless
      Info window and leaves the picture open.

- [x] **Color depth on the Image group.** The second row shows
      source depth and palette status from BMP, PCX, GIF, PNG,
      TGA, JPEG, and TIFF headers, with a normal dash (`-`) when unknown.
      It does not report the decoded RGBA buffer's depth.

- [x] **One byte bar for Copy and Extract.** The bar in
      `ui_draw_progress` (`src/ui/ui_progress.c`) is `done / total`.
      A plain copy (`copy_file` in `src/fs/ops.c`) adds every
      `write`, so that bar follows bytes written to the destination.
      Extract and a zip copy (`copy_one_file` in `src/fs/zipfs.c`)
      call `zipio_extract` or `zipio_write_file` as one blocking
      call, then add the whole uncompressed size. A large entry
      sits still, then the bar jumps. `ui_progress_begin` sets
      `done` back to 0 whenever the window is already open, so a
      second begin in the same operation empties the bar.
      Compress fills a temp zip, `hk->end` closes the window, and
      `install_zip` then copies that zip onto the destination with
      `copy_host_bytes`, which does not move a bar. The bytes that
      land on disk are not the bytes the bar showed.
      One Copy, Move, Extract, or Compress keeps one bar. `done`
      only increases. The total is the number of bytes that will
      be written to the destination, and the fill is how many of
      those bytes have been written. That includes the final copy
      in `install_zip` and each entry `zipio_extract` writes.
      Do not call `ui_progress_begin` again in the middle, and do
      not close the window before that destination write finishes.
      When a step cannot report how many destination bytes it has
      written, the bar shows that item only: bytes of this item
      written, out of this item's size. The headline still says
      which item of how many. The next item starts its own fill.
      Use that per-item fill only when the running total of
      destination bytes is not available.

- [x] **Scrollbar arrows keep scrolling.** While a scrollbar arrow is
      pressed, keep scrolling in that direction until the file or list
      reaches that end.

- [x] **Scrollbar button turns black.** While the scrollbar button is
      pressed, fill it black.

- [x] **Command glyph inverts with the row.** A selected menu item that
      shows the Ctrl icon inverts that icon with the rest of the row.

- [x] **Remove Put Away.** Drop the Put Away item from the File menu.

- [x] **Eject CD-ROM from Special.** Make Eject work for CD-ROM drives
      and move it from the File menu to the Special menu. Enable it only
      for one selected CD-ROM on the front desktop. Open only the tray;
      keep the drive listed, its icon selected, and open windows in place.
      Check menu selection policy, repeated eject, MSCDEX tray-open requests,
      device/transport failures, and opt-in result/timing logs headlessly.
      Block eject with an error while the CD player is playing on that
      drive, without sending a tray command; playback on another drive
      does not block it. Cover both cases in the application tests.

- [x] **Close and zoom boxes show pressed.** While the pointer is
      down inside the close box or the zoom box, replace that 11×11
      box with the glyph below (`#` black, `.` white). The zoom box
      drops its inner square for this glyph. Dragging outside restores
      the normal box. Releasing inside still closes or zooms.

      ```
      ###########
      #....#....#
      #.#..#..#.#
      #..#.#.#..#
      #.........#
      ####...####
      #.........#
      #..#.#.#..#
      #.#..#..#.#
      #....#....#
      ###########
      ```

      The border is the existing frame. A vertical stroke runs down
      the center column and a horizontal stroke runs across the middle
      row. Both stop for a 3×3 white gap in the center. Each corner of
      the interior has a two-pixel diagonal tick.

- [x] **Keyboard navigation in an open menu.** Alt opens the first
      menu, and Left and Right move between menus
      (`ui_menu_handle_key` in `src/ui/ui_menu.c`). Up, Down, Home,
      End, and Return are not handled there. `ui_dispatch` then gives
      them to the editor or to `app_handle_key`, so they walk icons
      or move the caret behind the pulldown. `menu_hilite` changes
      only when the pointer moves. While a menu is open, those keys
      stay in the menu. Up and Down move the inverted row, skipping
      separators and disabled items. With nothing highlighted, Down
      selects the first item that can run and Up selects the last.
      Home and End jump to those same ends and stop there. Return
      runs the highlighted item: close the menu, then
      `menus_handle_command`, the same as releasing the mouse on
      that row. Return with nothing highlighted does nothing. Esc
      still closes. Ctrl+letter still runs and closes. Left and
      Right still switch menus and clear the highlight. Opening
      with Alt still starts with no row highlighted.

- [x] **The focused widget owns the keyboard.** One control has
      focus, and only that control takes the keys. A key must not
      also change another control in the same window. In the
      installer (`install_event` in `src/install/install.c`) the
      folder field and the hard-disk list share the window.
      Tab and Shift+Tab switch between them. Down leaves the
      field for the list. Up on the first drive returns to the
      field. While the field is focused, Up does not change the
      selected drive, and Left, Right, Home, and End edit the
      name. The list row is inverted only while the list has
      the keys. Clicking the field or a drive row moves focus
      the same way. Return always starts the install. Esc
      always closes. Save has the same leak
      (`pick_run` in `src/ui/ui_picker.c`): Up, Down, Page Up, and
      Page Down in the filename field move focus onto the file
      list. Those keys stay in the focused field. Tab still moves
      focus between the filename field and the list. A control
      that does not have focus does not take the key.
      A dialog with more than one button moves the ring with Tab,
      Right, and Down to the next button, and with Left, Up, and
      Shift+Tab to the previous button. Return uses the button
      that has the ring. The prompt is the exception: Tab focuses
      the name field, and the arrows stay in that field. The UI
      gallery’s Button focus window and the Dialogs menu exercise
      this.
      Button focus is one chain. Next from OK enters the name
      field, then that group’s Cancel and OK, then it wraps.
      In the name field, Tab and Down leave it. Left and Right
      edit. Open, Save, and choose-folder walk the directory
      button, the file list, the Save name, Drive, Open
      or Save, and Cancel. Return runs the focused button.
      A click selects a row. A double-click or Return on a folder
      opens that folder and leaves the dialog up. In choose-folder,
      the Select button confirms the folder on screen.
      Return in the Save name still saves, and Up and Down stay
      in that field.
      Finder Settings walks Resolution, Colors, Speed,
      Double-click, the color row, the pattern row, Show
      seconds, Show window while dragging, Show contents
      while scrolling, OK, Cancel, and Apply.
      The Test square is mouse only. Tab and Ctrl+I are both
      key code 0x09, so Get Info runs only when Ctrl is held.
      Tab and Shift+Tab move the ring. The window opens on OK.
      Return or Space runs the focused control. A slider uses
      Left and Right. A swatch row uses Left and Right. An open
      pulldown keeps the keys.

- [x] **Ask where to Extract or Compress on a read-only disk.**
      Extract writes beside the zip. `app_extract_zips`
      (`src/app/app.c`) takes `fs_parent` and passes it to
      `fs_zip_extract`. Compress writes beside the first selected
      item (`fs_zip_compress_dest` in `src/fs/zipfs.c`). A CD-ROM
      (`PLAT_DRIVE_CDROM`) or another read-only folder or volume
      (`plat_readonly`, or the DOS read-only attribute on that
      folder) cannot take that file. Before any write, ask for a
      folder with the existing folder picker (`ui_pick_folder`).
      The extract folder still uses the archive name without
      `.ZIP`, and the zip still uses the first item's 8.3 stem.
      Only the parent changes. Cancel writes nothing. A hard disk
      that is writable keeps the current location and does not
      ask. A chosen folder that is also read-only asks again and
      does not start the write.

- [x] **Lock glyph on a read-only folder or drive.** Draw
      `gfx/glyphs/folder_lock.png` in a folder window, in the info
      strip, at the left pad, before the left-hand “N items” text. Do
      not draw it on desktop icons or in icon view. In list view, a
      read-only folder draws it at the lower right of the 16×16 icon.
      A read-only file does not draw it. The art is baked by
      `scripts/png2glyph.py` into `build/gen/glyphs_data.h` the same
      way as `df.png`, `check.png`, and `down.png`. Replacing the PNG
      and rebuilding changes it. The strip does not invert the lock.
      A selected list row does. A CD-ROM drive (`PLAT_DRIVE_CDROM`)
      is read-only. A folder is read-only when that folder itself has
      `PLAT_ATTR_RDONLY` (0x01), or when it sits on a CD-ROM. Folder
      listings (`src/fs/folder.c`) keep `FS_ATTR_DIR` (0x10) and the
      read-only bit on `FolderEntry.attr`. On Linux the stat already
      done for that entry sets the same bit when the file or directory
      is not writable. The window lock uses the open path, not a child
      entry.
      `gfx/glyphs/icon_lock.png` is the badge on a 32×32 icon. It sits
      at the lower right of a read-only file or folder, on the desktop
      and in icon view, only when the folder that contains that item
      can be written. A file in list view draws `icon_lock_16.png`
      (8×8) there instead, so the badge stays inside the row. A
      selected icon inverts it. Drive icons do not draw it. Replacing
      a PNG and rebuilding changes it. The icon grid stays the same
      size.

- [x] **DOS version on About.** Add a line on the About window
      (`draw_about` in `src/app/about.c`). On DOS it is
      `_get_dos_version` from `<dos.h>`. Call it with a nonzero
      argument so the true version is shown. The high byte is the
      major version and the low byte is the minor, printed as
      `6.22` (`5.00`, `7.10`). On Linux the line says there is no DOS.
      The line sits above the CPU line, and both sit above the memory lines. The
      license button stays one row under the last line, and
      `UI_ABOUT_H` grows to fit.

- [x] **CPU on About.** Add a line on the About window for the
      processor running the program. On DOS call
      `__dpmi_get_version` (`<dpmi.h>`, Int 31h AX=0400h).
      `__dpmi_version_ret.cpu` is 2 for an 80286, 3 for an
      80386, 4 for an 80486, and 5 or higher for a Pentium or
      higher. Show those names. On Linux use the model name from
      `/proc/cpuinfo`, cut to the About column. If that read
      fails, leave the line out. The license button stays one
      row under the last line.

- [x] **About shows physical memory, full Finder allocation, and available virtual memory.**
      Keep the installed physical RAM reading. Count the initial executable,
      stack, DJGPP heap blocks (including retained storage), and page-rounded
      independent DPMI picture blocks; do not double-count malloc fallbacks.
      Keep only the host available virtual figure in About (RAM plus swap),
      remove the allocated virtual row. Short labels are Physical RAM, Finder
      memory, and Virtual available; right-align results in one shared column
      with at least a 16 px gap after the labels.
      Retain allocated/available totals internally from AX=050Bh. For verified
      CWSDPMI r7, derive both from its AX=0500h RAM-plus-swap budget and
      remaining pages, including disabled swap and 4 GiB totals. Supplement
      partial 050Bh results without replacing valid fields. Fall back for
      other hosts to supported AX=0500h allocated ranges; show Unavailable for
      missing totals, rather than substituting the largest free block.
      Linux uses process VmSize and host commitment/budget. Expand About to
      460×256 (244 without CPU), with the license button below all three rows.
      Native DOS tests cover allocation/free, malloc fallback, host/client
      separation, supported zero, sentinels, failures, and near-4 GiB math.

- [x] **Open a picture from inside a zip.** `editor_open_path`
      (`src/editor/editor.c`) alerts "DOS Finder cannot open a
      picture from inside a zip archive." and returns when
      `fs_zip_is_inside` and `fs_is_image_name`. Extract that
      one entry to a temp file and open the temp with
      `picture_open_path`. The picture loader picks the format
      from the extension, so the temp name keeps the picture's
      8.3 extension (`.JPG`, `.BMP`, and the rest). `make_temp`
      in `src/fs/zipfs.c` uses `C:/~Z#####.TMP`, which is not a
      picture name. Use the session password already kept for
      that archive. A 16-color screen still alerts "Pictures
      need 256 colors or more." and does not extract. Closing
      the picture window deletes the temp. The viewer does not
      write the entry back. Opening the same zip entry again
      raises that window. A failed extract alerts with the zip
      error, leaves no picture window, and leaves no temp file.
      A picture that is not inside a zip is unchanged.
      `PIC_MAX_OPEN` still applies.

- [x] **A sixth picture can replace the oldest one.** At most 5
      picture windows may be open (`PIC_MAX_OPEN` in
      `src/picture/picture.c`). Opening a picture that is already
      open still raises that window. When a new picture would pass
      the limit, Confirm names the picture in the window that was
      opened first among the ones still open. The question is
      "Close NAME, opened first, and open NEW?" Cancel and Esc
      close nothing and open nothing. OK uses the picture close
      path (`picture_close`, then `ui_window_destroy`), so the
      buffer is freed, then opens the chosen file. Previous and
      Next still replace the picture in the same window, keep that
      window's place in the open order, and do not ask.

- [x] **Icon to list stays A–Z.** A new folder is icon view, sort
      by name, ascending (`sort` 0, `sort_dir` 0 on `FolderModel`).
      View → by Name, by Size, by Kind, and by Date call
      `app_set_view` (`src/app/app.c`). When the column is already
      the current sort, that function flips `sort_dir`. Name is
      already the sort, so by Name from icon view turns A–Z into
      Z–A. Leaving icon view for by Name, by Size, by Kind, or
      by Date sets that column and keeps ascending (`sort_dir` 0),
      then sorts. A–Z means name order for by Name, and the low
      end of the column for size, kind, and date (small size, then
      the same kind order `cmp_ent` already uses, then older
      dates). Folders stay above files. Choosing the same column
      again while the window is already a list, or clicking that
      list header (`folder_event` in `src/app/folder_view.c`),
      still reverses the direction. View → by Icon still only
      changes the view.

- [x] **Reduce TIFF and monochrome picture memory.** Convert the libtiff
      raster to straight RGBA in place, without a second full-size buffer.
      Store opaque black-and-white pictures at one bit per pixel after
      compositing, using the same source lookup for zoom and rotation.
      Keep the EGA black and white cells in palette modes. Log mapping
      time, result, storage format, and pixel bytes through `--log`.
      `G4.TIF` (2464 by 3248) retains 1,000,384 pixel bytes instead of
      32,012,288. Stripped one-bit grayscale TIFFs with ordinary or
      mirrored orientations now decode straight to packed pixels,
      bypassing full-size RGBA, normalization, compositing, and packing.
      Other TIFF layouts keep the RGBA path.
      Checked with `make test-picture`, `make test-picture-info`, Linux
      and DOS builds, and a headless decode/pack comparison of every
      pixel in the local `G4.TIF`.
      Follow-up: add stage timings for file reads, metadata, decode,
      compositing, buffer releases, and window attachment. TIFF logs its
      dimensions/compression/strip layout, raster allocation, libtiff
      decode, close, and RGBA normalization separately, with a total and
      failure reason. Picture-open logs name the returned window slot
      separately from success. Headless tests cover TIFF success/failure
      diagnostics and read-error reporting; Linux and DOS builds pass.
      Direct-decode tests cover Group 4, both photometrics and fill
      orders, odd widths, flips, multiple strips, BigTIFF, damaged data,
      and RGBA fallbacks. Every pixel of the local `G4.TIF` matches the
      original RGBA decoder; the packed path allocates no RGBA raster.

- [x] **Open a TIFF picture with libtiff.** Double-click,
      File → Open, a desktop icon, a command-line path, and
      a picture inside a zip already end in the picture
      window. Add `.TIF` and `.TIFF`, any case, to that
      path. Get Info and list view say Picture. The icon
      stays `gfx/icons/image.png`. stb_image does not decode
      TIFF. Use [libtiff](https://libtiff.gitlab.io/libtiff/)
      4.7.2, the stable release named on that page
      (source [gitlab.com/libtiff/libtiff](https://gitlab.com/libtiff/libtiff),
      tarball [download.osgeo.org/libtiff](https://download.osgeo.org/libtiff/)).
      Vendor it under `third_party/libtiff`. The license is
      the libtiff license (Sam Leffler and Silicon Graphics).
      Keep the notice, do not relicense it, and name libtiff
      in the README.

      Build a static library for the host gcc and for the
      DJGPP gcc this tree already uses. Do not build the
      tools (`tiffinfo`, `tiffcp`, and the rest). Finder
      stays `-std=gnu89` and does not include `tiffio.h`.
      The boundary is `src/picture/pic_tiff.c`, compiled
      `-std=gnu11` and listed in `PIC_CODEC_SRCS`.
      `picext.h` gains `PIC_FMT_TIF` and both extensions.
      `g_codec` in `picload.c` gains one row that calls
      `pic_decode_tiff`.

      Read the file through `plat_host_path` in binary mode,
      the same way PCX does. Pass that buffer to libtiff
      with `TIFFClientOpen` (read, seek, size, and close on
      the buffer). Do not call `TIFFOpen` or `fopen` on a
      logical path. Decode the first image with
      `TIFFReadRGBAImageOriented` and `ORIENTATION_TOPLEFT`,
      so a file stored bottom-up is drawn upright. Each
      pixel comes back as 8-bit RGBA with red in the low
      byte (`TIFFGetR` and the rest). Copy it into the RGBA
      buffer from `pic_block_alloc`. Alpha is composited
      onto white by `pic_over_white`. Strips and tiles both
      count, because that call reads either layout. A later
      page in a multi-page file is not shown. BigTIFF is in
      scope when the file is under the existing 32 MB cap.

      Codecs libtiff implements by itself are in scope:
      uncompressed, PackBits, LZW, and CCITT. Deflate
      (compression 8) goes through the miniz already
      vendored for zip (`third_party/zip/miniz.h`), using
      its zlib-compatible names. Do not vendor a second
      zlib for this, and do not turn zlib on in the MGRX
      build. MGRX stays `HAVE_LIBJPEG=n`, `HAVE_LIBPNG=n`,
      and `NEED_ZLIB=n`. If miniz cannot satisfy those
      deflate calls, vendor zlib under `third_party/zlib`,
      keep its notice, and name it in the README. JPEG in
      TIFF, old JPEG, WebP, Zstd, LZMA, and JPEG 2000 stay
      out, so libjpeg is still not linked. A TIFF that uses
      one of those, or that libtiff rejects, uses the
      existing not-a-picture alert and does not open an
      empty window.

      The rest of the viewer stays as it is. A 16-color
      screen alerts "Pictures need 256 colors or more." and
      does not change the video mode. The wait cursor shows
      while decoding. The window does not save or edit.
      Inside a zip, `.TIFF` is written as `.TIF` on the
      temp file, the same way `.JPEG` is written as `.JPG`
      (`src/fs/zipfs.c`), so the 8.3 name still selects
      this format. The Image group follow-ups read width
      and height from `ImageWidth` and `ImageLength`, and
      the depth row from `BitsPerSample` and
      `SamplesPerPixel`. A palette photometric is
      "8-bit, palette". `make test-picture` covers an
      uncompressed gray file, a palette file, a PackBits
      or LZW RGB file, a Deflate file, a bottom-up
      orientation, a second page that is ignored, and a
      bad header. `make dos` links the same codec.

- [x] **Scroll with the mouse wheel.** A notch moves the
      list or the scrolling view under the pointer. The
      choice is a checkbox, so it can be turned off.

      The box is on the Mouse page, in the Mouse group,
      under the Double-click slider. Label it "Scroll
      with the mouse wheel". It is in the Tab walk. The
      group grows to fit it. The page already scrolls,
      so the test square moves down with it. Store it
      in `FINDER.INI` as `wheel` (0 or 1). A missing
      file, and a missing key, stay on. The box applies
      immediately, the same way Show contents while
      scrolling does. Cancel, the close box, and Esc put
      the saved choice back. OK and Apply save it.
      `prefs_sanitize` clamps it to 0 or 1.

      Linux already reports a notch. X11 button 4 is
      `GRMOUSE_B4_PRESSED` (up) and button 5 is
      `GRMOUSE_B5_PRESSED` (down) in `grev_x11.c`.
      Settings uses those today and moves its pane 48 px
      (`settings_event` in `src/app/settings.c`). That
      private handler goes away. One shared handler
      scrolls, so the pane does not move twice. The
      release codes do nothing. One notch is one press.

      DOS does not report a notch. `grev_dj2.c`
      `_ReadMouseData` calls INT 33h AX=3 and keeps BX
      as the buttons, then `_GrReadInputs` looks only
      at the left, middle, and right bits. CuteMouse's
      WheelAPI puts a signed count in BH on that same
      call and then clears it. Probe INT 33h AX=0011h
      once. AX coming back as 574Dh (`WM`) means BH is
      the wheel. A negative count is up and a positive
      count is down, one event per notch. Any other AX
      means the driver has no wheel, and BH is ignored.
      Patch `grev_dj2.c` from `scripts/patch-mgrx.sh`,
      the same way `grev_x11.c` is patched. A sideways
      notch, `GRMOUSE_B6_PRESSED` or
      `GRMOUSE_B7_PRESSED`, scrolls sideways by the
      same step where that window has a horizontal bar.
      A driver that never sends those codes stays
      vertical only.

      Off drops every wheel event. Settings, the lists,
      and the other views stay where they are. On
      scrolls the view under the pointer. It does not
      raise that window. A menu that is open eats the
      notch, and so does a drag or a marquee. A dialog,
      the Open, Save, or choose-folder picker, and
      progress handle the notch in their own loops.
      The main loop alone is not enough. A notch that
      wakes the screensaver is that wake and is not
      delivered to the window under the pointer.

      One vertical notch moves:

      - a folder list, the Search results, and the
        Open, Save, and choose-folder lists by three
        rows
      - a folder in icon view by one icon row
      - a document, a picture, the license window, and
        any other text window by 48 px
      - the Settings pane by the 48 px it moves now
      - the CD drive list and the track list, when
        those rows scroll, by three rows
      - the installer license page by three lines

      The installer has no checkbox. Its license page
      always honors a notch. The hard-disk list does
      not scroll. The gallery has no checkbox and uses
      the default, on. The desktop, a menu, an alert,
      a confirm, a prompt, progress, Calculator, About,
      Info, and the sound window do not scroll. A notch
      there does nothing and does not beep. A view that
      is already at that end stays there. Show contents
      while scrolling does not defer a notch. The
      content moves, and the thumb follows.

      `make test-settings` covers the default, a missing
      key, the clamp, and Cancel. A headless check
      moves a list three rows when the option is on and
      leaves it when the option is off, and treats a
      wheel count of -1 as up and 1 as down.

- [x] **CPU identification with libcpuid.** Replace the coarse
      About processor line with the name from
      [libcpuid](https://github.com/anrieff/libcpuid). Today
      `plat_cpu_name` (`src/platform/plat_dos.c`,
      `plat_linux.c`) is the DPMI type on DOS (80286, 80386,
      80486, or "Pentium or higher" via `plat_cpu_label`) and
      the `model name` from `/proc/cpuinfo` on Linux. About
      (`draw_about` in `src/app/about.c`) prints `CPU:` plus
      that text and drops the line when the read fails.
      `UI_ABOUT_H` is 12 px shorter without it.

      Vendor the library under `third_party/libcpuid`. Pin
      release v0.8.2 (BSD, Veselin Georgiev, `COPYING`). The
      license stays with those sources. Name libcpuid in the
      README License section. Do not relicense it. Finder
      stays `-std=gnu11` and does not include `libcpuid.h`:
      that header includes `<stdbool.h>`. One boundary file
      calls `cpuid_get_raw_data` and `cpu_identify`. Compile
      only the x86 identify sources. Leave out `cpuid_tool`,
      the Python bindings, the MSR driver, clock measurement,
      and the ARM sources.

      The About line uses `brand_str` when it is not empty,
      otherwise `cpu_codename`. Cut it to the column the way
      the Linux model name is cut now. Do not add rows for
      cores, cache, or flags, and do not add a separate clock
      row. A processor without the
      CPUID instruction (80286, 80386, and an 80486 that
      lacks it) keeps `plat_cpu_label`. Do not execute CPUID
      unless the ID bit says the instruction exists. If
      identify fails on Linux, keep the `/proc/cpuinfo`
      model name. If both fail, omit the line.

      Finder and the gallery link the library because both
      build `about.c`. The installer does not. `make test-plat`
      keeps the DPMI label cases and checks a known identify
      result without graphics. Update `docs/ui/about.md`,
      `docs/DESIGN.md`, `docs/SPEC.md`, and
      `docs/specs/04-file-viewer-editor.md` where they name
      the coarse processor strings. `assets/help/about.md`
      already says the line describes the CPU when it can
      be identified.

      The boundary is `src/platform/cpuid_name.c`, and
      `plat_cpu_name` lives there, so the installer and the
      `FINDER.EXE` launcher do not link the library. `noarm.c`
      supplies the three ARM entry points the x86 sources still
      reference. The unsupported-OS `get_total_cpus` fallback
      returns 1 and does not print. `make test-plat` expects
      `Pentium II (Dixon)` from
      `tests/fixtures/pentium-ii-dixon.cpuid`, and
      `Intel Pentium II` when the brand string is present.
      Help also names the 80286, 80386, 80486, and Pentium or
      higher labels kept when the instruction is absent.

      Completed follow-up: on DOS, when the name has no MHz
      or GHz, the first About open busy-waits about 100 ms
      and appends ` @ N MHz` (nearest integer, 1 through
      9999) on that same line. A Pentium or later, including
      the DPMI label Pentium or higher, uses the time-stamp
      counter, so `Pentium II (Dixon)` can read
      `Pentium II (Dixon) @ 300 MHz` and `Pentium or higher`
      can read `Pentium or higher @ 90 MHz`. A 386 or 486
      has no time-stamp counter. Those two are timed with a
      NOP / DEC / taken-Jcc loop: 12 cycles on a 386 and 5
      on a 486, against `uclock`. `80386` can read
      `80386 @ 33 MHz` and `80486` can read
      `80486 @ 66 MHz`. An 80286 stays unchanged. A brand
      string that already contains a speed is unchanged.
      Linux is unchanged. `rdtsc.c` stays out of the vendor
      build; the time base is `uclock`, not `gettimeofday`.
      `plat_cpu_identify` and `plat_cpu_identify_file` stay
      name-only. `make test-plat` covers the speed scan, the
      megahertz math, the 386 and 486 cycle counts, and the
      suffix. Help names the DOS speed.

- [x] **Play MOD, S3M, and XM tracker modules.** These
      are tracker music files: ProTracker MOD, Scream
      Tracker 3 S3M, and FastTracker 2 XM. Double-click,
      File → Open, a desktop icon, a command-line path,
      and a module inside a zip open the existing sound
      window, not the editor. Match `.MOD`, `.S3M`, and
      `.XM` in any case, before the text load. A
      directory with that name stays a folder. Get Info
      and list view say "Sound". Use the existing
      `gfx/icons/sound.png` and `sound_16.png`. Do not
      add an icon and do not use the MIDI icon.

      Decode with IBXM from
      [micromod](https://github.com/martincameron/micromod).
      That repository's Micromod C player is MOD only.
      IBXM, in `ibxm-ac`, plays MOD, S3M, and XM. Vendor
      `ibxm.c`, `ibxm.h`, and `licence.txt` under
      `third_party/micromod`. Both players are
      BSD-3-Clause, copyright 2019 Martin Cameron. The
      terms are `licence.txt`. The C files do not repeat
      them. Keep that file verbatim. Do not relicense
      IBXM or Micromod as MIT, and do not change the MIT
      grant on Finder source. A binary has to carry the
      copyright, the three conditions, and the disclaimer.
      The release zip does not include `third_party/`, so
      put that notice in `LICENSE` with the other
      third-party notices. The About window shows
      `LICENSE`, which puts the notice inside
      `FINDER.EXE` and `finder-linux`. Name micromod in
      the README License section and point at
      `third_party/micromod/licence.txt`. Do not use
      Martin Cameron's name to endorse Finder.
      Leave out the Java, Javascript, and Pascal players,
      the SDL player, the pattern display, `xm2wav`, and
      the jars. Finder stays `-std=gnu11` and does not
      include `ibxm.h`. One boundary file calls
      `module_load`, `new_replay`, `replay_get_audio`,
      `replay_seek`, and `replay_calculate_duration`.
      Add one `SndFormat` in its own file and one row in
      `src/sound/formats.c`. List that file in
      `APP_SRCS`. `fs_is_sound_name` accepts the three
      extensions. The installer and the gallery do not
      link the player.

      `module_load` needs the whole file in one buffer.
      Read it through `plat_host_path` in binary mode.
      Refuse a file larger than 8 MB before allocating,
      with the not-enough-memory alert. A failed load
      alerts "This file is not a sound." and uses the
      library's message as the second line. Do not open
      an empty window. Render 16-bit stereo at 22050 Hz,
      inside the Sound Blaster 16 range, with
      interpolation off. Convert each `replay_get_audio`
      block into the existing PCM slices. Do not render
      the whole song first. The length is
      `replay_calculate_duration`. The slider seeks with
      `replay_seek`. Play once to that length, then show
      Stopped, the same as a WAV. Do not add a loop
      button. This is sample PCM, so it follows the PCM
      mixer slider. It does not open the OPL3 and it
      does not set the MIDI mixer flag.

      The window, focus pause, Copy/Move/Delete pause,
      and Search pause stay as they are. All three
      extensions fit in 8.3, so a zip temp keeps the
      extension. Impulse Tracker, and every other
      tracker format, stay out. `make test-audio`
      renders a few buffers of one file of each format,
      rejects a text file renamed to each extension, and
      does not need a sound card. Update
      `assets/help/sound.md` and the Open and Desktop
      help lines that list WAV, MP3, and MIDI. Run
      `make test-help`.

      Completed follow-up: use releasable platform blocks for tracker
      input and decoder buffers so large allocations return to DOS
      when another sound replaces the module or the window closes.
      `make test-audio-dos` checks that loading frees the input block
      and replacing or closing a module returns its sample pages.

- [x] **Show track metadata in the sound player.** Put the tracker or MP3
      title in PC8x8 above the position slider. Put the MP3 artist and
      album below it in PC6x8 with "by" and "from" prefixes. The window
      fits the rows present when another sound replaces the current one.
      Read MP3 text from ID3 tags and use the audio bytes for seek offsets.

      Completed follow-up: show MP3 Title, Artist, Album, Length, and
      Format in that order in the Get Info Sound group. Omit missing
      tags. Include MP3 files inside ZIP archives. Match the Sound
      group's bottom padding to General and fit the window to its rows.
      Show Title above Format for tracker modules.

      Completed follow-up: use Xing/Info frame counts for MP3 length
      in Sound and Get Info. Use the seek table when available.

## Build

- [x] **Compile the application as gnu11.** The switch is
      `CFLAGS` in the `Makefile`, from `-std=gnu89` to
      `-std=gnu11`. Host gcc and DJGPP gcc 12.2.0 both
      accept that flag, and MGRX is already built with
      it. The installer (`-DFINDER_INSTALL`) and the
      `make test-*` recipes that pass `$(CFLAGS)` follow
      the same variable. Leave the sources as they are.
      Do not add `//` comments, mixed declarations,
      `for (int ...)`, `stdbool.h`, or VLAs as part of
      the switch. Booleans stay `FINDER_TRUE` /
      `FINDER_FALSE` in `src/app/types.h`. DJGPP
      `<dos.h>` still defines `TRUE` / `FALSE`.

      A few recipes strip `-std=gnu89` out of `CFLAGS`
      and then pass `-std=gnu11`. Those filters name the
      old flag: `ZIP_C11_FLAGS`, `TIFF_CFLAGS`,
      `C11FLAGS`, and both `pic_tiff.o` rules. Point each
      `filter-out` at `-std=gnu11` when `CFLAGS` changes.
      gcc keeps the last `-std`. Those recipes already
      put `-std=gnu11` last. `make test-picture` passes
      `-std=gnu11` itself and does not use `CFLAGS`.

      The same dialect already covers the units that
      include a C11 header. `src/picture/picload.c`
      includes `third_party/stb/stb_image.h`.
      `src/picture/pic_tiff.c` includes `tiffio.h`. The
      vendored libtiff objects build into
      `build/*/libtiff.a`. `src/zip/zipio.c` and
      `third_party/zip/` build with
      `-std=gnu11 -DZIP_HAVE_SYMLINK=0`, and the zip
      recipe still passes `-include unistd.h`. Leave
      `third_party/zip/` unchanged. An application file
      still does not include `stb_image.h`, `tiffio.h`,
      or `zip.h`. Those recipes keep their include paths.
      MGRX stays on its own `-std=gnu11` (`CCOPT` in
      `scripts/build-mgrx-djgpp.sh` and
      `patches/mgrx-1.5.1-makedefs.env`).

      The flag is the whole change until a file refuses
      it. `__STDC_VERSION__` becomes `201112L`, and the
      DJGPP headers and the MGRX headers are parsed that
      way. C11 removes `gets`. The application reads with
      `fgets`. It also rejects an implicit function
      declaration. The build already passes
      `-Werror=implicit-function-declaration`. `inline`
      follows C99, which gnu11 keeps. The application
      sources do not use it. Build `make linux` and
      `make dos` (DJGPP gcc 12.2.0), then `make test-fs`,
      `make test-zip`, `make test-install`,
      `make test-editor`, `make test-picture`,
      `make test-damage`, `make test-plat`, and
      `make uitest`. `make test-kbd` needs the DJGPP
      tools and Flatpak DOSBox Staging. Fix a real error
      in the file that owns it. One file that cannot be
      gnu11 keeps the newest `-std` that file accepts.
      The rest of the application stays gnu11.

      Name the new dialect in `AGENTS.md`,
      `docs/DESIGN.md`, `docs/DECISIONS.md`,
      `docs/TOOLCHAIN.md`, and `docs/SPEC.md`. The
      comments at the top of `picload.c` and `pic_tiff.c`
      say the application stays gnu89. The application
      joins those files on gnu11. Open items that say the
      Finder sources stay gnu89 mean this application
      dialect. Their separate boundary files stay gnu11.

      `SOUND_C11` uses the same `filter-out` and now
      names `-std=gnu11`. `README.md` names GNU C11.
      The open FTP item says Finder stays `-std=gnu11`.
      Every application file accepted gnu11, so none
      kept an older `-std`. `make linux`, `make dos`
      (DJGPP gcc 12.2.0), `make test-fs`, `make test-zip`,
      `make test-install`, `make test-editor`,
      `make test-picture`, `make test-damage`,
      `make test-plat`, `make uitest`, and `make test-kbd`
      passed.

## Release

- [x] **GitHub Action that publishes that zip.** A workflow
      under `.github/workflows/` publishes the zip from
      `make release`. The runner is Ubuntu with the host
      packages in `README.md` (`build-essential`,
      `libx11-dev`, `wget`, `unzip`, and `libfl2` for the
      pinned DJGPP `ar`, plus `pkg-config`,
      `ca-certificates`, `tar`, `bzip2`, and `python3`).
      The job runs `make bootstrap-djgpp` and
      `make release`, then opens a GitHub Release for the
      tag `v` plus `FINDER_VERSION` and uploads that zip
      as the only asset. The release title is
      `FINDER_VERSION`. The workflow does not assemble a
      second file list. A ref that is not that tag fails
      before it publishes.

      Manual only for now. `.github/workflows/release.yml`
      starts from `workflow_dispatch`. Pushing a commit
      or a tag does not start it. Run it from the Actions
      tab with the ref set to that tag.
      `scripts/release.py --check-ref` reads
      `FINDER_VERSION` and rejects any other ref before
      packages are installed. A later run of the same tag
      replaces the zip. `--check-ref` matched the current
      version and rejected a branch, a mismatched tag, an
      empty ref, and an unreadable version. A temporary
      tree still packaged only the six root names, and a
      missing input left the earlier zip in place. The
      hosted workflow was not started.

- [x] **Zip the files a DOS machine needs.** `make release`
      builds `FINDER.EXE`, `FINDUI.EXE`, and `INSTALL.EXE` (`make dos`) and
      writes one zip. The name is `finder-` plus
      `FINDER_VERSION` from `src/app/types.h`
      (`finder-1.0.0.zip` today). It lands in `build/`, which
      is gitignored. The zip root holds these 8.3 names and
      nothing else:

      - `FINDER.EXE` (launcher)
      - `FINDUI.EXE` (UI)
      - `INSTALL.EXE`
      - `CWSDPMI.EXE` (the copy `make bootstrap-djgpp` puts
        in `bin/`)
      - `WELCOME.TXT` (`assets/WELCOME.TXT`)
      - `LICENSE` (the repository `LICENSE` file)

      Those six sit side by side in the zip root. Bare DOS loads
      `CWSDPMI.EXE` from beside `FINDER.EXE`. `INSTALL.EXE`
      copies `FINDER.EXE`, `FINDUI.EXE`, `CWSDPMI.EXE`, and `WELCOME.TXT`
      from that directory onto a hard disk. It leaves `LICENSE`
      in the release directory. Leave out
      `finder-linux`, `install-linux`, `UITEST.EXE`, the
      source tree, MGRX, DJGPP, `dosroot/`, `FINDER.INI`,
      and `DESKTOP`. The last two are created on the machine
      that runs Finder. A missing binary stops the zip.
      `make clean` removes the release zips from `build/`.

      Implemented with Python standard-library ZIP support. Packaging checks
      all six inputs and atomically replaces the archive after writing.
      `make release` and `make test-help` passed. Verified exact root entries,
      source bytes and CRCs, version naming, missing inputs, invalid versions,
      preservation on failure, excluded extras, and clean in an isolated tree.

      Follow-up: `make release` also writes `build/FINDER.ZIP` for FreeDOS,
      with `APPINFO/FINDER.LSM`, the runtime under `PROGS/FINDER`, the license
      under `DOC/FINDER`, and tracked source in `SOURCE/FINDER/SOURCE.ZIP`.
      The manual workflow uploads both archives when it creates or updates a
      release. `make clean` removes both. Verified the two payloads, DOS names,
      the release version in the LSM, failure preservation, and both publishing
      paths with a local GitHub CLI stub. `make test-help` passed.

      The welcome text also ships as `DOC/FINDER/README.TXT` in the FreeDOS
      package. The welcome text and LSM point to Finder's built-in F1 help.
      Verified both ZIPs and ran `make test-help`.
