# DOS Finder app SDK

The public app ABI is **1.0**. It includes picker document handles.
Finder, the bundled apps, and the standalone Calculator example target this
version. Rebuild apps made with the pre-release SDK against this SDK. The
SDK and Calculator example use the [MIT license](LICENSE.TXT).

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
and use a higher host minor when adding services. The original field offsets
and status codes remain part of the ABI.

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
