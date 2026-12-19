# Hosted applications

Finder is one program. `FINDER.EXE` starts `FINDUI.EXE`, and `bin/finder-linux` is that same UI. The shell starts every window in this list. Do not build a second executable for one of them unless a later task asks for that.

[DESIGN.md](DESIGN.md) owns product behavior. This file owns the boundary between the shell and each window. The proposed source tree and the PR plan in DESIGN.md still name the older directories (`src/app/`, `src/editor/`, `src/picture/`, `src/sound/`, `src/cd/`, `src/calc/`, `src/search/`, `src/mixer/`, `src/settings/`, and `src/help/`). Follow the paths here.

## What each part owns

Desktop and folder windows stay in `src/shell/` with the rest of the shell. The other windows are directories under `src/apps/`.

| Part | Window and commands | Menu bar while it is front |
| --- | --- | --- |
| Shell | Desktop, folder windows, file commands, drag and drop, connections, Get Info, About, prefs. `src/shell/` | Finder bar, including remote folders. `src/shell/finder_menu.c` |
| Text editor | `src/apps/editor/`. DOS loads `APPS/EDITOR.APP/MAIN.APP`. Linux links the provider. Finder keeps document and save services and preference migration. | Bundle callbacks in `src/apps/editor/menu.c` |
| Viewer | Read-only file inspection in `src/apps/viewer/`. File > View file or F3 bypasses file associations and program launch. DOS loads `APPS/VIEWER.APP/MAIN.APP` on demand. Linux links the same provider. The bundle registers its menus and document callbacks when it initializes. Viewer supports Applications, pins and Open With for any file without claiming default extensions. Viewer supplies mode, wrap and top byte offset for saved local documents. | Bundle callbacks in `src/apps/viewer/menu.c` |
| Kyushiki | WRP client in `src/apps/kyushiki/`. One window. DOS loads `APPS/KYUSHIKI.APP/MAIN.APP`. Linux links the provider. Settings stay in `APPDATA/KYUSHIKI.APP/SETTINGS.INI`. No file associations and no session restore. | Bundle callbacks in `src/apps/kyushiki/menu.c` |
| Picture viewer | `src/apps/picture/`. DOS loads `APPS/PICTURE.APP/MAIN.APP` for picture windows. Linux links the provider. The host keeps Get Info and the shared decoder services. | Bundle callbacks in `src/apps/picture/menu.c` |
| Sound player | `src/apps/sound/` except the shared volume model | Bundle callbacks in `src/apps/sound/menu.c` |
| CD player | `src/apps/cd/` | Bundle callbacks in `src/apps/cd/menu.c` |
| Calculator | `src/apps/calc/`. DOS loads `APPS/CALC.APP/MAIN.APP` on demand. | App-local Edit commands use the public SDK. |
| Search | Window in `src/apps/search/`. The walk stays `src/fs/search.c` | Finder bar |
| Mixer | `src/apps/mixer/`. DOS loads `APPS/MIXER.APP/MAIN.APP` on demand. Linux keeps the linked provider. Levels stay in the host. | Finder bar |
| Settings | `src/apps/settings/`. `FINDER.INI` stays `src/shell/prefs.c` | Finder bar |
| Help | `src/apps/help/` | Finder bar |

Get Info stays `src/shell/info.c`. It is a shared inspector, not its own bar. About stays in the shell.

Search, Settings, the mixer, Help, About, and Get Info do not replace the menu bar.

## SDK apps

Finder discovers installed app directories in the sibling APPS folder.
Each directory contains MANIFEST.INI and MAIN.APP. The Calculator pilot
uses the public header in `sdk/finder_app.h`, with a linked provider for
Linux. Viewer, Picture Viewer, Text Editor, Sound Mixer, Sound Player, CD
Player, and Kyushiki also load as DOS bundles. Several picture windows share the loaded
provider, and its slideshow uses scheduled work. Finder owns menus,
work scheduling, deferred release, shared document services, Get Info,
decoder loading, shared audio levels, and the audio and disc backends.
Kyushiki acquires the shared STB decoder on its first GIF, PNG, or JPEG
slice and releases its reference when the window closes. It displays the
decoded raster directly. It keeps the previous view until a replacement decodes
successfully, then frees the previous view.
See [the app implementation plan](ON-DEMAND-APPS.md).

Every DOS bundle exports `finder_app_v1`. The built-in Viewer, Picture
Viewer, Text Editor, Sound Player, and CD Player select Finder's
versioned internal imports with `NativeABI=1` in their manifests.
Their existing MGRX windows and menus still live in their bundles. Apps
built with the public SDK use the host table and can register an owned
window's Help topic and local document session state.

## App memory

About and the memory meter use the same app totals. They include the
loaded DOS app image, records for its open windows and menus, and live
allocations attributed to the app. Finder assigns the same kind of
runtime handle to linked providers, DOS bundles, and resident apps.
SDK imports take the handle from the active callback. Legacy providers
retain their assigned handle for direct window and menu callbacks.
Resident windows register their handle with the host at creation.
Reallocation preserves an existing owner, and freeing a block removes
its charge even when a different caller frees it.

Charge private codec work and decoded data to the app that starts the
decode. Shared codec allocator calls use a temporary owner scope. Keep
the reference-counted decoder images, document services, and other
shared host resources in Finder and shared. The enclosing process
allocation counts these resources once. A service that gives an app
ownership of a byte block can transfer the charge with
`plat_mem_block_set_owner`. Returning a block to shared uses
`PLAT_MEM_SHARED`. The process total can remain steady while the app
totals change as the allocator reuses its reserved heap.

## Shared code

Shared chrome and widgets stay in `src/ui/`. A control used in more than one window comes from that toolkit. Window layout, data, and actions stay with the window that uses them.

`src/host/menuutil.c` builds the shared DF menu, the Window menu, and the Help menu. `src/host/menubar.c` chooses the bar and always builds DF in slot zero before the app adds its menus. `src/shell/menu_state.c` enables file, edit, view, and Special rows on the Finder bar and asks each replacing bar for its own check marks.

Shared command IDs stay in `src/shell/menus.h`. Bundle-specific actions use IDs scoped to the active app.

The gallery and the installer do not link these applications or `src/host/`. `INSTALL_SRCS` and `UITEST_SRCS` do not gain them.

`tests/calc_test.c` compiles the menu sources as one translation unit, together with `src/apps/calc/calc.c` and `src/shell/desktop.c`. A `static` name in those files must stay unique across that whole set.

## How a window is reached

Opening a path from the shell calls `editor_open_path` in `src/host/open.c`. That function launches an app bundle, opens a folder or browsable ZIP, plays an audio CD track, and runs a local DOS program. Other files follow the saved association, then the factory application, then a single claimant. `editor_open_text` forces the text editor and skips program launch and associations. The editor itself only opens text, through `editor_open_file`.

An application includes another application only through that application's public header. The editor does not include `apps/picture/` or `apps/sound/`. The picture viewer does not include the editor to open a file. New code that opens a path calls `editor_open_path`.

The shell launches Calculator and the Sound Mixer through `app_launch_id`. Resident windows still expose entries such as `app_search`. A player may call another player's public pause and front-window queries. Do not reach into another window's static state.

Finder runs registered idle callbacks in the main loop, modal dialogs, and
the screensaver loop alongside scheduled app work. Sound Player uses
the idle callback for focus policy. Audio pumping, CD track changes,
and slideshow timing stay with the scheduled app callbacks. Picture
Viewer registers a frame callback for indexed palette updates and
reports screensaver inhibition while a slideshow is active.

## Menu routing

`menus_apply_front` selects the bar from the active window’s registered
menu owner. It uses the Finder bar when a window has no app menu or
requests it through `window_use_finder_menu`. Sound Mixer uses that SDK
call. The choice of title remains a separate manifest setting.

A change of menu owner closes the open menu, clears the submenu, rebuilds
the bar, and invalidates the menu strip. When focus stays on the same
owner, its callbacks update labels, enablement, and check marks. Picture
Viewer updates its fullscreen row through this path. When a bundle’s
displayed window closes, Finder discards any rows borrowed from that
bundle before it can unload.

F1 opens Help and Alt+F7 opens Search before app shortcuts are considered.
Ctrl+Z and Ctrl+Y prioritize a focused text field. The active bundle or
Finder bar supplies the remaining shortcuts.

1. Window-menu rows raise the selected window.
2. A focused text field takes Cut, Copy, Paste, Clear, undo, redo, and Select All.
3. DF launches go through the catalog. The active bundle handles its own
   commands, including CD drive and track rows and the editor’s Word Wrap.
4. Connection commands go to the connection controller. Finder handles
   New text file, Close, and the remaining core commands.

## Adding a window that replaces the bar

Add the window under `src/apps/<name>/`, with its menu in that directory. Hosted apps use the SDK menu registration or, for existing bundled providers with private windows, register callbacks for bound windows.

Leave the public resident command names (`editor_open_path` and the rest) in place. Callers and tests use them.

Search, Settings, Help, About, and Get Info keep the Finder bar.

## Context Help for apps

Calculator and Sound Mixer select their Help topics through
`window_set_help_topic`. Finder resolves the topic filename and opens
it through the existing context Help route. Apps using the SDK can
select any topic shipped in Finder's Help archive.

## Hosted window close and shutdown

The host runs SDK close confirmation and then confirmation for bound
windows with registered close callbacks. Quit, DOS Command Shell, Reboot,
and Shut Down run both checks before saving the session. A veto keeps
the windows open.

SDK-created and bundle-bound windows share the host’s window registry,
dialog routing, and deferred close queue. Bundle-bound windows register
disposal through `app_module_set_bound_close`. Text Editor also registers
confirmation for unsaved documents. An ordinary close confirms before
the toolkit destroys the window. Approved shutdown destroys hosted
windows after the session snapshot and disposes their models while their
app images and window data are still available. The host then delivers
any deferred close notification and releases each app after its last
window closes. Finder commits dirty shared mixer levels on quit and
before platform shutdown, including DOS handoff.
