# DOS Finder app SDK

The public app ABI is **1.1**. It adds Finder menu selection, context Help,
and document session restore. Finder accepts compatible ABI 1.0 app
descriptors. The standalone Calculator example requires ABI 1.1.
The SDK and Calculator example use the [MIT license](LICENSE.TXT).

## Build and install Calculator

Install GNU Make, Python 3, and Linux-hosted DJGPP GCC 12.2.0. See
[Toolchain](TOOLCHAIN.md) for the tested distribution and checksum.

Unzip the SDK and run these commands from its `calculator` directory:

```sh
export SDK_DIR="$(cd .. && pwd)"
export DJGPP_ROOT=/opt/djgpp
make
make check
make package
```

You can move the Calculator project elsewhere and set `SDK_DIR` to the unpacked
SDK directory. The build uses the exported SDK and DJGPP toolchain.

Extract `dist/CALC.ZIP` into the installed Finder's `APPS` directory. The
archive already contains the `CALC.APP` directory. Launch Calculator from
**DF > Applications**. Use a test installation when replacing the bundled
Calculator.

## Create an app

Give the app a unique DOS 8.3 identifier and use it for `APP_ID` in the
Makefile. List the C sources in `APP_SOURCES` and the input manifest in
`APP_MANIFEST`. Set `[App]` `Name` in the manifest to the name Finder should
show. `MenuBarLabel=App` asks Finder to use that name beside DF when menu bar
titles are enabled. List additional resources in `APP_FILES` using relative
DOS 8.3 paths. The SDK stages them next to `MAIN.APP` and `MANIFEST.INI`.

Include [finder_app.h](finder_app.h) and export the constant
`finder_app_v1` descriptor. Set its size to `sizeof(DfAppApiV1)`, its major to
`DF_APP_ABI_MAJOR`, and its minimum host minor to `DF_APP_ABI_MINOR` when
targeting this SDK. Provide `init`, `open`, and `shutdown`. Optional callback
slots can be zero. `init` receives the host table and app handle. `open`
handles the launch request and typically creates or raises a window.
`loop` runs scheduled work. Keep each call short and use `schedule_work` to
rearm it. Release app state in `shutdown`.

An optional `can_close` callback receives `DF_APP_CLOSE_USER` when the
user closes a window, or `DF_APP_CLOSE_SHUTDOWN` before Quit or a DOS
program handoff. Return `DF_APP_CLOSE_CANCEL` to keep Finder and its
windows open. Finder asks before saving the session or queuing the DOS
program. Release window state in `closed` after Finder commits to closing
the window.

Finder owns windows, menus, and the host table. Event payloads and buffers
passed into a callback are borrowed for that call. Retain a document handle
before keeping it after `open` returns, then release it when finished.
Close readers and resources after use. Commit settings when they should
survive a restart. Work and event records use their size fields to describe
the available data.

App images execute in Finder's DOS process. The host checks descriptor sizes
and versions before calling the app. A compatible descriptor can extend the
known structure at the end. New SDK revisions append fields to sized records
and use one host minor for compatible additions in a Finder release cycle.
The original field offsets and status codes remain part of the ABI.

## Use the Finder menu bar

Finder always supplies DF. Apps can add their own menus to the shared bar.
With host ABI 1.1, an app can call `window_use_finder_menu(app, window)` on
an owned window to keep Finder’s menus while that window is active.
Sound Mixer uses this option. `MenuBarLabel` still controls the title
independently. Check `host->abi_minor` and `host->size` before using
appended services, including when targeting development builds.

## Choose a context Help topic

Host ABI 1.1 adds `window_set_help_topic(app, window, topic)`. Pass the
filename of an existing topic in Finder's `HELP.ZIP`, such as `calc.md`.
Finder opens that topic when the user requests context Help from the
owned window. Pass NULL to clear the association. An unknown topic
returns an error and preserves the current association. Check the host
minor and table size when targeting older hosts as well.

## Open a file from a picker

Call `dialog_request` with `DF_APP_DIALOG_OPEN`, an owned window, and a
token. Finder opens the picker after the callback returns and sends
`DF_APP_EVENT_DIALOG` back to that window. In the event, check
`payload_size` and `DfAppDialogEvent.size` before reading the result.

A `result` of 1 provides a borrowed `document`. Use `document_info` and
`document_open_read` for the selection, including ZIP members. If you need
the document after the event callback, call `document_retain` before
returning and match it with `document_release` when done. Cancellation
returns 0. Failure to create a handle returns `DF_APP_ERROR`. Both leave
`document` zero.

The event also provides the selected Finder path in `path`.

## Restore open documents

On host ABI 1.1, call `session_enable(app)` from `init`. When a window
opens a local document, call `window_set_session(app, window, document, state)`.
Finder copies the logical location and up to `DF_APP_SESSION_STATE_MAX`
printable ASCII characters. Use a nonempty string and include a version
for any app-specific format. Pass document zero to update only the state,
or pass NULL state to clear the window's registration.

Finder records the registered windows when **Remember open windows** is
enabled. A successful local rename or move updates the registered path.
An app with an event callback receives `DF_APP_EVENT_DOCUMENT_MOVED` with
a borrowed `DfAppDocumentMove` containing the old and new paths.

Finder restores a window through its original installed bundle. The
`open` request has reason `DF_APP_LAUNCH_RESTORE`, a borrowed document,
and `saved_state`. Check the request size before reading the new field.
Validate the state before creating or changing a window and return
`DF_APP_ERROR` for unsupported data. Register the resulting window again
if it should be saved in future sessions. Finder applies the saved
placement after `open` succeeds.

## Sound card ownership

Call `audio_open` with your own app handle and a writable period output.
The first successful open gives that app exclusive playback control.
A failed open leaves the device free. A second open, even by the owner,
returns `DF_APP_AUDIO_BUSY` (3) and zero frames. Report the conflict and
let the user retry. Older hosts may lack ownership checks despite using
the same table layout.

Pause retains ownership. Release the card with `audio_close` or
`audio_silence` before reopening or changing format. The host releases
the card on unload, including failed initialization. Other apps get zero
from `audio_ready`, a negative result from `audio_write` and `audio_drain`,
and no effect from playback controls. There is no automatic handoff.
DOS MIDI shares the same reservation. Mixer levels and CD transport
are independent.

## Imports and image checks

The [public allowlist](imports.h) lists the available C runtime imports.
DXE names carry a leading underscore. Use the host table for Finder
services.

The Finder heap imports `malloc`, `calloc`, `realloc`, and `free`
charge private allocations to the calling app in Finder's memory meter.
Keep these pointers private to the app and release them through the
matching imports. Finder reclaims any remaining blocks after the app
unloads. A bundle using these imports requires a Finder version that
exports them.

`make check` verifies the export, imports, dependencies, hooks, relative
relocations, and bundle paths. `make package` runs that check before writing the
ZIP. The loader independently checks the image and ABI at launch. Export only
`_finder_app_v1` and use the descriptor lifecycle for initialization and cleanup.
