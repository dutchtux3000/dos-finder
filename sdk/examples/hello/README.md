# Hello World

Run `make dos` from the Finder checkout to build and check
`build/dos/dev-apps/HELLO.APP` with the public SDK. To build just the example,
run `make dev-hello`.

`make run-dosbox` automatically copies the bundle into `dosroot/C/APPS`.
For a separate DOS test installation, copy it into `APPS` beside
`FINDER.EXE`. Choose
**DF > Applications > Hello World** to display the greeting. Choosing it
again raises the existing window. Close it with the close box or
**File > Close** (Ctrl+W).

The release build skips this example. The release archives and exported SDK
omit it.
