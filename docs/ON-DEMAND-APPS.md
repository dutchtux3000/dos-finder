# On-demand applications in DOS Finder

DOS Finder ships nine on-demand DOS apps. Calculator, Viewer, Picture Viewer, Text Editor, Sound Player, Video Player, Kyushiki, CD Player, and Sound Mixer all load from their own bundles under `APPS`. Finder owns manifest discovery, DF menu pins, file associations and named icons, Open With, shared document access, and the Save and Save As transactions. Closing the final window releases the app after its callbacks finish.

The [implementation worklist](#implementation-worklist) records the completed milestones. [DOS release verification](#dos-release-verification) covers the bundles, installer upgrade, and DPMI memory release. The [public SDK](../sdk/README.md) uses ABI 1.1 and has been verified with apps built from the exported SDK. The [remaining verification](#remaining-verification) records the outstanding hardware check.

## What users see

Start Finder with `FINDER.EXE`. Choose an installed app from **DF > Applications** or open the Applications folder from **Settings > Applications > DOS-finder menu**. Installing a third-party app means copying its `*.APP` directory into `APPS`. That `APPS` directory uses its own folder picture. Each `*.APP` directory uses an application picture. Another folder named `APPS` keeps the ordinary folder picture. Use **Settings > Applications > DOS-finder menu** to choose which apps also appear directly in DF and in what order. The factory pins are Calculator, CD Player, and Sound Mixer, in that order. An app's saved settings live under `APPDATA`, so updating its bundle preserves its preferences. Adding a third-party app requires no change to the host source, command IDs, build, or app registry.

Opening an associated picture or sound file brings up its viewer or player. The desktop and other Finder windows remain available. Several picture windows can share one loaded viewer. The sound player and Calculator each keep one window. A clean desktop session loads no app images. Restoring a saved app window counts as an open request for that app.

Each DOS app ships as a directory containing a `MANIFEST.INI` manifest and a `MAIN.APP` DXE image. The Linux development build uses linked providers. Verify third-party DOS binaries through Finder's DOS discovery and loader.

The app title is hidden by default. Set `menutitle=1` in `FINDER.INI` to show it immediately after DF. With titles enabled, Calculator shows **Calculator** while its window is active. Sound Mixer and the desktop show **DOS-Finder**.

## Architecture

Finder runs native apps cooperatively in one DJGPP/DPMI process. Apps share Finder's MGRX-based UI toolkit and event loop and load through its existing DXE loader. Regular DOS executables continue through the existing launcher and session handoff.

| Layer | Responsibility |
| --- | --- |
| Finder host | Own the event loop, screen and input, window creation, generic widgets, shared menu routing, filesystem and archive services, session state, and platform backends. Decide which app to start and when an unused image can be freed. |
| App DXE | Own the app's window content, document or playback state, app-specific menus and commands, and any active jobs. Use host services to draw and interact with Finder. |
| Existing format DXEs | Keep the picture and sound decoders in `MODULES\PIC` and `MODULES\SND`. An app acquires only the decoder its file needs, using the existing codec interfaces and reference counts. |
| Resident file information | Keep type recognition, icon classification, and picture and sound metadata in the host so browsing and Get Info work without starting a viewer or acquiring a decoder. Keep mixer volume and the audio platform backend available independently of the player. |

The DOS build uses the [page-backed loader](../src/platform/dxe_dos.c) for app images and format DXEs. Viewer, Picture Viewer, Text Editor, Sound Player, and CD Player load their window implementations on demand. These apps register their menus from their bundles through private callbacks for bound windows. Finder supplies DF for every bar and keeps media metadata, shared document services, and the platform audio and disc services.

All DOS app images export `_finder_app_v1` and go through the same
descriptor validation. Viewer, Picture Viewer, Text Editor, Sound Player,
CD Player, and Kyushiki declare `NativeABI=1` in their manifests and use
Finder's private window and media imports. Ship those six bundles with
the matching `FINDUI.EXE`. Their input callbacks use `UiInputEvent`.
Earlier `NativeABI=1` bundles can still use the deprecated raw callbacks.
Calculator, Sound Mixer, and other public SDK bundles use the public
host table. [Input registration and compatibility](APPS.md#sdk-apps)

## App layout and discovery

```text
FINDER.EXE
FINDUI.EXE
APPS\
  CALC.APP\
    MANIFEST.INI
    MAIN.APP
  UIDESIG.APP\
    MANIFEST.INI
    MAIN.APP
    PALETTE.DAT
    THEMES\
      DEFAULT.DAT
MODULES\               Finder's shared decoders and services
```

### MANIFEST.INI

Every app, including Calculator, uses this directory layout. This is an example of `APPS\UIDESIG.APP\MANIFEST.INI`.

```ini
[App]
Name=UI Designer
Version=1.0
Description=Design Finder window layouts
MenuBarLabel=App
```

- `Name` is required. Finder uses it for the DF menu, Applications submenu, and pin settings. The app can read its own display name through the host services table. `Version` and `Description` are optional display metadata. The DXE descriptor remains the source of ABI compatibility information.
- `MenuBarLabel` is optional. `App` uses `Name` in the active app label. `Finder` uses **DOS-Finder**. An absent or unrecognized value uses **DOS-Finder**. This field controls the label independently of which menus the app supplies.
- Keep the v1 manifest small and plain ASCII, with case-insensitive keys, trimmed values, and one field per line. Ignore unknown keys. Clip long menu labels to the available space and keep the full bounded display name in the catalog. Display names can contain spaces and can change. Pins and associations use the case-insensitive directory name such as `UIDESIG.APP`, so editing `Name` updates the label without breaking saved shortcuts.
- Look for immediate `*.APP` directories under the installed `APPS` folder. Each needs a readable manifest with a valid name and a regular `MAIN.APP` file. Finder reads the menu catalog at startup. File operations that affect `APPS` mark it for refresh on the next DF opening. **View > Refresh** in the Applications folder also marks it for refresh, so changes from another program can be picked up. Listing checks that `MAIN.APP` exists. Finder opens the DXE image only at launch.
- Incomplete bundles are omitted from launch menus. Directly opening such a folder reports the missing file or invalid manifest, including its path. Ordinary files and directories outside the installed app layout follow normal open rules. If the `APPS` folder is absent, Finder remains usable and shows the expected installation location when Applications is opened.
- Launching the same installed directory again calls into the loaded instance. The entry is always `MAIN.APP`. The app's resource directory is its bundle directory, and the host offers a helper for relative resource paths that rejects absolute paths and parent traversal. Launch leaves the working directory alone.
- Document apps declare the file extensions they accept and can give each extension a named Finder icon. Finder uses the manifest for [file associations and Open With](#file-associations-and-open-with) and file icons.

## Applications in the DF menu

The shared DF menu places pinned apps and the **Applications** submenu between **About DOS Finder** and the built-in Settings, Search, DOS Command Shell, and Quit commands. The submenu lists all installed apps alphabetically, including pinned apps. An empty list shows one disabled **Empty** row. A pin, a submenu row, and a double-click on the bundle in the Applications folder use the same launch route.

**Settings > Applications > DOS-finder menu** lists the pinned apps in menu order. Up and down buttons on the right of the list move the selected pin earlier or later. **Add** on the left opens a modal of apps in the `APPS` folder that are not already pinned. **Remove** drops the selected pin. **Open Applications Folder** sits under the group, aligned to the right, and opens that folder without changing the draft. Changes belong to the Settings draft. **Apply** and **OK** write them to `FINDER.INI` and update the next DF menu opening. **Cancel** discards edits made since the last apply. **Defaults** on the Applications page restores the current factory pins. Reuse shared list controls and support the normal Settings keyboard focus and scrolling.

Store pins in order by their case-insensitive, install-relative entry names, such as `CALC.APP` and `UIDESIG.APP`. Store the bundle directory name rather than its internal `MAIN.APP`. Use indexed INI entries with an explicit count so each line fits Finder's existing INI reader. An absent pin setting gets the factory default and a saved count of zero means the user unpinned everything. Deduplicate entries. If a pinned app is removed, hide its launch row and show it as missing in Settings so the user can remove the pin. Reinstalling under the same name restores the row. Renaming creates a new entry the user can pin.

When DF opens, Finder builds the pinned rows and Applications submenu from the catalog cached at startup. It rescans only when the catalog is marked dirty. The catalog is sorted by `Name`, with the directory name as a tie-breaker. Finder keeps the row-to-directory mappings stable while the menu is open and revalidates the selected bundle at launch. The toolkit scrolls overflowing menus.

The toolkit prepares **Applications** through a shared menu hook. The DF builder and dynamic command dispatch stay resident, including when Picture Viewer or CD Player owns the active menu bar.

### Active app label

An absent `menutitle` key or `menutitle=0` hides the label and leaves no gap for it. When enabled, render the name in regular `PC8x8`, centered vertically between the DF glyph and the first regular menu title. The label is skipped by hit testing and keyboard menu navigation. Measure the label in the shared menu layout so drawing, menu hit boxes, and pulldown origins stay aligned. Clip long names with an ellipsis as needed to leave room for the menu titles and clock.

Finder derives the label from the active window's app owner and its cached manifest. Update it when focus changes, including when both windows use the same menu layout. The desktop, folder windows, built-in dialogs, and apps that use `MenuBarLabel=Finder` show **DOS-Finder**. A modal overlay retains its owner's label. When the menu bar is hidden in fullscreen, the label follows the bar. Drawing or switching focus uses the existing in-memory metadata.

Calculator, Viewer, Text Editor, Picture Viewer, Sound Player, and CD Player declare `MenuBarLabel=App`. Sound Mixer declares `MenuBarLabel=Finder`. Built-in Search uses **DOS-Finder**.

## File associations and Open With

### What apps declare

An optional `Extensions` field under `[App]` lists the document extensions an app accepts through its `open` callback. Use comma-separated names without the dot, such as `Extensions=JPG,JPEG,PNG`. Finder trims and matches names case-insensitively and ignores duplicates. It uses the suffix after the last dot in the filename. A manifest with no `Extensions` still allows launching the app from Applications. It supplies no document associations. Do not support wildcard claims in v1.

These are the bundled extensions, their factory apps, and the named icons Finder shows.

| Factory app | Extensions | Icon name |
| --- | --- | --- |
| Text Editor (`EDITOR.APP`) | `TXT,MD,C,H,LOG,DOC` | `document` |
| Picture Viewer (`PICTURE.APP`) | `BMP,PCX,JPG,JPEG,PNG,GIF,TGA,PCD,TIF,TIFF,PIC,PSD` | `image` |
| Sound Player (`SOUND.APP`) | `WAV,MP3,MOD,S3M,XM` | `sound` |
| Sound Player (`SOUND.APP`) | `MID,MIDI` | `midi` |

Finder keeps its factory mappings in the host and reads installed claims from each `MANIFEST.INI`. For example, a third-party app can declare `PNG` and appear in **Open With**, while Picture Viewer remains the factory default. Get Info metadata and codec selection depend on the file type. An extension claim is a routing hint. The receiving app validates the contents. The Text Editor opens plain-text `.DOC` files and reports binary Word documents as unsupported. [Factory mappings](../src/host/assoc.c) · [Text and sound recognition](../src/fs/path.c) · [Picture format list](../src/apps/picture/picext.h)

### Named icons in MANIFEST.INI

The optional `[Icons]` section maps extensions from `Extensions` to case-insensitive names from Finder's icon catalog. The Text Editor manifest uses the same named icon for all six text extensions.

```ini
[App]
Name=Text Editor
Extensions=TXT,MD,C,H,LOG,DOC

[Icons]
TXT=document
MD=document
C=document
H=document
LOG=document
DOC=document
```

Icon values are symbolic names such as `document`, `image`, `sound`, and `midi`. The SDK and manifests use those names so changes to the runtime resource order have no effect on existing packages. Finder looks up names in its resident catalog and uses its existing large and small icon variants. A missing or unrecognized icon, a numeric value, or a mapping for an undeclared extension falls back to Finder's built-in icon for that type or to `file` for an unknown type. [Finder icon catalog](../gfx/icons/icons.txt) · [Current file icon selection](../src/fileui/icons.c)

Use the icon declared by the effective default handler, if available. Installing an alternate handler or choosing it for a one-time **Open With** leaves the file's icon unchanged. Saving a new default can change the icon, so refresh affected folder and Search views after the change. If the default is unavailable or ambiguous, use the built-in icon until a default is resolved. Folders, DOS programs, ZIP archives, app bundles, and audio CD tracks keep their Finder icons. Resolve icon names from cached manifest data while browsing, with no app or codec load.

### How Finder chooses the default

1. **Handle Finder objects first.** Installed app bundles launch themselves. Folders and browsable ZIPs open as folders. Audio CD track entries go through the CD Player route. Ordinary open runs local DOS `.EXE`, `.COM`, and `.BAT` files through the DOS launcher. A DOS program inside a ZIP or remote folder must first be extracted or copied to a local folder to run. Remote batch files still open as text. The local batch-file launch prompt offers **Edit** to open the file in the Text Editor without running it. Association declarations cannot override these routes.
2. **Use the user's default if it still applies.** Look up the normalized extension in `FINDER.INI`. The chosen app must still be installed and declare that extension. If the choice is unavailable, explain why and offer **Open With**. Preserve the saved choice so reinstalling the same bundle restores it.
3. **Use the factory default if one is available.** The app must be installed and still declare the extension. Without an available factory app or a saved choice, use the sole installed claimant if there is one. When several apps claim the extension, open the chooser and let the user decide. The app discovery order never decides which app opens a file. On DOS, only installed manifests contribute claims. Factory mappings still provide the preferred handler and built-in icon for a known format.
4. **Preserve the text fallback.** With no handler for an extension outside the factory list, or for a file with no extension, try Text Editor if it is installed. It checks whether the contents look like text and reports when it cannot read them as text. For a known factory format with no installed handler, report that no app is available for that format.

An app selected by those rules may still fail to load or reject the document. End the open attempt after the error. The user can choose another app with **File > Open With...**. Keep the default untouched. Route double-click, **File > Open** from Finder, and Search result open through the same resolver. A filtered **File > Open** picker inside an app can pass that app as the explicit recipient. Keep the existing Text Editor Open behavior that hands recognized media to Finder's default app. Session restore uses the saved app identity, so changing a default affects future opens without taking over saved windows.

The installed `VIEWER.APP` accepts explicit choices for any file. Its manifest leaves `Extensions` empty so it never competes for automatic selection. For programs, archives and remote files, Open With offers one-time inspection. F3 and session restore pass the path directly to the provider. A launch from Applications opens the file picker. An Open With request for a local file supplies a borrowed document. All Viewer windows share one provider until the last window closes.

### How users change it

- **File > Open With…** opens a chooser for one selected document. List installed apps that declare the extension, with the current default marked and preselected when available. For unknown extensions and extensionless files, show Text Editor when it is available as the text fallback. Choose an app and press **Open** for a one-time choice. The list is always eight rows. The pointer stays the arrow on the rows, the checkbox, and the buttons. Protected Finder objects and DOS programs keep their own open commands.
- **Always use this app for .PNG files** is an unchecked option in that chooser. It names the current extension and is available for an app that declares it. Save the choice only after the app successfully opens the file. A cancelled chooser or failed open leaves the previous choice intact. Files without an extension and the batch-file prompt's **Edit** action do not set a default.
- **Settings > Applications > File Associations** lists the factory, advertised, and previously saved extensions in the group. Select a row and press Enter, or double-click it, to choose a default from the installed claimants or select **Use Finder Default** to clear the user override. Show unavailable choices so they can be removed. Use the normal Settings draft, **Apply**, **OK**, and **Cancel** behavior.

Store user overrides as the normalized extension and the case-insensitive bundle directory name, such as `PNG -> ARTVIEW.APP`. Renaming a display label leaves the association intact. Installing an app updates the chooser on its next opening and leaves saved defaults intact. **Open With** and Settings read metadata only. They load an app when the user asks to open the document.

The native Picture Viewer test removes the bundled image while an alternate PNG handler is installed. Finder opens the alternate and uses its declared icon. Open With offers the alternate when a saved default is missing. A one-time open keeps the saved default, and reinstalling its bundle restores it.

### Association verification

`make test-assoc` checks resolution and named icons. On DOS, `make test-picture-app-dos` checks factory preference with two PNG handlers, removal and reinstall of Picture Viewer, and a one-time **Open With** choice that preserves the saved default. `make test-editor-app-dos` exercises the Text Editor bundle with local and archived text, including `.LOG` and `.DOC` fixtures. `make test-sound-app-dos` covers the failed associated open of a 48 kHz MP3. The Sound Player shows its sample-rate error once and Finder ends the attempt without opening the chooser.

## Shared document handoff

Finder's shared document service owns local access, ZIP extraction, and remote downloads for the hosted apps. Picture Viewer and Sound Player read through the host's document handoff. Text Editor can save a writable local ZIP member back to its archive. Remote text opens as an editable copy that the user saves locally. [Document service](../src/host/document.c) · [Remote open path](../src/shell/connection_files.c) · [Editor file I/O](../src/apps/editor/fileio.c)

### One document handle for every source

Finder resolves a selection into an opaque `DfAppDocument`. The app receives the handle in `DfAppOpenRequest` on document launch or in `DfAppDialogEvent.document` after its own picker. A launch from the Applications menu can omit the document. Folder opens, Search results, Open With, an app's File > Open picker, and session restores all use the same service. The host chooses the app using the original filename before any extraction or download. The request keeps the same shape for a local file, ZIP member, or remote file.

Explicit View file and Open With use the same Finder route. For a remote
file, Finder checks the selected bundle on disk before transferring the
file, then supplies a prepared document with the original remote name.
Viewer keeps its own Next and Previous file behavior and uses the same
remote document preparation service when it steps to another file.

| Source | How Finder supplies bytes | What the app sees |
| --- | --- | --- |
| Local file, including removable media | Read the original through the document service. No full temp copy is needed. | Original filename and logical location, size if known, and whether the file can be saved in place. |
| Member of a local ZIP | Extract to a Finder-owned local temporary file as needed. Keep both the archive and member path as the source identity. | The member name and archive location. The original is eligible for Save if the archive is writable. |
| Remote file | Download once for that open to a Finder-owned local temporary file. | The server's filename and a Finder location based on the saved connection and remote path. Mark it copy-only for saving. |
| Member of a downloaded remote ZIP | The remote archive stays mounted as a read-only folder. Materialize the chosen member through the same ZIP reader and hold its parent snapshot while needed. | The original archive/member name and remote origin. Mark it copy-only for saving. |

Expose a sized document-info record with the display name, original extension, display location, source kind, optional size and modification time, and flags for **Save to original** and **Save As**. The host retains the canonical identity for operations that need it. Keep credentials, ZIP passwords, internal staging names, and the FTP session out of the public record. Apps use the original name for titles and format hints and can ask Finder for the original location when needed. A DOS-safe scratch filename may end in `.TMP` and has no bearing on the document type.

Finder notifies loaded window owners when a local rename or a completed
top-level Move changes a path. Editor, Picture Viewer, and Viewer update
their own document paths and titles. Delete and Put Away keep their
existing Trash behavior.

For session restore, the bound-window document callbacks supply and
validate the app’s state. Finder stores that state with the bundle ID,
document path, and window placement. Finder reopens the saved bundle
even after a default association changes. The session reader translates
legacy Editor, Picture Viewer, and Viewer records before calling the
app. Remote folder restore remains separate.

The public services provide `document_info`, `document_retain` / `document_release`, and `document_open_read`. A reader comes with read, seek, and close operations and has its own file position. Text Editor reads into its buffer. Picture Viewer can reopen or seek for a decode, and Sound Player keeps its document available throughout playback. Finder's bundled codecs use private adapters where needed. The SDK keeps temp paths and DJGPP `FILE *` behind the host interface. File bytes move unchanged through this layer. Text decoding and line-ending conversion stay with the editor.

### Temporary storage and ownership

- Reuse Finder's temp-directory selection and operation progress. Create a unique DOS-safe file exclusively, write it in binary mode, and publish the snapshot only after the transfer and file close succeed. Prepare it on the first read and reuse it for later readers of that document handle. Use the existing ZIP password prompt and FTP session internally.
- Open requests and picker events borrow their document handles for the callback. Apps retain them to keep a window or job using one afterward. An open reader holds its own reference. Close readers before releasing the final document reference. Finder also tracks app-owned handles so failed opens and shutdown can release them after callbacks finish. A ZIP folder or document opened from a remote ZIP keeps the archive snapshot alive for as long as it needs it.
- Release temp files on the last reference, including failure, cancellation, replacement, and orderly exit. A failed next-picture download or rejected replacement leaves the current document open. A completed remote snapshot can still be read after disconnect; a fresh download or navigation to a different file requires a connection. A failed or cancelled transfer leaves no partial file for the app to open.
- Use the original identity for titles, duplicate-open checks, Get Info, rename tracking, and session state. When document apps migrate, record the app and original source for sessions that support restore, then reacquire the bytes on restore. Continue reading existing `FINDER.WIN` entries and map their legacy window types to the original bundled app. Skip unavailable sources or apps with a log entry. Remote snapshot documents remain excluded in v1. A successful local Save As gives that document a local identity eligible for normal restore. Log preparation, commit, and cleanup with the source, timing, result, and error through Finder's opt-in log. Keep credentials and document contents out of logs.

## Text Editor Save and Save As

The editor owns its text buffer, dirty state, and CRLF serialization. Finder owns destination selection, permission and replacement checks, and publishing the saved bytes. Reuse the same host save service for any future app that writes a document.

| Document | **Save** | **Save As** |
| --- | --- | --- |
| Writable local file | Write to the current logical file. | Choose a destination and name. Confirm before replacing an existing file. |
| Member of a writable local ZIP | Replace the original member through the ZIP backend. Preserve other members and keep using the archive/member name in the editor. | Choose a regular local file or a member path in a writable local ZIP. Confirm before replacing an existing file or member. |
| Locked local file or member of a read-only local ZIP | Keep the current read-only editing behavior. The original stays unchanged. | Save a copy to a writable destination. The copy can be edited. |
| Remote file or member of a downloaded remote ZIP | Open the Save As picker on the first save, like an untitled file. Seed it with the original basename and a writable local location. | Save an editable local copy. Save and Save As do not upload changes in v1. Users can use Finder's existing copy/upload operation if they want the result on the server. |
| Untitled text | Open the Save As picker. | Choose the first location and name. |

### Host save operations

1. **Begin.** The app requests `save_begin` with its window, an optional document handle, and a mode of **Save** or **Save As**. Finder resolves the original target or runs the existing Save picker. Reuse the destination's DOS name rules, including 8.3 on volumes without long filenames. Validate writability and confirm replacement in the host. A cancelled picker or confirmation leaves the editor unchanged. On success, the app receives an opaque save handle.
2. **Write.** The editor streams its serialized bytes through `save_write` into host-owned staging. For a local file, stage in the destination directory and replace only after a successful close. For a ZIP member, apply the existing archive writer to a staged archive, then publish the complete archive. The current writer deletes the old member before writing the new one, so passing it the live archive can lose the original on error. Preserve the original until the replacement is ready. If publishing fails, restore the original or retain the recovery copy and report where it is. Recheck the target before committing. If Finder can tell it has changed since opening or confirming replacement, prompt again before overwriting it.
3. **Commit or abort.** Prepare the result handle before publishing the replacement. Only a successful `save_commit` returns that owned document handle for the now-saved source. The editor swaps handles, updates its title and saved undo position, clears the dirty flag, and releases the old source. Save As then uses the new destination for future Save commands. Finder refreshes affected folder or archive views. On error or `save_abort`, clean up staging and keep the original handle, dirty text, and undo state so the user can retry. If Save was requested while closing a dirty document, cancellation or failure keeps that window open.

Revert reloads from the bound source through the same document service after confirmation. A ZIP snapshot must be refreshed from its original archive member. A remote editable copy with no saved local destination keeps the current untitled-copy behavior for Revert. Once a local Save As succeeds, Revert uses the saved local file.

### Save implementation and verification

The shared save transaction lives in `src/host/document.c` and reuses the Save picker and ZIP writer. The Editor reads and serializes through `src/apps/editor/fileio.c`. Finder's session code records the source used for restore. [SDK header](../sdk/finder_app.h) · [Session restore](../src/shell/session.c)

`make test-editor-app-dos` verifies local CRLF saves, ZIP member saves, Save As from a remote snapshot via an injected transfer, session restore, and cancelled close or handoff. `make test-save-dos` injects transaction failures and checks original bytes, recovery copies, and unsaved edits. See [Save recovery on DOS](#save-recovery-on-dos).

## Finder and app settings

Keep `FINDER.INI` for Finder-wide behavior, including display, mouse, keyboard, desktop, folder defaults, DF pins, and file associations. Keep existing session, folder-view, and connection storage under host control. Give each app a private settings file under `APPDATA`, beside the installed Finder executables. `MANIFEST.INI` remains the manifest shipped by the app author. Finder creates `SETTINGS.INI` when the user first saves an app preference.

```text
FINDER.INI
APPS\
  EDITOR.APP\
    MANIFEST.INI
    MAIN.APP
APPDATA\
  EDITOR.APP\
    SETTINGS.INI
  SOUND.APP\
    SETTINGS.INI
  AUDIO.INI
```

Use the case-insensitive bundle directory name as the settings identity, just as for pins and file associations. Updating the bundle or editing its display name keeps the same settings. Renaming the bundle gives it a new settings identity. Removing an app leaves its preferences available for reinstall. Releases and app ZIPs carry app manifests and resources. They leave the installed `APPDATA` tree alone.

### Settings by owner

| Setting or app | Storage and behavior |
| --- | --- |
| Text Editor's `wrap` | `APPDATA\EDITOR.APP\SETTINGS.INI`. Keep **Word Wrap** in the Text Editor's Edit menu and preserve its effect on open documents and the default for new documents. |
| Sound Player's `soundbg` | `APPDATA\SOUND.APP\SETTINGS.INI`. **Continue playing out of focus** is the last row of the Sound Player Controls menu, under a separator. Choosing it saves immediately. A host-side settings adapter reads and writes this preference without starting the player and tells a running player when the value changes. |
| Sound Mixer's `volmaster`, `volpcm`, `volmidi`, `volcd`, and the four mute values | `APPDATA\AUDIO.INI`, owned by the shared audio service. Load it independently of the Mixer app so Sound Player and CD Player get the saved levels even if Mixer never opens. Preserve immediate changes and saving on close or quit. Mixer-only preferences can use the Mixer's own file if needed. |
| Calculator, Picture Viewer, and CD Player | Use the same private store when an app has a user preference to persist. Leave the Calculator readout and current media as runtime or session state. The storage change does not add preferences for values that currently reset on close. |

### Public settings API

Expose `settings_get`, `settings_set`, `settings_remove`, and `settings_commit` through the host table. Each call uses the caller's `DfAppHandle`. Finder resolves the directory and file internally. Apps pass keys and values, so third-party apps can add preferences without changing Finder or registering new keys. Use length-bounded string values in a shared INI format. The app supplies default values and validates its own settings. The SDK distinguishes a missing key from a read or write failure.

Loading settings reads only the text store. An app can load preferences during `init` and keep its editable copy in an app-owned Preferences dialog. **Apply** or **OK** commits its changes and **Cancel** discards the draft. Finder's Settings window keeps its shared controls. The Sound Player Controls menu and the settings adapter use the same host store, so they cannot accidentally overwrite each other's changes with stale copies. A package does not need to register a panel in Finder Settings. If the install location is read-only, Finder allows the app to run with defaults or session-only changes and reports a failed save.

Write each store through the host's checked temporary-file replacement in the same directory. Check for write and close errors before replacing the previous file. Keep the saved copy intact on ordinary failure and leave the affected changes pending for retry. An app can also keep a schema version for its own settings. Updates should preserve keys they do not recognize.

### Upgrade from legacy FINDER.INI

Resident code migrates Editor wrap, Sound Player background playback, and shared levels and mutes on startup. Each destination store has a migration marker. An existing value in the new store takes precedence. Finder commits the migrated values and marker before removing the legacy keys, so a failed write leaves the legacy values available for retry. A saved marker prevents a subsequent reset from importing legacy values again.

`make test-settings` covers the preference migrations. `make test-calc-dxe` exercises settings isolation between independent SDK bundles. The [DOS installer upgrade check](#dos-release-verification) verified that replacing bundled apps preserves their settings and the settings of an independently installed app.

## Public app API v1

Publish a standalone C header, a sample app, and a DJGPP build recipe. The ABI uses fixed-width integers, opaque host handles, sized records, and the published DJGPP calling convention. App files export the same descriptor symbol, `_finder_app_v1` in the DXE symbol table. It contains the ABI major version, minimum host minor version, and descriptor size, followed by the callbacks below. The host checks the supported ABI and required fields before it calls app code. Append optional fields in later minor versions and advance the major version for incompatible changes. App authors include the SDK header and can use compatible Finder releases without rebuilding.

Use `DfApp` as the prefix for public SDK C types, including opaque handles, records, and future API tables. Use `DF_APP_` for public constants, status codes, and flags. Keep the versioned descriptor export `finder_app_v1` for ABI major 1.

The SDK header exposes this descriptor shape. `DfAppHandle`, `DfAppWindow`, `DfAppPaint`, and `DfAppDocument` are opaque 32-bit handles. The host table and request and event records start with their size. Status values such as `DF_APP_OK`, `DF_APP_ERROR`, `DF_APP_HANDLED`, and `DF_APP_CLOSE_CANCEL` are SDK constants with meanings defined per callback.

```c
typedef struct DfAppEvent {
    uint32_t size;
    uint32_t kind;
    DfAppWindow window;
    uint32_t payload_size;
    const void *payload;
} DfAppEvent;

typedef struct DfAppWorkEvent {
    uint32_t size;
    uint32_t token;
    uint32_t context;
    uint32_t now_ms;
    uint32_t due_ms;
} DfAppWorkEvent;

typedef struct DfAppApiV1 {
    uint32_t size;
    uint32_t abi_major;
    uint32_t min_host_minor;
    int32_t (*init)(const DfAppHostApiV1 *host, DfAppHandle app, void **state);
    int32_t (*open)(void *state, const DfAppOpenRequest *request);
    int32_t (*event)(void *state, const DfAppEvent *event);
    void (*draw)(void *state, DfAppWindow window, DfAppPaint paint);
    void (*loop)(void *state, const DfAppWorkEvent *work);
    int32_t (*can_close)(void *state, DfAppWindow window, uint32_t reason);
    void (*closed)(void *state, DfAppWindow window, uint32_t reason);
    void (*shutdown)(void *state);
} DfAppApiV1;

extern const DfAppApiV1 finder_app_v1;
```

| Callback | Contract |
| --- | --- |
| `init(host, app, &state)` | Required. Called once after loading. Store the host table and create private state. A failing init cleans up its own partial state. Finder releases any host-owned resources allocated during the attempt. |
| `open(state, request)` | Required. Called on first and subsequent launches. The request supplies a size, launch reason, and optional borrowed `DfAppDocument` handle. Create a window, add a new document window, or raise an existing window. Return a status. Retain the document through the host if it will outlive the call. A failed open unwinds resources created by that request and leaves earlier windows intact. |
| `event(state, event)` | Optional. Receives normalized input and menu commands for an owned window, plus [host events](#generic-host-events) the app has registered to receive. Return the status defined for that event. The host owns global shortcuts and the normal Close command. |
| `draw(state, window, paint)` | Optional. Draw into the supplied clipped window content area using the host drawing API. The paint context is valid during this call. |
| `loop(state, work)` | Optional. Run one bounded slice of scheduled work identified by the supplied token, then return to Finder. Rearm it through the [scheduler](#generic-scheduled-work) if more work is due. The work record is borrowed for this call. |
| `can_close(state, window, reason)` | Optional. Return allow or cancel before a user close or orderly quit. Use it for an unsaved-changes prompt. An absent callback allows close. |
| `closed(state, window, reason)` | Optional. Runs once for an owned window that was destroyed, including forced teardown. Release per-window app state. The handle can identify that state but can no longer be used to draw or raise the window. |
| `shutdown(state)` | Required. Called once after a successful init, after the final window and outstanding callbacks have finished. Release remaining app-owned state. Finder then closes the image. |

The ABI 1.0 baseline includes host events, scheduling, private settings, document readers, save transactions, display notices, and activity coordination. The picker result includes the selected path and a borrowed document handle. The bundled media apps also use Finder's private media services. Finder, all bundled apps, and the exported Calculator example use the public major version. ABI 1.1 adds Finder menu selection, per-window context Help, a shared Mixer levels session callback, local document session state, a restore launch reason, and document move events. Finder continues to accept compatible ABI 1.0 descriptors.

| Service | Initial operations |
| --- | --- |
| Windows and input | Create, raise, request close, invalidate content, query geometry and focus, and track a pressed control. Finder assigns opaque window handles and installs resident UI callbacks. |
| Drawing and controls | Draw text, fill and frame rectangles, draw buttons and readouts, and query text metrics. The host owns clipping and platform graphics. |
| Menus and dialogs | Submit copied menu labels, app-local command IDs, and shortcuts scoped to the front window. Finder supplies the shared menus and handles alerts and confirmations. New apps need no global command IDs or dedicated menu modes. |
| Timing and clipboard | Read monotonic time, schedule or cancel work by token, read and write clipboard text, and beep. |
| Host events | Subscribe to system notices, query the current display, and register activities that Finder may need to hold temporarily. |
| Documents | Query source metadata, retain and release the document, and open a seekable reader. Begin, write, commit, or abort a Save or Save As operation through the host. |
| App settings | Read, stage, remove, and commit keys in the app's private store. |
| App info, resources, and memory | Query the app's display name, open or resolve a bundle-relative resource, read and close opaque file handles, and allocate and free buffers through a matched pair. Pass lengths or capacities for buffers. |

Keep `UiWindow`, MGRX objects, host globals, and DJGPP `FILE *` out of the public interface. The host copies persistent labels and keeps any opaque handles it created tied to the owning app. App state and pointers stay valid only for their documented lifetimes. Use the same ownership rules for bundled and third-party apps.

Reuse DXE relocation and page allocation. Before calling app code, the loader checks image bounds, rejects DXE initializers, finalizers, and external DXE dependencies, enforces the published SDK runtime import allowlist, and checks that the exported descriptor fits in the image. Resolve Finder-specific services through the supplied table. The SDK build checks for the public export and allowed imports with the existing DXE checker, using a temporary `.DXE` filename before publishing the verified image as `MAIN.APP`. Apps are native code running inside Finder's DOS process with the host's privileges. Launching a third-party app trusts its code. ABI validation covers compatibility and basic image structure.

### Generic host events

Use the existing `event` callback for input, menu commands, and host notices. Each event identifies its kind and carries a sized payload. A zero window handle means the event applies to the app instance. A window-scoped event goes only to the owner of that live window handle. The payload is borrowed for the callback. Apps check its size before using fields and return `DF_APP_UNHANDLED` for unfamiliar event kinds. New kinds and optional fields can be added in compatible SDK releases.

`subscribe_events(app, groups)` selects system notice groups, such as display changes. Activity registration routes hold events to the owning app. Finder only dispatches to loaded apps and never starts one to deliver a notice. It delivers in order at host dispatch checkpoints, holds the app image during each call, and removes queued events and subscriptions on teardown. An operation that needs a notice before it can proceed waits for dispatch to finish. If an app requests that operation from inside its own callback, Finder queues it for after the callback returns.

### Activity holds and playback coordination

An app uses `activity_register(app, description)` to describe work that can be suspended. The host returns a `DfAppActivity` handle. The description includes an activity class and, for work tied to a device, the host's opaque device identity. A file player registers a streaming activity. CD Player registers a device activity for the drive it uses. The same mechanism can coordinate other streaming work or devices. `activity_unregister` removes the activity on stop, source replacement, or shutdown.

| Event | Payload and handling |
| --- | --- |
| `DF_APP_EVENT_ACTIVITY_HOLD` | Activity handle, unique hold token, and host reason code, such as a file scan, file mutation, or exclusive device access. Quiesce only the named activity. Acknowledge with `DF_APP_HANDLED` once conflicting work has stopped or the activity was already paused. Return `DF_APP_ERROR` if it could not be held. Finder must obtain acknowledgement before beginning conflicting work. |
| `DF_APP_EVENT_ACTIVITY_RELEASE` | The activity handle and matching hold token. Remove only that hold. Consider resuming only after the final hold ends and the user still intends the activity to run. |

Finder acquires and releases holds as part of the operation, including cancellation, failure, and overlapping operations. It uses operation kinds and affected resources to decide which activities match. Starting a new matching activity while a hold is active also starts held. If a necessary hold fails, Finder releases any holds acquired for that operation and reports the failure. Host operation holds are distinct from the player's own paused/stopped state and focus policy. A file or disc that was already paused stays paused. A delayed release for an activity that was stopped or replaced cannot start its successor.

Keep the current policy. Search and Copy, Move, and Delete hold the file player as needed. Only a Copy that reads the playing CD holds that CD drive. Copying another drive, Search, Move, and Delete leave CD playback running. Route this through the filesystem and Search operation services so neither the shell nor Search has to call a player DXE directly. Playback still uses the [scheduler](#generic-scheduled-work) for its ongoing updates. A held player cancels its pending playing wake until it can resume.

### Display changes

Apps can subscribe to display notices and query `display_info` during `init` or later. A sized `DfAppDisplayInfo` record supplies the usable screen bounds, pixel depth, indexed-color flag, and a display generation. It contains display facts without exposing graphics backend objects.

| Event | When Finder sends it |
| --- | --- |
| `DF_APP_EVENT_DISPLAY_WILL_CHANGE` | Before invalidating the current graphics state. Apps can release display-dependent handles and discard cached pixel mappings. |
| `DF_APP_EVENT_DISPLAY_DID_CHANGE` | After the host has restored a usable drawing context and before repaint. Supplies the actual display information and the outcome of the mode request. A failed request that restores the prior mode still gets this event if Finder rebuilt the graphics state, with a new generation even when the dimensions stay the same. |

Finder owns mode selection, input reinitialization, the backbuffer, and window clamping. Picture Viewer listens for these events and rebuilds any palette mappings or display-dependent cache for its retained images. It preserves the document, zoom, and view state, then invalidates its windows. If the viewer is closed, no app code runs. Use the same events for any later app that caches display-dependent resources.

Replace direct player calls in `src/shell/operation_ui.c` and `src/apps/search/search.c` with host-coordinated holds. Replace direct Picture Viewer palette and rebind calls in `src/shell/app.c` with the display notices. Verify nested holds, a failed acknowledgement, cancellation cleanup, a previously paused player, media replacement while held, and copying from a different drive. Verify a successful mode change and a failed mode request that reconstructs the original graphics context with a picture window open. Check that the closed viewer remains unloaded and that app windows repaint using the new generation. Use `make test-app`, `make test-cd-dos`, and `make test-ui-handlers` plus focused tests for the new host notices.

### Generic scheduled work

The same scheduling API can clear a button flash, advance a slideshow, refill audio, or poll a device. The host exposes these operations in its service table.

- `schedule_work(app, token, delay_ms, contexts)` schedules one callback after a relative delay on Finder's monotonic clock. The app chooses a 32-bit token unique within its instance. Scheduling the same token again replaces its pending deadline. Supported context bits are `DF_APP_WORK_NORMAL`, `DF_APP_WORK_MODAL`, and `DF_APP_WORK_SCREENSAVER`. An app can combine them. Calculator schedules its key flash once after 100 ms in the normal loop.
- `cancel_work(app, token)` removes the pending call. On dispatch, Finder removes the due entry before invoking `loop` so the app can rearm it. Overdue work runs once when an eligible context resumes. A zero delay yields until the next eligible pump, including a modal pump, and never redispatches in the same pass. Compare deadlines with wrap-safe clock arithmetic and reject delays outside its supported range.
- Finder uses the earliest eligible deadline to shorten the existing normal, modal, and screensaver waits. Wire modal work through `idle_tick` and `idle_wake`; progress operations service it at their existing cooperative checkpoints. Service due tokens fairly and return to event processing between passes. An app should return when the device would block and request a later wake. Blocking DOS or driver calls may still delay progress.

The scheduler does not re-enter an app that is already on the call stack. For an app that must keep running while its own picker or alert is open, have the host expose a deferred UI request. The app queues the request and returns. Finder opens the dialog, keeps eligible work running through the modal pump, then delivers the result as an app event. Finder owns request arguments after submission and drops outstanding results if the owning window closes. This also applies to a player opening its own **File > Open** dialog.

A due callback holds the app image and any resources it is using until it returns. On final window close, Finder cancels that app's pending work and defers resource release and unload until active callbacks return. The v1 scheduler supports work owned by apps with open windows. Invalidate affected controls when visible state changes. Finder draws them through the ordinary `draw` callback when the window is paintable, including after the screensaver or modal overlay closes.

### Playback on the shared scheduler

| App | Scheduled work | Host services |
| --- | --- | --- |
| Sound Player | When the output can accept more data, decode a bounded number of frames and submit them. Rearm based on audio readiness and queue needs. Update elapsed time and request a redraw when the displayed state changes. | Use a separate audio service for stream open, readiness, submission, playback position, pause, and close. Finder keeps the DOS backend, DMA buffers, and refill recovery. |
| CD Player | Poll status and position at the drive's normal cadence, update the elapsed display, and advance to the next track when the drive reports completion. | Use a separate disc service for track metadata, position, and play, pause, resume, and stop. The drive plays the disc directly. |

Both DOS apps schedule work in normal, modal, and screensaver contexts while playing. A paused player cancels its pending playing wake until it can resume. `make test-sound-app-dos` covers scheduled PCM writes during an alert, the player's Open picker, and the screensaver. `make test-cd-app-dos` checks track advance during an alert and continued playback through the screensaver with a mixed-mode disc image. The [DOS playback results](#playback-during-modal-dialogs-and-the-screensaver) record those checks and the separate SB16 underrun test.

## Build and package Calculator with the SDK

Run `make app-sdk` to create `build/finder-app-sdk.zip`. It includes Calculator's source as a standalone example that developers can build outside the Finder checkout and run on a DOS Finder build that supports public app ABI 1.1. [SDK README](../sdk/README.md)

### Set up a standalone project

The developer needs the SDK archive, GNU Make, Python 3 for the SDK checker and ZIP packaging, and the Linux-hosted DJGPP GCC 12.2.0 cross-toolchain. Set `DJGPP_ROOT` to the toolchain directory when building outside the Finder checkout. The SDK supplies the public header, build rules, import allowlist, and checker. The project includes no Finder private headers and needs no MGRX build. [Finder toolchain pins](TOOLCHAIN.md)

```text
calculator/
  Makefile
  MANIFEST.INI
  calc.c
  calc.h
  menu.c
  LICENSE.TXT
```

`MANIFEST.INI` supplies the name displayed in Finder. `CALC` in the Makefile supplies the stable DOS directory stem.

```ini
[App]
Name=Calculator
Version=1.0.0
Description=Four-function calculator
MenuBarLabel=App
```

```makefile
APP_ID := CALC
APP_SOURCES := calc.c menu.c
APP_MANIFEST := MANIFEST.INI
APP_FILES := LICENSE.TXT
SDK_DIR ?= ..
include $(SDK_DIR)/app.mk
```

The SDK rules take an explicit list of files to stage, preserving relative paths for any assets. Calculator's package includes its MIT notice. Preserve that notice when redistributing the Calculator example source or its compiled app. [DOS Finder license](../LICENSE)

### Use the public API from app code

The example keeps Calculator's arithmetic, readout, and button state in `calc.c`. It includes `finder_app.h` and defines the constant `finder_app_v1` descriptor and its callbacks. The descriptor uses `DF_APP_ABI_MAJOR` from the SDK and requires host minor 1 for context Help. `menu.c` declares Calculator's local edit commands and passes labels and shortcuts through the host table.

| Callback | What Calculator does |
| --- | --- |
| `init` and `open` | Allocate private state and retain the host table. On first open, create one window with a `0` readout. On a second open, raise the stored window and keep its current value. |
| `event` and `draw` | Map keyboard, mouse, and local Edit commands to calculator operations. Draw the readout and buttons through the host's shared control services. |
| `loop` | Clear the pressed-button highlight and invalidate its window after the one-shot 100 ms wake requested by a key press. |
| `closed` and `shutdown` | Clear the closed window handle and release Calculator's state. Standard Close is handled by Finder. Calculator has no unsaved document and leaves `can_close` unset. |

### Build, verify, and package

From the standalone Calculator project directory, point the build at the unpacked SDK and DJGPP toolchain. The targets use the same inputs for a local test build and a distributable ZIP.

```sh
export SDK_DIR=/opt/finder-sdk
export DJGPP_ROOT=/opt/djgpp
"$DJGPP_ROOT/bin/i586-pc-msdosdjgpp-gcc" -dumpversion
make
make check
make package
```

| Target | What it produces or verifies |
| --- | --- |
| `make` | Compile the sources as DJGPP objects with the SDK flags. Run `dxe3gen` in the app's build work directory and emit a temporary `CALC.DXE` exporting `_finder_app_v1`. After validation succeeds, stage it as `build/CALC.APP/MAIN.APP` alongside `MANIFEST.INI` and the listed support files. |
| `make check` | Check the staged `MAIN.APP` through a temporary copy with a `.DXE` suffix, which the inspection tool expects. Verify exactly one public descriptor export, valid relocations, only the published SDK runtime imports, and no DXE initializer, finalizer, or dependency. Check the bundle identity and staged paths for DOS 8.3 compatibility, and validate the manifest and support files. These checks also gate packaging. |
| `make package` | Write `dist/CALC.ZIP` with `CALC.APP/` at the archive root and the validated image, manifest, and listed files inside it. Package the current staged output so removed support files do not survive into a new release. |

The SDK checker and host loader use the same public import allowlist. The checker should report the offending symbol on an import or export error and the affected path or field on a bundle or manifest error. For an unresolved call to a Finder function, use the public host service for that operation. For a runtime library call, use a supported import or replace it with app code. The loader independently checks the descriptor's ABI at launch. The build check verifies the package structure and link contract, and the DOS smoke test verifies that the app runs.

### Install and smoke-test the ZIP

Extract `CALC.ZIP` into the installed Finder's `APPS` directory in an isolated test installation. The result should be `APPS\CALC.APP\MANIFEST.INI` and `APPS\CALC.APP\MAIN.APP` with the README and license beside them. Use a test installation with the bundled Calculator absent or set aside so the test cannot accidentally launch the stock image.

Start `FINDER.EXE /log`, open **DF > Applications**, and choose **Calculator**. Compute `2 + 3 =`, choose Calculator a second time, and confirm the same window retains `5`. Close it with Ctrl+W and reopen it to confirm a fresh `0` readout. Check `FINDER.LOG` for the expected `APPS\CALC.APP\MAIN.APP` load path and an unload after close. Publish the tested ZIP with the supported Finder version. Subsequent versions keep the same `CALC.APP` directory name so existing pins still resolve.

## Launch, dispatch, and unload

1. **Launch.** Resolve the installed entry, validate the descriptor, and call `init` and `open` on first use. Call `open` alone for an already loaded instance. Hold a reference through open and cleanup. If `init` fails, free the image after cleaning up host-owned resources. If the first `open` fails after a successful `init`, unwind that request and call `shutdown` at the checkpoint once no owned windows or calls remain. A successful command app with no windows follows the same shutdown path.
2. **Dispatch.** Each window keeps the app loaded through destruction. Resident callbacks route by window owner and ignore stale handles after slot reuse. The host uses an app's local menu and shortcut definitions only while its window owns focus. Other windows keep the routing defined in [Hosted applications](APPS.md). Aggregate app wake deadlines with the existing event-loop wait. Idle queries and folder refreshes leave unloaded apps untouched.
3. **Close.** Keep the app available if `can_close` cancels. On destruction, detach the window and queue its `closed` notification. Deliver it exactly once at the outer dispatch checkpoint, while the app still has a live reference. Cancel the last window's pending wake and free the image only after all app calls and queued notifications have returned. Recheck ownership in case another window opened during dispatch.
4. **Tear down.** SDK-created and bundle-bound windows share one host registry. Remove menu, timer, and callback registrations, refresh the front bar, run `shutdown`, release remaining host-owned handles, and close the DXE. Quit and external DOS program launch run SDK `can_close` callbacks with `DF_APP_CLOSE_SHUTDOWN` and registered bound-window confirmation before saving the session or writing the launcher request. Bound-window disposal then releases documents and media during the host’s shutdown. The host drains app callbacks before shutting down UI and platform services. API v1 ties scheduled work to open windows.

A missing, unreadable, incompatible, or out-of-memory app load should leave Finder usable and show an actionable error for an interactive open. Session restore should log and skip the failed window and continue restoring the others. Release partial resources so another explicit open can retry. Use the existing opt-in log for app ID, module path, elapsed time, numeric result and reason, and image size on successful load. Distinguish an app DXE failure from a codec or document failure.

## Implementation worklist

Keep About DOS Finder, Settings, Search, DOS Command Shell, and Quit to DOS in Finder. Search keeps Alt+F7 and opens results through the shared file-open path. Help and Get Info remain host services. The final factory pins are Calculator, CD Player, and Sound Mixer in their current order. Saved pins take precedence.

- [x] **Calculator and generic app host.** DOS loads `CALC.APP` through the public SDK. The pilot covers discovery, pins, private settings and resources, scheduled callbacks, and deferred unload. Finder shows the Applications scan on the boot screen and refreshes the cached catalog on the next DF opening after a Finder file operation affects `APPS`. Program titles are off by default. `make dos` builds Hello World and `make run-dosbox` stages it. Release builds and the exported SDK omit it. See [pilot results](#dos-validation-results) and the [Hello World instructions](../sdk/examples/hello/README.md).

### Shared opening and Picture Viewer

- [x] **File associations, Open With, and named icons.** The host resolves ordinary file opens from cached manifest claims and saved defaults in `FINDER.INI`. Folders, browsable ZIPs, app bundles, DOS programs, and CD tracks keep their Finder routes. Finder resolves named icons from the catalog with the apps unloaded. See [association verification](#association-verification).
- [x] **Shared document readers.** The host serves local files in place and manages snapshots for ZIP and FTP sources, including members of a downloaded ZIP. Folder opens, Search results, and app pickers share a handoff that keeps the original filename and source identity. The public SDK also returns a document from the app's Open picker. See [shared document handoff](#shared-document-handoff) and [public SDK verification](#public-sdk-verification).
- [x] **Picture Viewer.** DOS loads its window and rendering implementation from `APPS/PICTURE.APP/MAIN.APP`. The bundle supplies its menus. Finder keeps Get Info and decoder services. The bundled viewer uses Finder's private picture interface for its existing MGRX and window callbacks. The public SDK and its import list remain available to independent apps. `make test-picture-app-dos` checks local and ZIP opens, a remote document through an injected transfer, display rebind and fallback, and release on final close. The official bundle ships with Calculator and Mixer. See [display changes](#display-changes) and [hosted applications](APPS.md).

### Text Editor and saved documents

- [x] **Save transaction and DOS recovery.** The host stages local and ZIP replacements and reserves the result document handle before publishing. Remote snapshots save as local copies. DOS fault injection verifies that the original bytes or a named recovery copy survive a failed save and that the editor keeps its document identity and unsaved edits. See [Save recovery on DOS](#save-recovery-on-dos).
- [x] **Text Editor.** DOS loads `APPS/EDITOR.APP/MAIN.APP` for editor windows. The editor owns its text buffer, Find and Replace, CRLF serialization, and document-window state. Finder retains the shared document and save services and migrates `wrap` into private app settings. The manifest declares `.LOG` and plain-text `.DOC` with the `document` icon. `make test-editor-app-dos` checks the native bundle, local and ZIP saves, remote-copy Save As, session restoration, and cancelled close, quit, and DOS Shell handoff.

### Playback and mixer

- [x] **Playback coordination and scheduler checks.** The host coordinates Search and filesystem operations through generic activity holds and supports deferred pickers and alerts. Each DOS player schedules work through the app host during normal use, modal dialogs, and the screensaver. The SB16 backend underrun test is recorded separately from scheduled playback checks. See [activity holds](#activity-holds-and-playback-coordination) and [DOS playback validation](#playback-during-modal-dialogs-and-the-screensaver).
- [x] **Sound Player.** DOS loads `APPS/SOUND.APP/MAIN.APP` and the selected format's decoder on first file open. The manifest declares the extensions and named icons. The player retains the shared document reader and schedules bounded playback work in the normal loop, modal dialogs, and the screensaver. Finder keeps sound metadata, shared levels, PCM output, and the existing `soundbg` Settings adapter. `make test-sound-app-dos` checks the startup catalog, normal and modal PCM, the active screensaver, focus pause and resume, replacement from a ZIP, and release of the stream and both sets of DPMI pages on close. The bundle ships in the installer, DOSBox staging, and both release archives.
- [x] **CD Player.** DOS loads `APPS/CDPLAYER.APP/MAIN.APP` from its factory pin, **DF > Applications**, or an audio track. The existing CD transport and metadata stay in Finder. `make test-cd-app-dos` checks launch from a CD folder, playback and track advance during a modal alert, playback through the active screensaver and focus changes, the last playable track, and device holds on Copy. Closing stops the disc and releases the app image. The installer, DOSBox staging, and both release archives include the bundle. See [CD Player disc check](#cd-player-disc-check).
- [x] **Sound Mixer and shared levels.** DOS loads `MIXER.APP` through a factory pin or the Applications submenu. Mixer uses the Finder bar. The host migrates and applies levels and mutes from `APPDATA/AUDIO.INI` independently of Mixer. `make test-mixer` and `make test-settings` cover changes, persistence, and upgrade behavior.

### Packaging milestones

- [x] **Bundle each converted app.** Verified all six official manifests and images in both release ZIPs, their DOSBox development staging, and the upgrade path using the packaged DOS Installer. The upgrade replaced the official bundles and preserved Finder settings, app settings, shared audio settings, and a third-party bundle. Both release archives exclude Hello World, and the DOS link check keeps migrated providers out of `FINDUI.EXE`. See [DOS release verification](#dos-release-verification).
- [x] **Package and validate the public SDK.** `make app-sdk` exports the ABI 1.0 headers, build rules, import checker, MIT license, and Calculator source. The independent Calculator build uses DJGPP GCC 12.2.0. Native DOS tests cover lifecycle, compatibility checks, failed initialization cleanup, the picker document result, and shutdown vetoes. See [public SDK verification](#public-sdk-verification).

### DOS release verification

The manual release workflow publishes `finder-app-sdk.zip` as a separate download alongside the two runtime ZIPs. Before publishing, it exports the SDK with `make app-sdk` and builds, checks, and packages Calculator from the extracted archive outside the checkout.

The standalone runtime archive puts the seven bundles under `APPS/`. The FreeDOS archive puts the same manifests and images under `PROGS/FINDER/APPS/`. The installer copied the packaged runtime into an existing directory in DOSBox-X. The launcher and all six bundles matched the release files byte for byte. `FINDER.INI`, shared audio settings, Editor and Sound Player settings, and the existing third-party app and its settings were preserved. Development staging also copied Hello World. The runtime archives and the nested FreeDOS source archive omit the development example.

| App | First open above baseline |
| --- | ---: |
| Calculator | 4 KiB |
| Sound Mixer | 4 KiB |
| Picture Viewer and PNG decoder | 72 KiB |
| Text Editor | 28 KiB |
| Sound Player and WAV decoder | 24 KiB |
| CD Player | 20 KiB |

The measurements are direct DPMI allocations in DOSBox-X. Final close returned each test to its pre-open baseline after deferred unload. The original five native suites covered the six apps measured above: `test-calc-dxe`, `test-picture-app-dos`, `test-editor-app-dos`, `test-sound-app-dos`, and `test-cd-app-dos`. The host installer and Help suites also passed.

### Public SDK verification

Calculator was built in a separate directory from the SDK ZIP with a clean environment and an independent copy of the Linux DJGPP GCC 12.2.0 toolchain. `make`, `make check`, and `make package` produced `CALC.ZIP` with its manifest, image, and MIT license. The native DOS test host used the extracted bundle and exercised launch, Calculator behavior, and final unload.

ABI 1.0 is the public baseline. Apps built against pre-release SDK revisions need to be rebuilt. The public C runtime imports are exactly `atof`, `memchr`, `snprintf`, `strchr`, `strcmp`, `strcpy`, and `strlen`. The loader accepts an extended descriptor with an unknown trailing field. It rejects a descriptor advertising too little data, an unsupported major or minimum host minor, both image hooks, and a forbidden import even when the import is registered globally with DJGPP. The SDK build checker also rejects the forbidden import and both hook fixtures. The DOS tests checked that rejection preserved focus, scheduled work, and the direct DPMI baseline.

The native SDK fixture also registers a streaming activity and a drive activity before deliberately failing initialization. Finder removes both before unloading the image, preserves an unrelated activity, and accepts both registrations again on each retry.

The ABI 1.0 SDK picker test uses the real Open dialog in DOSBox-X. A third-party fixture retains the selected document during the callback and reads it on a later scheduler pass. The test covers a local file, a ZIP member, and cancellation.

The native SDK shutdown test verifies that a third-party window can veto Quit, a DOS program launch, and DOS Command Shell. Finder leaves the window open on veto and writes neither a session snapshot nor a launcher request. An accepted retry saves the session, and the final close notification carries the shutdown reason.

## Calculator pilot

Calculator registers its menu through the public API. The default `CALC.APP` pin supplies its direct DF row. Its `open` callback raises the existing window and preserves the readout. File > Close, Ctrl+W, and the close box use the host's close path. Calculator has one 100 ms key-flash timer and no document to restore.

### Pilot scope and sequence

Calculator was the first DOS bundle. The pilot introduced the typed SDK, manifest-based discovery, menu pins, deferred unload, and a standalone SDK example. An independent SDK fixture exercised resource lookup, private settings, and scheduled work without adding preferences to Calculator. Later milestones used the same host for documents, saving, display changes, and playback.

### Pilot file map

| Area | Where it lives |
| --- | --- |
| Public SDK and standalone Calculator build | `sdk/finder_app.h`, `sdk/app.mk`, `sdk/calculator.mk`, and `sdk/export.py` |
| Bundle discovery and DXE lifecycle | `src/host/app_catalog.c`, `src/host/app_module.c`, `src/platform/dxe_dos.c`, and `src/platform/plat_memory.c` |
| DF menu, pin settings, and host routing | `src/host/menuutil.c`, `src/host/menubar.c`, `src/host/open.c`, `src/shell/prefs.c`, and `src/apps/settings/settings.c` |
| Calculator provider and manifest | `src/apps/calc/calc.c`, `src/apps/calc/menu.c`, and `src/apps/calc/manifest.ini` |
| DOS bundle staging, release, and installer | `Makefile`, `scripts/run-dosbox.sh`, `scripts/release.py`, and `src/install/files.c` |
| Calculator and native SDK fixtures | `tests/calc_test.c`, `tests/calc_dxe_dos_test.c`, and `tests/calc_sdk/` |

### When Finder can release Calculator

An open call pins the image through window creation. On success, the resident slot holds it until that window is destroyed. Raising the existing window reuses that hold. The destroy notification detaches the window and schedules release. It can run during a close callback or nested UI work, so it only records that the window is gone. The host drains the request once the outer UI dispatch has returned and no open or app call still holds the image.

At that checkpoint, remove Calculator from menu and timer dispatch, restore the appropriate front menu, and clear callback and borrowed-data references before calling app shutdown and `dxe_close`. Cancel the pending flash both on normal close and on forced teardown. Clear the host's window ownership before that slot can be reused. Closing an unrelated window or switching focus away from Calculator keeps it available. A failed window creation follows the same deferred cleanup path with no window reference.

### DOS automated verification

`make test-calc-dxe` builds `CALCTEST.EXE` with DJGPP and stages it with the complete `APPS/CALC.APP/` directory in an isolated headless DOSBox-X guest. The test exercises Finder's app host and UI runtime with the native module image and writes `CALCDXE.OUT` with `RESULT OK` after all assertions pass. The scenarios below include further manual and negative test cases for release verification. [DOS test harness](../tests/calc_dxe_dos_test.c)

| Scenario | Expected DOS evidence |
| --- | --- |
| Idle and first open | Record `plat_block_direct_bytes()` before launch. Browsing `APPS`, menu queries, and wake calls trigger no loads. The first open produces one successful Calculator load, one window with Calculator's menus when front, and a positive increase in direct DPMI bytes. |
| Reopen while running | Enter a value, change focus, and invoke Calculator again. The same window is raised with the same readout. Image load count and direct bytes stay constant. |
| Close during a key flash | Close before the 100 ms flash expires. Direct bytes remain allocated until the outer dispatch returns. After the checkpoint the front menu updates, Calculator contributes no wake deadline, and direct bytes return to the baseline. Reuse the freed slot and service another tick and frame to catch stale references. |
| Open and close repeatedly | Each fresh open starts at `0`. Run at least ten cycles in one guest process and require one successful app load and one matching unload per cycle, with direct bytes returning to baseline after each close. Include direct destruction and an exit drain with the window still open. |
| Load and open failures | Test a missing or invalid `MANIFEST.INI`, an empty `Name`, a bundle with no `MAIN.APP`, a truncated descriptor, an unsupported ABI major or required minor, an image with an initializer or a forbidden import already registered by another DXE, and a full window table. Verify a compatible descriptor can include an unknown optional tail. Confirm incomplete bundles are omitted from launch menus and explain their error on direct open. After each failure the normal Finder menu remains usable, there is no failed app window or pending timer, and direct bytes return to baseline. Repair the bundle or free a window slot and retry in the same process. |
| Independent SDK build | Build and package Calculator from its standalone source with only the SDK and supported toolchain. Extract the ZIP into the test installation and run the [Calculator smoke test](#install-and-smoke-test-the-zip) with the same Finder binary. Install two copies of the SDK test fixture under different bundle names to verify resource lookup and settings isolation across unload and reopen. Change a fixture's display name in `MANIFEST.INI` to check that the next DF opening preserves existing pins. |
| Active app label | Switch focus among the desktop, a folder, Calculator, and an opt-in SDK fixture. Verify the default **DOS-Finder** label, the **Calculator** label with its menus, and the fixture's manifest name in regular `PC8x8`. Switch between two windows with the same menu layout, open a modal dialog, and close the active app. At 640×480, check long labels, menu title hit boxes and pulldown placement, mouse and keyboard navigation, the clock, and dark mode. |
| DF menu and pins | Verify the factory pins for Calculator, CD Player, and Sound Mixer in order. About DOS Finder, Settings, Search, DOS Command Shell, and Quit to DOS stay available after all apps are unpinned. Verify that Alt+F7 opens Search with all converted apps unloaded. Add and reorder a third-party pin, cancel a draft change, and restart to check saved order. Save an empty list and confirm the defaults stay off. Remove and reinstall a pinned image and confirm its row disappears and returns. Open Applications with Picture Viewer or CD Player front, then open that player's own submenu. Newly copied apps appear on the next DF opening. Menu browsing and pin edits cause no app loads. Run `make test-settings` for the preference and draft behavior. |

Check app-specific log entries with `/log` enabled. Include the resolved path, load result and elapsed time, loaded image size, and release outcome at the checkpoint. The direct-byte assertion follows [the existing sound DXE test](../tests/snddxe_dos_test.c). It detects a failed DPMI page release even if teardown ran and logged an unload. Check the DOS link map or unstripped symbols for the absence of Calculator implementation objects in `FINDUI.EXE`. Verify that `CALC.APP\MAIN.APP` exports the shared descriptor and that both release archives include the Calculator image and manifest under `APPS`.

### DOS Finder acceptance check

When interactive verification is requested, start the installed copy with `FINDER.EXE /log` from a different working directory and with no restored app windows. Choose **Settings > Applications > DOS-finder menu**, then **Open Applications Folder**, double-click `CALC.APP`, and calculate `2 + 3 =`. Switch focus to the folder and launch Calculator again from its direct DF pin. Confirm the result stays `5` and the menus follow focus. Close with Ctrl+W, reopen from the submenu, and close with the close box. Quit once with Calculator open. Read `FINDER.LOG` for no app load before launch and one load and release per cycle, including final shutdown. Verify that Finder resolves the image under the installed `APPS` directory.

## Verification gates

- **Build and packaging.** Run `make linux` and `make dos`. Inspect the DOS link map or symbols to verify that converted app implementations have left `FINDUI.EXE`. Inspect both ZIP manifests for complete app bundles and run `make test-install` with nested app resources, upgrade preservation, and missing official payload covered. Build the public SDK example on a clean host with only the documented dependencies.
- **Dispatch and lifetime.** Run `make test-app`, `make test-calc`, `make test-menu`, `make test-ui-handlers`, `make test-session`, and `make test-run-dos` for changes to the corresponding routes. Add focused DOS coverage for missing and incompatible apps, partial open, cancelled close, closing during nested dispatch, multiple windows, and close/reopen with window-slot reuse. Exercise the normal app open and close paths in the harness.
- **Media regressions.** Run `make test-picdxe`, `make test-snddxe`, `make test-picture-info`, `make test-sound-info`, and `make test-mixer` as relevant. Check that Get Info does not cause app or codec loads. Include `make test-cd-dos` if CD routing changes.
- **Memory and responsiveness.** Capture a baseline using the same DPMI host and desktop configuration, with an empty saved session. Compare executable size, free DPMI memory at startup, first-open latency, and memory after the last close. Check both image release and repeated open/close stability. DJGPP heap pages may stay committed, so track the page-backed DXE image separately from heap usage. For scheduler or rendering changes, verify that Finder can repaint and service playback while supported work runs.

### Remaining verification

- **Physical CD drive.** Verify audio-only disc lead-out on real DOS hardware. Check that the last track stops at the end and that closing CD Player stops the drive. The [DOSBox-X disc results](#cd-player-disc-check) cover mixed-mode track advance and close, and record the audio-only lead-out issue seen in the emulator.

## DOS validation results

The pilot passed 148 checks in DOSBox-X with a Calculator package built outside the Finder checkout. It returned 4,096 bytes of directly allocated DPMI memory on every close over ten open and close cycles. The production `FINDER.EXE` also loaded that bundle from a different DOS working directory. Both DOS release ZIPs contained the Calculator image and manifest, and the existing sound and picture module suites passed.

The results below include the original ABI probe, the current DOS save and playback regressions, and the limits of emulator coverage.

### ABI and imports

In the original scratch probe with DJGPP GCC 12.2.0, the `DfAppApiV1` descriptor occupied 44 bytes. The first and last callback pointers were at byte offsets 12 and 40. The probe exported `_finder_app_v1` and exercised `init`, `open`, and `shutdown` in DOSBox-X. The pilot header and its DOS compile-time layout assertions are the reference for app authors. [Public SDK header](../sdk/finder_app.h)

The public SDK import allowlist contains `atof`, `memchr`, `snprintf`, `strchr`, `strcmp`, `strcpy`, and `strlen`. The standalone build checks the module's actual imports against that list. The native suite exercises `DfAppWorkEvent` scheduling and rejects an incompatible ABI. The public SDK verification above records the descriptor and image rejection results. [Import allowlist](../src/host/app_imports.h)

### Save recovery on DOS

Fault injection before the shared save transaction exposed three failures in the original direct-write editor.

| Injected error | Behavior before the shared save transaction |
| --- | --- |
| Local write fails after the first byte | Save reported failure and kept the editor dirty. The original three-byte file was replaced by the one byte written before the failure. |
| Local `fclose` reports an I/O error | Save reported success and cleared the editor's dirty flag. |
| Write of the replacement ZIP member fails | Save reported failure and kept the editor dirty. The destination member became empty. Its sibling member was unchanged. |

The native DOS save suite covers write, close, ZIP member, publish, and rollback failures. A failed rollback keeps a named recovery copy. The suite also fills the document-handle table and verifies that a local file and a writable ZIP archive both keep their original bytes when Save cannot reserve a result handle. The editor keeps its source, dirty text, and saved undo position. A publish failure releases the reserved handle so the editor can retry the save.

### Playback during modal dialogs and the screensaver

An instrumented build ran through `FINDER.EXE` in DOSBox-X with an emulated Sound Blaster 16 and **Continue playing out of focus** enabled. With the WAV decoder DXE loaded, the existing alert loop submitted 35 PCM periods over about 1.5 seconds and the screensaver branch submitted 66 over about 2.9 seconds. Playback was still active after both phases. Finder's log reported zero skipped periods and zero late refills for that run.

A later `make test-audio-dos` in DOSBox-X returned `RESULT OK` before the Sound Player bundle was introduced. `AUDTEST.EXE` does not run the Finder scheduler. The queue-growth case waits 110 ms, then 310 ms. Its SB16 summary was `late refills=2, max overdue=3 periods, queue=2 to 6 of 6 periods`. The following stream logged `late refills=0` and `queue=6 to 6 of 6 periods`. Those counts are the audio backend recovering from the two injected stalls. Other runs have failed the queue-limit or post-stall submission assertion. At that stage the backend test covered the queue independently of Finder. The native Sound Player bundle test now covers scheduled PCM writes during a Finder alert, the player's deferred Open picker, and the active screensaver. CD playback has its own integration check with a mounted audio image. See [CD Player disc check](#cd-player-disc-check).

### CD Player disc check

`make test-cd-app-dos` mounts a generated mixed-mode CD image in DOSBox-X with two audio tracks followed by a data track. Finder advances from track 1 to track 2 during an alert, continues playing through the screensaver, and stops at the last playable track. Closing during playback stops the emulated drive and releases 20 KiB of DPMI memory. The app can then reload and play again.

With an audio-only image, DOSBox-X kept reporting a busy drive with its position stuck near lead-out. The mixed-mode image places the last audio boundary before lead-out. Physical drive playback and lead-out behavior remain unverified. The separate `make test-cd-dos` and `make test-volume-dos` suites exercise mocked MSCDEX transport and volume queries.
