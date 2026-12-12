# Hosted applications

Finder is one program. `FINDER.EXE` starts `FINDUI.EXE`, and `bin/finder-linux` is that same UI. The shell starts every window in this list. Do not build a second executable for one of them unless a later task asks for that.

[DESIGN.md](DESIGN.md) owns product behavior. This file owns the boundary between the shell and each window. The proposed source tree and the PR plan in DESIGN.md still name the older directories (`src/app/`, `src/editor/`, `src/picture/`, `src/sound/`, `src/cd/`, `src/calc/`, `src/search/`, `src/mixer/`, `src/settings/`, and `src/help/`). Follow the paths here.

## What each part owns

Desktop and folder windows stay in `src/shell/` with the rest of the shell. The other windows are directories under `src/apps/`.

| Part | Window and commands | Menu bar while it is front |
| --- | --- | --- |
| Shell | Desktop, folder windows, file commands, drag and drop, connections, Get Info, About, prefs. `src/shell/` | Finder bar, mode 0. A remote folder is mode 6 and keeps this bar. `src/shell/finder_menu.c` |
| Text editor | `src/apps/editor/`. DOS loads `APPS/EDITOR.APP/MAIN.APP`. Linux links the provider. Finder keeps the menu bar, document and save services, and preference migration. | Mode 1. `src/apps/editor/menu.c` |
| Picture viewer | `src/apps/picture/`. DOS loads `APPS/PICTURE.APP/MAIN.APP` for picture windows. Linux links the provider. The host keeps Get Info, the shared decoder services, and the menu bar. | Mode 2, or mode 7 while fullscreen. `src/apps/picture/menu.c` |
| Sound player | `src/apps/sound/` except the shared volume model | Mode 4. `src/apps/sound/menu.c` |
| CD player | `src/apps/cd/` | Mode 5. `src/apps/cd/menu.c` |
| Calculator | `src/apps/calc/`. DOS loads `APPS/CALC.APP/MAIN.APP` on demand. | Mode 3. App-local Edit commands use the public SDK. |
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
Linux. Picture Viewer, Text Editor, Sound Mixer, Sound Player, and CD
Player also load as DOS bundles. Several picture windows share the loaded
provider, and its slideshow uses scheduled work. Finder owns menus,
work scheduling, deferred release, shared document services, Get Info,
decoder loading, shared audio levels, and the audio and disc backends.
See [the app implementation plan](ON-DEMAND-APPS.md).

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

`src/host/menuutil.c` builds the shared DF menu, the Window menu, and the Help menu. `src/host/menubar.c` chooses the bar. `src/host/host.h` is the `HostApp` row. `src/shell/menu_state.c` enables file, edit, view, and Special rows on the Finder bar and asks each replacing bar for its own check marks.

Command ids stay one enum in `src/shell/menus.h`. Mode numbers stay 0 finder, 1 editor, 2 picture, 3 calculator, 4 sound, 5 CD, 6 remote folder, 7 picture fullscreen.

The gallery and the installer do not link these applications or `src/host/`. `INSTALL_SRCS` and `UITEST_SRCS` do not gain them.

`tests/calc_test.c` compiles the menu sources as one translation unit, together with `src/apps/calc/calc.c` and `src/shell/desktop.c`. A `static` name in those files must stay unique across that whole set.

## How a window is reached

Opening a path from the shell calls `editor_open_path` in `src/host/open.c`. That function launches an app bundle, opens a folder or browsable ZIP, plays an audio CD track, and runs a local DOS program. Other files follow the saved association, then the factory application, then a single claimant. `editor_open_text` forces the text editor and skips program launch and associations. The editor itself only opens text, through `editor_open_file`.

An application includes another application only through that application's public header. The editor does not include `apps/picture/` or `apps/sound/`. The picture viewer does not include the editor to open a file. New code that opens a path calls `editor_open_path`.

The shell launches Calculator and the Sound Mixer through `app_launch_id`. Resident windows still expose entries such as `app_search`. A player may call another player's public pause and front-window queries. Do not reach into another window's static state.

Idle ticks stay separate. The screensaver path calls `app_players_tick` (the file player and the CD player). The normal loop runs scheduled SDK work, including the picture slideshow, and `app_settings_tick`. The file player and the CD player keep their own tick.

## Menu routing

`menus_apply_front` checks the SDK window owner first, then the resident editor, picture, sound, and CD providers. The first active provider owns the bar. Otherwise the Finder bar is used. Picture windows are not SDK menu owners, so a picture in front keeps the resident picture bar.

A mode change closes the open menu, clears the submenu, rebuilds that bar, and invalidates the menu strip. The same mode only syncs labels and enablement. Picture fullscreen (7) and the windowed picture (2) are the same application and still rebuild, because the Image menu label changes.

Shortcuts, before the front application's own shortcut: F1 is Help, Alt+F7 is Search, and Ctrl+Z or Ctrl+Y while a text field is focused is undo or redo. Otherwise the front `HostApp` shortcut runs. The Finder shortcut is the fallback.

Commands, in this order:

1. CD drive and track ids run even when the CD window is not front. Other CD commands run only when it is front.
2. A Window-menu slot raises that window.
3. A focused text field takes Cut, Copy, Paste, Clear, undo, redo, and Select All.
4. The front SDK window takes its local commands. DF app launch commands go through the catalog.
5. A connection command runs when that window handles it.
6. The editor takes Save, Save As, Revert, Cut, Copy, Paste, undo, redo, Find, and Replace when a document is front.
7. The picture viewer takes its commands when a picture is front.
8. The sound player takes its commands when its window is front.
9. The shell runs what is left, including New text file, Word Wrap, Close, and the file commands.

New text file and Word Wrap stay on the shell handler so they run once when the editor is front. Find runs in the editor, shows the Search row, and focuses the Search field. While Replace is open, Find hides that row and leaves Search. Replace shows Search and Replace and focuses the Replace field. Choosing Replace again closes that bar. Clear on the Finder bar calls `app_clear_sel`. The calculator handles Clear before that, while it is front.

## Adding a window that replaces the bar

Add the window under `src/apps/<name>/`, with its menu in that directory. Add one `HostApp` and one row in `g_host_apps` in `src/host/menubar.c`. Keep the existing mode numbers. A new mode needs a new number that does not reuse 0 through 7.

Leave the public resident command names (`editor_open_path` and the rest) in place. Callers and tests use them.

Do not register Search, Settings, the mixer, Help, About, or Get Info as a `HostApp`. They keep the Finder bar.
