# Finder application host audit

This report records the current integration of bundled apps and a proposed
checklist for reviewing the refactor in separate changes. The findings come
from source inspection. The step 1 notes record the DOS reproduction and the
change to the active-window owner lookup.

Finder discovers DOS bundles through their manifests and loads their
`MAIN.APP` images on demand. Calculator uses the public SDK to register app
menus. Text Editor, Picture Viewer, Sound Player, CD Player, and Viewer load
their window implementations from bundles while Finder originally linked their
menu code and routed many of their operations explicitly. The step 2 notes
record the completed move to bundle-owned menus. Sound Mixer uses
the Finder bar through a separate host exception.

## Findings

| ID | Area | What Finder currently knows |
| --- | --- | --- |
| F1 | DOS loader and native services | Every DOS bundle loads through `_finder_app_v1`. The loader chooses the public or versioned native import set from the manifest. Existing bound windows still use internal Finder services. Linux development builds link their providers. [Loader](../src/host/app_module.c) |
| F2 | Window ownership | SDK-created and bundle-bound windows now share one registry. The host uses the same IDs and bookkeeping for dialogs, close notifications, memory reporting, and unload. [Window bookkeeping](../src/host/app_module.c#L71) |
| F3 | Menu title | The five manifests request `MenuBarLabel=App`. The original label lookup went through `front_window()`, which only consults `g_slots`. DOS reproduced the resulting title failures for Picture Viewer and Viewer with `menutitle=1`. Step 1 gives the label lookup access to both sets of windows. [Common owner lookup](../src/host/app_module.c#L369) · [Label lookup](../src/host/app_module.c#L2352) |
| F4 | Menus and commands | Resolved in step 2. Finder selects the menu from the active window’s registration. The five app menu implementations ship in their bundles. The host registry and app-specific modes are gone. [Menu routing](../src/host/menubar.c) · [Shared command IDs](../src/shell/menus.h) · [DOS source list](../Makefile#L364) |
| F5 | Mixer menu policy | Resolved in step 2. Mixer requests the Finder bar through SDK ABI 1.1. The manifest’s `MenuBarLabel` still controls the title. [SDK host API](../sdk/finder_app.h) |
| F6 | Close and shutdown | The host confirms and disposes hosted windows and releases their images before the UI and platform shut down. Finder continues to save shared mixer levels. [Quit handling](../src/shell/app.c) · [Main shutdown](../src/shell/main.c#L351) |
| F7 | Event loop | The host calls registered frame, idle, and screensaver hooks. Picture Viewer owns palette synchronization and slideshow inhibition. Sound Player owns its focus policy. [Frame preparation](../src/shell/app.c#L88) · [Screensaver check](../src/shell/main.c#L305) |
| F8 | File associations and open routing | Explicit launches use Finder’s common document route, including remote snapshots. The catalog supplies linked providers on Linux. Finder retains its factory association policy and explicit View and Edit commands. [Associations](../src/host/assoc.c) · [Open routing](../src/host/open.c) |
| F9 | Open documents after rename or move | File operations notify the host, which calls the registered owner of each open document window. Editor, Picture Viewer, and Viewer update their paths and titles. [File commands](../src/shell/file_commands.c) · [Host callbacks](../src/host/app_module.c) |
| F10 | Session restore | Finder stores each window’s bundle ID and placement. Providers supply and validate their document state through the bound-window callbacks. The session reader translates legacy D, P and V records. [Session capture and restore](../src/shell/session.c) |
| F11 | Context Help | SDK ABI 1.1 lets an app associate an owned window with a topic from Finder’s Help archive. Calculator and Mixer register their own topics. Mixer starts its shared levels session through the host service. [SDK host API](../sdk/finder_app.h) |
| F12 | Dedicated launch commands | Finder removed the unused Calculator, Mixer, and CD Player command IDs and dispatch cases. Pins and Applications use the catalog. [Finder command dispatch](../src/shell/finder_menu.c) |

The [on-demand app design](ON-DEMAND-APPS.md) describes the common DOS entry
point and the services available to bound windows. Apps built from the
[public SDK](../sdk/README.md) install through the same catalog and can
register a menu, context Help, and local document session state.

Finder owns discovery, loading and unloading, window management, shared menus,
document access, association preferences, session storage, and platform
services. Factory pins, installer and release bundle inventories, Linux
development providers, media metadata, and shared audio settings are expected
host or distribution responsibilities. The refactor should evaluate specific
calls into app behavior separately from those responsibilities.

## Refactor checklist

Review each step before implementation. Keep the existing app behavior and
bundle IDs as the baseline. Calculator and an independent SDK app provide
comparisons for public API compatibility.

### 1. Identify the owner of the active window (F2, F3)

- [x] Reproduce the menu title issue with `menutitle=1` and capture the expected titles.
- [x] Use a common owner query for both window registration paths. Keep menu selection behavior as it is during this step.
- [x] Verify desktop and folder focus, all bundled app titles, a modal confirmation, focus changes, and a reused window slot. Check memory ownership and deferred unload after the last window closes.

The pre-fix `make test-picture-app-dos` run failed three title assertions
for Picture Viewer and Viewer. After the fix, the DOS tests confirmed the
manifest titles for those apps, Text Editor, Sound Player, and CD-Player.
Calculator, the independent SDK fixture, and Sound Mixer also passed their
title checks. The Picture Viewer test covers a confirmation overlay, focus
changes, slot reuse, and release of the final window's app and decoder pages.
The host memory test covers Viewer's title on Linux and DOS.

The Linux and DOS builds and the full C formatting check passed. The
`finder ui sdk calculator memory editor picture viewer sound cd mixer documents help`
test group run reached all selected targets. Its CD app test initially
failed to compile because the test needed `<string.h>`. Both CD tests
passed on the `make test-group GROUP=cd` rerun. `make test-report`
recorded 15 successful DOS modes across the two runs under
`build/test-reports/1797145489061860581/`. The title checks verify the text
sent to the menu bar. For a visual check, set `menutitle=1` in
`FINDER.INI`, start `FINDER.EXE`, and switch between an app and a Finder
folder. The title after **DF** should follow the active window.

### 2. Move menu definitions and dispatch into the bundles (F4, F5)

- [x] List the menu features each app needs and compare them with the current SDK.
- [x] Add an ABI-compatible SDK service so an app can request the Finder bar. Mixer uses it.
- [x] Migrate all five menus and remove their resident registrations and command routes.
- [x] Verify menu contents, commands, shortcuts, focus switching, and fallback to Finder's bar after close. Check Calculator and the ABI 1.0 SDK fixture against the revised host.

| App | Menu behavior to preserve |
| --- | --- |
| Viewer | File, Edit and Options menus, separators, plain-key browsing and view shortcuts, selection-dependent Copy, view check marks, and Text Wrap enabled only in Text view. |
| Text Editor | File and Edit menus, separators, Save and editing states, checked Word Wrap, and shortcuts that respect the focused find or replace field. |
| Picture Viewer | Windowed and fullscreen menu variants, zoom states, slideshow submenu and intervals, and image commands on the active picture. |
| Sound Player | Live Play/Pause label and shortcut, playback state, and checked background playback preference. |
| CD Player | Drive submenu and track list populated from the selected disc, current track check mark, and live playback labels and command states. |
| Sound Mixer | The Finder bar and Finder title while the Mixer window is active. |

Finder inserts DF as the first menu for every bar before calling an app
menu builder. All app-supplied bars also keep the shared Window and Help
menus and the global Help, Search, Close, and Quit routing. The public SDK
accepts copied menu rows with Control shortcuts and an initial enabled
state. The five bundled providers use private callbacks for the full
behavior in the table.

- [x] Viewer registers its menus from `APPS/VIEWER.APP/MAIN.APP`. Finder
  no longer has a Viewer menu mode or Viewer-specific menu dispatch.
  The bundle uses callbacks for its existing private window interface.
  Viewer's file and session routing keep their existing interfaces.
  Use the rebuilt Viewer bundle with the matching
  Finder DOS executable.
- [x] Verify the Viewer migration with the Linux and DOS builds, formatting
  check, and `make test-group GROUP='finder viewer ui sdk mixer'`. The
  tests cover shortcuts and commands, checked and disabled rows, focus
  changes, final-close unload, and return to Finder menu routing. The
  independent SDK fixture and Calculator also pass.

- [x] Make Finder prepend DF for every bar, including apps still using
  the resident menu registry. App menu builders append their own menus
  after DF. Finder also refreshes DF when it opens, so the Applications
  submenu uses the current catalog.
- [x] Move the Sound Player menus to `APPS/SOUND.APP/MAIN.APP`. Its bundle
  owns the live Play/Pause label, background-playback check mark and
  app-local command routing. Use the rebuilt Sound Player bundle with the
  matching Finder executable.
- [x] Verify DF and the Sound Player migration. `make linux dos -j4`, the
  full C formatting check, and `make test-calc` passed. The affected
  `finder ui editor picture cd sound mixer calculator sdk viewer` groups
  ran on Linux and DOS. Six DOS app targets skipped after a missing host
  include, then passed on rerun after the include was fixed.
  `make test-report` recorded 12 passing DOS modes in
  `build/test-reports/1797147221922632832/`. The native Sound Player test
  covers DF placement, shortcuts, live menu state, the preference toggle,
  returning to Finder after close, and memory release.
- [x] Move Text Editor, Picture Viewer, and CD Player to bundle-owned
  menus. The editor owns Word Wrap. Picture Viewer updates its fullscreen
  label and slideshow controls through its menu callbacks. CD Player owns
  the drive and track lists. Finder clears those borrowed rows before the
  bundle can unload.
- [x] Remove `HostApp` and the static menu registry. Verify the DOS link
  excludes all five app menu objects and the corresponding bundles include
  them. The updated Sound Mixer uses SDK ABI 1.1 to request the Finder bar.
  Deploy the rebuilt bundles with the matching Finder executable.
- [x] Run `make linux dos app-sdk -j4`, `make check-test-tools`, and the
  full C formatting check. The final
  `make test-group GROUP='finder ui editor picture cd sound mixer calculator sdk viewer documents'`
  and `make test-report` passed. The report in
  `build/test-reports/1797147954449433310/` records 12 DOS modes and zero
  failures. The initial SDK run exposed a test fixture that used the
  newly supported minor as its future version. The fixture now targets
  one above the host minor and passes alongside the ABI 1.0 fixture.

### 3. Route lifecycle and event handling through the host (F2, F6, F7)

- [x] Inventory the existing close, shutdown, display, focus, and idle hooks. Identify the remaining palette and screensaver gaps.
- [x] Move the remaining apps to host-managed teardown. Route palette synchronization, Sound Player focus handling, and slideshow screensaver inhibition through generic host capabilities.
- [x] Verify final window cleanup, display changes, foreground and background playback, and shared device and mixer settings. Editor’s close and shutdown checks are recorded below.
- [x] Consolidate window registration. Verify callback lifetime, modal routing, and app memory release on DOS.

#### Editor close and shutdown

- [x] Reproduce the gap. A native DOS Editor test showed that
  `app_module_shutdown()` left a restored Editor window and its DXE alive.
- [x] Route Editor confirmation and disposal through the host.
  `app_module_set_bound_close` registers separate callbacks before the
  app binds its windows. The host can run confirmation for a single close
  or a quit preflight. It keeps the document available through session
  save and disposes it when shutdown destroys the window. Deferred close
  notifications and DXE unload continue at the host checkpoint.
- [x] Verify Editor’s cancel, Save on Close, approved Quit, cancelled DOS
  Shell handoff, session restore, and final memory release. The Linux and
  DOS builds, formatting check, and affected groups passed. The native
  Editor target passed again with the added Save on Close case.
  `make test-report` recorded 16 passing DOS modes, including both Editor
  runs, under `build/test-reports/1797149240063273412/`.

| Area | Remaining migrations completed in step 3 |
| --- | --- |
| Shutdown | Viewer, Picture Viewer, Sound Player, and CD Player register disposal callbacks. Quit and DOS handoff shut them down through the app host. Finder retains the shared mixer level save. |
| Display and palette | Picture Viewer still receives display rebuild events. Its registered frame callback runs before Finder paints and updates the indexed palette of the front picture. |
| Focus and idle | Sound Player registers its focus policy at the host’s normal, modal, and screensaver idle checkpoints. Playback and disc track advancement stay on the app scheduler. |
| Screensaver | Picture Viewer registers an inhibition query. Stopping a slideshow or closing its window releases the inhibition. |
| Window ownership | The two creation paths share one owned-window record and deferred close queue. Closing a window detaches its entry, drops any pending dialog and borrowed menu rows, and reuses the record for deferred notification. |

The Linux and DOS builds, formatting check, and affected test targets passed.
The first group run exposed a missing declaration in the new native Picture
Viewer test. After adding its provider header, the rerun verified display
rebind, screensaver inhibition and release, and simultaneous Viewer and
Picture Viewer shutdown. The native Sound Player and CD Player tests also
verified media resource release during host shutdown. `make test-report`
recorded 15 passing DOS modes under
`build/test-reports/1797149992565405477/`.

### 4. Generalize document routing and session state (F8, F9, F10)

- [x] Consolidate explicit document opening through Finder’s common route. Keep the explicit View and Edit commands and Finder’s association policy.
- [x] Notify open document owners after successful local rename and move. Verify that paths and titles update and Trash behavior stays intact.
- [x] Store app-supplied state with the bundle identity and window placement. Preserve restore behavior for legacy Editor, Picture Viewer, and Viewer records.
- [x] Test local, ZIP, and applicable remote documents, missing bundles and recovery, failed or skipped restores, and restore through the original app after an association change.

#### Explicit Viewer and remote document opening

- [x] Route Viewer launches from F3, Open With, and the existing Viewer
  bridge through Finder’s common document opener. Keep the explicit edit
  and association policies.
- [x] Prepare remote snapshots through the connection document service.
  Keep the listing size for F3 transfer progress and use the same path
  preparation for Viewer’s remote Next and Previous commands.
- [x] Recheck the selected bundle on disk before starting the download.
  Preserve linked provider fallbacks on Linux.
- [x] Verify cancellation, stale catalog entries, successful snapshot
  handoff, and cleanup. The DOS test injects a transfer and opens the
  real Viewer bundle. The Linux app test covers the shared path helper
  with a stub FTP session. Linux and DOS builds, formatting,
  `make check-test-tools`, and the final
  `make test-group GROUP='finder documents viewer editor picture sound session'`
  passed. `make test-report` recorded eight passing modes in
  `build/test-reports/1797161847545397026/`.

#### Rename, move, and session restore

- [x] Notify document owners after successful local Rename and completed
  Move operations. Preserve Delete and Put Away behavior. Editor updates
  its save source and title, Picture Viewer updates its picture path and
  title, and Viewer updates the path used by its title and file commands.
- [x] Store the app’s bundle ID, document path, app-supplied state and
  window placement in generic hosted-window records. Keep compatibility
  with legacy Editor, Picture Viewer, and Viewer records. Skip a missing
  bundle and restore it after the bundle is put back. Restore the original
  app even when the file’s default association has changed.
- [x] Verify Linux and DOS builds, formatting, Help, and the affected
  `finder documents editor picture viewer sound session launcher filesystem zip installer network`
  groups. The final session test also reads a legacy Viewer record.
  `make test-report` recorded 28 passing DOS modes, including the local FTP
  and FTPS fixtures and both ZIP filename modes, in
  `build/test-reports/1797162719138542183/`.

### 5. Finish SDK and host cleanup (F1, F11, F12)

- [x] Provide a way to associate context Help with an app window. Preserve the existing Help routes while removing bundle ID checks from generic window creation.
- [x] Move each remaining private provider to the standard DOS entry point once the needed host services are available. Review import lists, bridges, and app-specific branches for removal after each migration.
- [x] Verify and remove unused launch commands. Check that the normal discovery, pin, and bundle launch paths still work.
- [x] Review the final DOS link. App-specific menu and window implementations should come from the bundles. Confirm an independent SDK app can use the completed integration features without a change to Finder.

#### Context Help and catalog launches

- SDK ABI 1.1 lets an app associate a topic from Finder’s Help archive
  with a window it owns. Calculator and Mixer register their F1 topics.
  Mixer also starts its shared levels session through the SDK. Generic SDK
  window creation no longer checks those bundle IDs.
- Removed the unused Calculator, Mixer, and CD Player launch commands.
  Native tests exercised catalog discovery, pins, and bundle launches, as
  well as F1 routing and focus restoration for Calculator and Mixer.
- `make linux dos app-sdk`, `make check-test-tools`, the full C formatting
  check, and `make test-group GROUP='finder sdk calculator mixer help ui editor viewer picture sound cd'`
  passed. The Calculator example built and packaged from the exported SDK
  outside the checkout and passed the native Calculator suite. `make test-report`
  recorded 14 passing DOS modes in `build/test-reports/1797163727632501861/`.

#### Common DOS entry and standalone SDK

- Viewer, Text Editor, Picture Viewer, Sound Player, and CD Player now
  export `_finder_app_v1`. Their manifests select a shared, versioned
  set of internal imports for their existing windows and media services.
  The DOS loader validates one descriptor and has no bundle ID branches.
- Removed the five app-specific import lists, the Viewer callback table,
  and bridge calls superseded by bundle-owned menus and document
  callbacks. The remaining typed bridges access the callbacks registered
  by loaded apps. Finder continues to build DF for all windows.
- ABI 1.1 adds per-window local document session registration. The
  standalone SDK test builds from the export and exercises its own menu,
  F1 Help, rename notification, state validation, and session restoration
  through the original bundle.
- The DOS link excludes the app window and menu objects from
  `FINDUI.EXE`. All seven bundle images export exactly `_finder_app_v1`.
  The Viewer suite also loaded the native bundle under a different ID.
- `make linux dos app-sdk`, `make check-test-tools`, `make test-help test-help-ui`,
  the full C formatting check, and
  `make test-group GROUP='finder sdk calculator mixer help ui editor viewer picture sound cd documents session memory'`
  passed. The standalone fixture and Calculator packaged outside the
  checkout. The native SDK rerun used the externally built Calculator and
  a separately built ABI 1.0 bundle. `make test-report` recorded 16 passing
  DOS modes in `build/test-reports/1797165180699586419/`.
- The `v1.1.0` release tag shipped ABI 1.0. After consolidating its
  post-tag SDK additions into ABI 1.1, the affected groups passed again.
  The ABI 1.0 test image matched a build against the tagged SDK.
  `make test-report` recorded 14 passing DOS modes in
  `build/test-reports/1797165548655571275/`.
- Replace the five migrated DOS bundles with the matching Finder build
  when upgrading. Their existing MGRX window callbacks and some media
  services use the internal native ABI. Public SDK apps use the versioned
  host table.

## Verification for implementation

- [x] Use `make test-list` to select the affected groups for each change. Include callers affected by shared menu, ownership, or lifecycle changes.
- [x] Run applicable Linux and DOS builds and affected groups. Use native DOS bundle tests for discovery without loading, launch, missing bundle recovery, and last-window memory release. Relevant groups include `sdk`, `calculator`, `memory`, `ui`, `editor`, `viewer`, `picture`, `sound`, `cd`, `mixer`, `documents`, `session`, and `help`.
- [x] Apply the [UI agent contract](UI-AGENT-CONTRACT.md) to menu changes. Run Finder-driving MCP workflows only when requested. Record coverage gaps and reproducible manual checks.
- [x] Update [APPS.md](APPS.md), [ON-DEMAND-APPS.md](ON-DEMAND-APPS.md), and the SDK documentation as the interfaces change. Update Help when changes affect how users operate Finder or an app.
- [x] Record commands, outcomes, and remaining gaps before marking a step complete. After DOS checks, review guest results with `make test-report`.
