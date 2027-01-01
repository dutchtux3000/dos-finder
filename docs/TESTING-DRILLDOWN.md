# Testing DOS Finder

Drilldown, 2026-12-12. This document records the current test suite and
proposes a testing policy. The inventory, prerequisite checks and Linux
and DOS suites are available. The DOS runners share execution and reporting.
The [testing and completion rules](../AGENTS.md#testing-and-completion) apply. [AGENTS.md](../AGENTS.md) and the
[UI agent contract](UI-AGENT-CONTRACT.md) remain in effect.

Start with the [refactor checklist](#refactor-checklist).

## Recommendation

Keep Linux as the fast development environment. Use native DOS tests for
production behavior and exercise the shipped application for important
user workflows. Track which features have DOS coverage. Counting targets
alone cannot tell us whether a user can complete a task.

Start with a single test entry point, a reliable definition of a passing
DOS run and a small pilot using the real Finder launcher.

## What exists today

The root [Makefile](../Makefile) includes [tests/tests.mk](../tests/tests.mk),
which defines 55 individual targets. The regular suites cover 33 Linux
targets and 18 native DOS targets. Four MCP targets are opt-in. The [tests directory](../tests)
contains 65 tracked C files, including helpers. A target can build several
programs, run a program in multiple modes or depend on another test.
For example, `test-editor` depends on `test-save`, and `test-install`
runs both copy rules and wizard tests. Each program runs its cases together.

The table omits the common `test-` prefix. Run an individual target with
`make test-editor`, for example. A dash means no dedicated target was
identified. Other tests may still exercise that area.

| Area | Linux | DOSBox |
| --- | --- | --- |
| Filesystem and drives | fs | volume-dos, rescan-dos |
| Archives | zip | zip-lfn |
| Documents and saving | document, save | save-dos |
| File associations | assoc | — |
| Finder commands | app, activity | — |
| Folder windows | folder-state, folder-place | — |
| Application launching | run | run-dos |
| Sessions | session | — |
| Application memory | app-memory | app-memory-dos |
| Editor | editor, editor-view | editor-app-dos, editor-pilot (opt-in) |
| Calculator and SDK | calc | calc-dxe |
| Pictures | picture, picture-info | picdxe, picture-app-dos |
| Sound | audio, sound-info | audio-dos, snddxe, sound-app-dos |
| CD player | — | cd-dos, cd-app-dos |
| Mixer | mixer | — |
| Settings | settings | — |
| Help | help, help-ui | — |
| Installer | install | — |
| UI toolkit and file UI | ui-controls, ui-handlers, menu, damage, progress, fileui | — |
| Gallery | gallery | — |
| Platform and keyboard | platform, plat | platform-dos, kbd |
| Networking | — | ftp-dos |
| End-to-end workflows (opt-in) | — | smoke, workflows, ui-regression |

### Why so many Make targets?

In Node or PHP, a package script often calls a test runner that discovers
test files. C projects often use Make to build separate test executables
because each needs its own compiler, objects, libraries and sometimes
mocked functions. Finder also cross-compiles for DOS. A filesystem test
can run without graphics, while a DOS editor test needs DJGPP, MGRX, an
application bundle and a guest filesystem.

Keep individual targets for debugging. Give developers one command like
`npm test` or `composer test` for routine use. The test recipes, fixture rules and test-only
source lists now live in `tests/tests.mk`. Add new test targets there with
a matching `.PHONY` declaration. The root Makefile still owns shared build
rules, the interactive gallery and cleanup. Run tests from the repository
root with the existing commands. The default `make` still builds Linux.

### Strengths to keep

- [Saving](../tests/save_test.c), [memory](../tests/app_memory_test.c),
  [picture decoding](../tests/picture_test.c) and
  [platform backends](../tests/platform_backend_test.c) already share
  sources across Linux and DOS. Reuse assertions where behavior matches.
- Existing fixtures include generated archives, a CD image, malformed
  application bundles, missing modules and a local FTP/FTPS server.
- Most DOS tests already run headlessly. Native app tests initialize
  graphics and exercise real application code. Some tests use mocked
  interrupts or injected input. Record that distinction in coverage reports.

### Gaps and risks

- The [release workflow](../.github/workflows/release.yml) builds and checks
  packages. No separate automated suite workflow was found.
- [Launcher tests](../tests/launch_worker.c) use a substitute UI worker.
  Native app tests link Finder components into test programs. The
  [MCP workflows](#running-dos-workflows) exercise the real launcher.
  Physical keyboard interrupts, CD playback and networking remain outside
  those workflows.
- DOS reports cover launched runners. Linux results and compiler failures
  before a runner starts remain in Make output. The suite exit status is
  still required when evaluating the whole build.

## Current DOSBox runners

All six scripts use [dos-test.sh](../scripts/dos-test.sh) for fresh guest
directories, DOS batch status, emulator launch, timeouts and reporting.
The keyboard runner now uses a unique build/kbd-test-* directory and
requests access to that directory instead of the full host filesystem.
The FTP runner archives each batch, status and result file before starting
the next mode. Its log and file checks are part of the mode result.


| Script | Emulator | Special behavior |
| --- | --- | --- |
| [Platform](../scripts/run-platform-test.sh) | DOSBox-X | 13 targets, optional arguments, companions, fixtures and CD mount |
| [Power handoff](../scripts/run-power-test.sh) | DOSBox-X | Launcher scratch cleanup, manual power-off, flush failure and reboot retry with replaced hardware calls |
| [ZIP](../scripts/run-zip-lfn-test.sh) | DOSBox-X | DOS 7.1, LFN enabled, then DJGPP LFN disabled, two reports |
| [Sound](../scripts/run-snddxe-test.sh) | DOSBox-X | Decoder modules and guest report |
| [Rescan](../scripts/run-rescan-test.sh) | DOSBox-X | Host adds a file after guest readiness |

For a physical power check, start FINDER.EXE on a DOS test drive. Open an
unsaved text document and choose **Special > Reboot**. Cancel the document
prompt and verify that the desktop and document are still open. Repeat,
save the document, and verify a fresh DOS boot. Then choose **Special >
Shut Down** and verify that the machine turns off. On a machine without
software power-off, verify that the black graphical screen stays up,
Escape does nothing, and R reboots. Repeat the progress and fallback
screen checks at 640x480 and at the machine's usual Finder resolution.
| [Keyboard](../scripts/run-kbd-test.sh) | Staging | Display access and injected interrupt checks |
| [FTP](../scripts/run-ftp-test.sh) | Staging | NE2000 driver, local FTP, FTPS, HTTP(S) and WebSocket (WS/WSS) fixtures with PRP negotiation and navigation, including certificate validity with the saved time zone |

At inventory time the host had Flatpak DOSBox-X 2026.12.01 and DOSBox
Staging 0.83.1. Neither dosbox-automation nor dosbox-mcp was found on
PATH. No DOSBox MCP connection was available. These observations describe
one machine.

## Running suites

The suite commands validate the inventory and pass the selection to a
single Make invocation. Independent targets continue after a failure.
The command fails if the selection is empty or any target fails. DOS
targets run serially to avoid conflicts between emulator sessions.
Plain `make` still builds Finder for Linux.

| Command | Selection | First baseline |
| --- | --- | --- |
| `make test` | Linux unit targets | 13 passed in 6 s |
| `make test-linux` | All Linux targets | 33 passed in 66 s |
| `make test-dos` | Regular native DOS targets | 18 reported passing in 195 s |

### Full local runs

Both commands explicitly drive Finder and the installer. Prepare the host
and DOS toolchains, DOSBox-X, Staging and the [MCP prerequisites](#running-the-editor-pilot)
first. Allow local loopback for MCP and the FTP fixture.

- `make test-all` runs the infrastructure checks and selects all 55 targets
  in manifest order. That includes 33 Linux targets, 18 regular DOS targets
  and four MCP targets, including the ten-run editor pilot. One serial
  submake shares prerequisites and continues independent tests after a failure.
- `make test-release` runs `test-all` first. Only after success does it
  invoke the existing local `make release` build. This requires a Git checkout
  and network access to fetch the CA bundle. It refreshes the standalone
  and FreeDOS ZIPs under `build/`. A failed suite leaves earlier ZIPs in
  place. Check the command's exit status before using those files.

Use `make test-report` for DOS results and retain the Make output for the
other checks. Neither command publishes anything. Running tests against
the packaged files is future work under 8.5.

See [testing follow-ups](TESTING-FINDINGS.md) for reproduction and closure checks.

The original DOS runners reported success. DOSBox-X logged a directory
cache reset during the ZIP test (FindFirst/Next slots full). Both filename
modes reported RESULT OK. The reset also appeared during Step 4, before
the short-name batch started. The [investigation](TESTING-ZIP-CACHE.md)
isolated search-slot exhaustion. Finder now keeps callbacks outside directory
searches and checks item counts per source. Keep DOSBox-X for LFN coverage.
The host checks the entire recursive copy even when the guest reports success.

The 2026-12-12 measurements include compilation with existing dependencies
and build artifacts. Linux ran with CCACHE_DISABLE=1. The Linux and DOS
runs overlapped, so these are approximate wall times. The fast suite also
passed with only host tools on PATH. An intentional compiler failure
confirmed that the aggregate command returns a nonzero status.

`make test-doctor` checks both platforms without starting DOSBox. It
initially reported missing NASM. The [local NASM bootstrap](TESTING-NASM.md)
resolved that failure. All 23 checks passed on the fresh build.
The doctor runs separately so missing DOS prerequisites do not block
Linux checks.

## Reading DOS results

Run `make test-report` after a DOS test or `make test-dos`. It shows the
latest Make invocation that started a DOS runner, grouped by target and
mode. Each record includes elapsed time and the guest directory. A failed
record identifies the phase (setup, emulator, guest or host) and exit
status. The command returns nonzero for failed, timed out, blocked or
unfinished modes. A stopped run can leave a RUNNING record.

The [report command](../scripts/dos-report.py) writes summary.json and
junit.xml in build/test-reports/<run-id>/. These summaries cover recorded
modes only. Run the command after Make exits to include every mode. A
failure before any runner starts leaves the previous report in place.
Keep the Make log alongside the summaries. Guest directories may contain
local fixture keys and should stay private.

## Proposed additional commands

| Proposed command | Purpose |
| --- | --- |
| make test-linux-integration | Linux component and headless UI checks |

## Feature groups

Use `make test-list GROUP=editor` to preview a selection, then run
`make test-group GROUP=editor`. The current editor group covers four Linux
targets (editor, editor-view, save and app-memory) and three native targets
(editor-app-dos, save-dos and app-memory-dos). Combine groups with
`make test-group GROUP='editor documents'`. The inventory selects exact
group names, rejects unknown names and passes the union to one serial
Make invocation so shared prerequisites run once.

A selected group can cover just one platform. Check the preview and add
any missing tests required for the change. The group runs independent
targets after a failure, prints INCOMPLETE and exits nonzero if any
required target fails. Check the Make log for build and Linux results
and `make test-report` for DOS modes from the same run.

## Maintaining the inventory

Run `make test-list` to validate and display [manifest.csv](../tests/manifest.csv)
without compiling or launching anything. Add one row per individual target
in [tests.mk](../tests/tests.mk). The target name is its ID. Use spaces to
separate groups, extra prerequisites and report names. The fast suite
selects Linux rows at the unit level.
Group selection uses the space-separated names in the groups column.

DOS timeouts are in seconds per emulator invocation. Report names can
repeat across separate runs of a target. The runner scripts still control
those settings. Make owns build dependencies. Run
`python3 tests/test_inventory.py` to check the validator.

## Test creation rules

1. For a bug, reproduce it, add a regression case and demonstrate failure
   before the fix where practical. Verify the fix and related cases.
2. For a feature, cover normal use, relevant boundaries, failure and
   recovery. For refactoring, run the affected groups and preserve behavior.
3. Exercise portable logic on Linux. Run DOS-sensitive behavior in a
   native DJGPP test. A successful cross-compile only verifies the build.
4. Give each user-facing feature DOS acceptance coverage. Extend an
   existing scenario when possible. Use real launcher and input tests for
   changes to startup, interaction, application handoff and shutdown.
5. Verify observable outcomes, including cleanup. If automation is
   impractical, record the gap and a reproducible manual check.
6. Register each new test, isolate its data and make it independently
   runnable. Avoid dependencies on earlier runs, developer files or
   external services. Use local fixtures for networking.
7. Keep the existing UI verification checklist. Driving Finder or the
   gallery still requires a user request under the current repository
   rules. Resolve the scope of unattended scenario execution explicitly
   before enabling it for agents.

| Change | Minimum relevant assertions |
| --- | --- |
| File operation | Contents, names, cancellation, failure, original data preserved |
| UI control | Pixels, hit bounds, focus, disabled state, keyboard and callers |
| Application or module | Load, command routing, missing or invalid module, unload |
| Memory | Failure path, ownership, shared references and release |
| Configuration | Defaults, invalid input, save, restart and reload |
| DOS services | Real guest execution, clearly identified mocks and hardware limits |
| Help or installer | Relevant content, navigation or wizard checks |

## Platform runner verification

The [platform runner](../scripts/run-platform-test.sh) rejects staged
reports, checks DOS ERRORLEVEL immediately after the executable returns
and requires a clean emulator exit. [Report validation](../scripts/check-dos-result.py)
requires START and DONE in the batch status file and one final RESULT OK
line per report. FTP modes use their own expected success lines. Timeout and emulator errors take precedence over guest output.
Inspect the guest directory printed on failure.

Run `make check-test-tools` for the inventory and simulated runner tests.
`make test`, `make test-linux` and both full local runs include them. A native DOS probe
that wrote RESULT OK and returned 7 also failed as expected. Of the 13
platform targets, 12 passed and test-audio-dos failed intermittently
with both runner versions. The [audio timing fix](TESTING-SB16.md#fix-and-verification)
subsequently passed ten consecutive DOSBox-X runs.

## Consistent DOS execution

Share the process and reporting code. Preserve specialized setup for
networking, rescan synchronization, CD images and filename modes.

1. Check prerequisites and build exact binaries. Create a fresh directory
   under build/ for Flatpak visibility. Stage only required files. Never
   mount the developer's normal dosroot/C as the test drive.
2. Generate a known profile. Record emulator version, CPU settings,
   memory, display, DOS version, LFN mode, devices and relevant environment.
   Use bounded waits for observable readiness.
3. Launch with a timeout. Capture emulator status and log. Have the guest
   batch wrapper record start, program success or failure and completion.
   Check DOS ERRORLEVEL immediately after the test program returns.
4. Require fresh reports for every expected mode. Preserve RESULT OK for
   compatibility. Reject missing, conflicting, truncated or failing reports.
   Verify the host-side outcomes and expected emulator shutdown separately.
5. Emit a summary plus JSON and JUnit XML with ID, profile, duration,
   status, assertion counts where available and artifact locations. Keep
   failure logs, configuration and relevant fixtures without secrets.
   Clean successful scratch directories according to a retention policy.

Use PASS, FAIL, BLOCKED, SKIPPED and TIMEOUT. Only PASS satisfies a
required check. Return a nonzero suite status when required evidence is
missing. Test the runner itself with a successful guest, a failing guest,
a stale report, a missing second report, an emulator failure and a guest
that prints success before hanging.

## DOSBox MCP feasibility

[dosbox-mcp](https://github.com/dosbox-automation/dosbox-mcp) bridges an
MCP client to a compatible emulator over a local REST API. Its reference
implementation is [dosbox-automation](https://github.com/dosbox-automation/dosbox-automation),
a separate emulator derived from Staging. The bridge requires Python
3.11 or newer. Check the [protocol](https://github.com/dosbox-automation/dosbox-mcp/blob/main/PROTOCOL.md)
before assuming compatibility with other builds.

Use MCP for interactive investigation and scenario development. Commit
repeatable scenarios that a normal Python runner can execute through the
same emulator API without an AI model. Keep DOSBox-X and Staging for
their existing workloads until equivalent behavior is demonstrated.
Use loopback, token authentication and a mount allowlist limited to test
directories. Keep tokens out of reports.

The bridge supports session control, keyboard and mouse input, framebuffer
capture, text-mode reads, video, Lua and memory inspection. Text-mode
reads can check the DOS prompt. Finder draws graphics, so verify its UI
with frame regions and independent evidence such as saved bytes.
An API call that sends a key only proves that input was requested.

### Running the editor pilot

This explicitly drives Finder. Agents run it only at the user's request.
The regular `make test-dos` suite and `GROUP=editor` exclude it.

On Linux x86-64, use a working DOS toolchain and Python 3.11 or newer
with venv and pip. Setup needs network access. The run needs local
loopback sockets and works without a graphical session.

```sh
make bootstrap-automation
make test-editor-pilot
make test-report
```

For a single diagnostic run use `make test-group GROUP=editor-pilot PILOT_RUNS=1`.
Setup verifies the [0.85.1 emulator archive](https://github.com/dosbox-automation/dosbox-automation/releases/tag/v0.85.1)
against scripts/pins.txt and installs dosbox-mcp 0.2.4, MCP SDK 2.3.0
and Pillow 12.3.0 under build/automation. These development tools stay
out of the release archives. No global MCP registration is needed.

[The pilot](../tests/editor_pilot.py) starts a new headless emulator
and a local MCP client and server for each run. Each guest has its own
C drive, primary configuration, ephemeral port and token file. The
mount allowlist names the staged drive. The first-use guide is marked
seen so this exercises a returning user's desktop.

1. Launch FINDER.EXE with logging. Wait for the 640x480 desktop and
   the document icon below drives C, Y and Z. The mouse starts at
   (320, 240). Move by (279, -5) and double-click NOTE.TXT.
2. Check the EDITOR.APP open result and window. Type `pilot` followed
   by a space. Wait for the modified title and the original text to
   move six cells. Sending overlapping sequences can return HTTP 409.
3. Press Ctrl+S. Verify the clean title and exact bytes
   `pilot sample\r\n`. Press Ctrl+W and verify module unload.
4. Press Ctrl+Q, wait for the confirmation and press Enter. Require
   DOS ERRORLEVEL zero, the DOS prompt, launcher UI result zero, unchanged
   saved bytes and successful emulator shutdown.

Each run has a 90-second limit. Inspect results.json and run-* under
build/editor-pilot-*/ for the seven PNG checkpoints, Finder log, emulator
log and fixture files. Failures record the phase and elapsed time. The
runner continues through the requested trials and fails if any trial fails.

### Qualification results

On 2026-12-12 all ten fresh guests passed in 53.116 seconds total
(5.174 to 5.443 seconds per guest, excluding the build). Each produced
six 640x480 graphics frames and one 720x400 DOS text frame. Logs confirmed
VESA graphics, the editor MAIN.APP module load and unload, and clean
launcher exit. The DOS protected-mode runtime worked for this workflow.

Before qualification, the sandbox blocked the API socket. Early attempts
also exposed an MCP SDK field mismatch and an overly strict white-pixel
check on the shaded icon. The runner now checks the icon's brightness
and waits for the trailing space before saving. These development probes
are separate from the ten consecutive runs.

Keep DOSBox-X and Staging for existing tests. The pilot qualifies this
editor workflow with the pinned emulator and desktop layout. It does
not qualify other resolutions, physical keyboard interrupts, long
filenames, independent codec DXEs, CD, sound or networking.

### Running DOS workflows

Use the [pilot prerequisites](#running-the-editor-pilot) and run
`make bootstrap-automation` once. Each target explicitly drives the UI.
The normal Linux and native DOS suites remain independent of MCP.

| Command | Checks |
| --- | --- |
| `make test-smoke` | Navigate C, create, rename, enter and delete a folder, copy and move binary data, edit and save text, close and quit |
| `make test-workflows` | Browse a ZIP and check extracted bytes, change a setting and restart Finder, move and resize a window, render a BMP, pause/resume/stop WAV playback and compare installed runtime files |
| `make test-ui-regression` | Compare three desktops and verify ten successive editor closes release the same positive number of direct bytes |
| `make test-editor-pilot` | Repeat the editor save workflow in ten fresh guests |

Run all three new groups in order with one report.

```sh
make test-group GROUP='smoke workflows ui-regression'
make test-report
```

[The scenarios](../tests/smoke.py) use a fresh drive per scenario, a
90-second deadline, and the same DOS exit and reporting checks as the
pilot. Settings restarts inside the same guest. The installer runs
INSTALL.EXE and compares files under C:\FINDER against its source.
Sound uses dummy audio and checks the controls and SB16 log. The memory
check measures editor module release only. Keep `make test-app-memory-dos`
for allocation ownership and shared resources.

Desktop comparisons use 8-bit VESA at 640x480, 800x600 and 1024x768.
The emulator fell back to 640x480 for an 800x600 4-bit request.
Compare the captured dimensions and RGB pixels, ignoring only the clock.
Inspect 01-desktop.png, expected.png and difference.png in the scenario
directory. Review intentional UI changes before replacing the corresponding
[reference captures](../tests/fixtures). Other UI workflows assume 640x480,
the pinned emulator, three drive icons and a centered initial pointer.

To check failure detection, pass the three successful run directories
printed by Make in the order below. Replace each placeholder with its run ID.

```sh
build/automation/venv/bin/python tests/check_workflows.py \
    build/smoke-ID build/workflows-ID build/ui-regression-ID
```

The checker replays final assertions on temporary copies, then alters
one outcome per scenario and requires rejection. This checks the saved
evidence. Only a live run exercises input timing and intermediate frames.

### Workflow priorities

| Priority | Workflows |
| --- | --- |
| P0 | Start and quit, navigate drives, create/rename/delete folders, copy/move files, edit/save, open/close an app |
| P1 | ZIP browsing and extraction, settings persistence, move/resize windows, picture viewer, sound controls, installer |
| P2 | Multi-resolution visual comparisons and repeated open/close memory checks |

## Definition of done

- [ ] Behavior and regression coverage are documented and registered.
- [ ] Relevant Linux and native DOS checks pass.
- [ ] Applicable shipped application workflows pass.
- [ ] Required builds, formatting and relevant Help checks pass.
- [ ] Report exact tests run, outcomes, missing coverage and artifact paths.
- [ ] No mandatory test is skipped, blocked or timed out.
- [ ] Update user documentation and move completed backlog entries under Done.

## Refactor checklist

Pick the first unchecked step. Keep each change independently reviewable.
Record the checks run and any blockers before marking a step complete.

- [x] **0. Separate the recipes.** Moved all 51 targets to `tests/tests.mk`.
  Make dry runs matched. Filesystem, installer, gallery and Help tests passed.
- [x] **1. Register the suite.** Verified that `make test-list` lists each
  of the 33 Linux and 18 DOS targets once. Validator tests cover missing,
  duplicate and stale entries, missing emulator and listing exclusion.
- [x] **2. Establish the baseline.** Ran all four commands and verified
  the fast suite without DOSBox. See [running suites](#running-suites)
  for timings, the missing NASM prerequisite and the ZIP diagnostic.
- [x] **3. Fix DOS result handling.** The platform runner passed success,
  timeout after RESULT OK, missing report and failed guest checks.
  See [verification](#platform-runner-verification) for the native results.
- [x] **4. Migrate the other runners.** Sound, rescan, keyboard, both ZIP
  modes and all 14 FTP modes passed with their existing fixtures. The
  full DOS run passed 18 targets across 35 modes. JSON and JUnit results
  matched. All 18 infrastructure checks and 13 fast Linux targets passed.
  Simulated failures identified the missing short-name report and a rescan host
  assertion in [DOS results](#reading-dos-results).
- [x] **5. Apply completion rules.** Updated AGENTS.md. All seven editor
  targets passed. Simulating missing Flatpak produced three BLOCKED DOS
  modes and a nonzero INCOMPLETE group result. The 22 infrastructure
  checks passed, including group selection and blocked execution.
- [x] **6. Pilot DOSBox automation.** All ten isolated editor workflows
  verified exact saved bytes and clean return to DOS. See the
  [qualification results](#qualification-results) and opt-in instructions.
- [x] **7. Expand DOS coverage.** All 13 [DOS workflows](#running-dos-workflows)
  passed together on 2026-12-12 in 80.789 seconds of guest runs. JSON and
  JUnit both recorded 13 passes. Each scenario rejected an intentionally
  wrong outcome on a temporary copy. Linux unit tests and all 24 test-tool
  checks passed.

### Step 8 — Local commands and future automation

- [ ] **8.1. Unify local commands.** See [full local runs](#full-local-runs).
  Both commands are implemented. All 26 infrastructure checks passed,
  including simulated suite and packaging failures. On 2026-12-12,
  `make test-release` ran all 55 targets. The [DOS audio timing issue](TESTING-FINDINGS.md)
  failed two underrun assertions. The other 54 targets passed, including
  all MCP scenarios. Make returned 2 and skipped packaging. The DOS report
  recorded 57 of 58 modes passing. A clean full run is still outstanding.

Steps 8.2–8.6 are proposals only. No CI jobs, schedules, artifact uploads,
package acceptance checks or publication gates are part of 8.1.

- [ ] **8.2. Linux CI.** On pushes and pull requests, provision a clean
  runner, build Linux, run the formatting check and Linux tests, and
  report failures on the commit.
- [ ] **8.3. DOSBox CI.** Verify DJGPP, Flatpak DOSBox-X, Staging and
  headless MCP on a runner. Run native DOS tests and smoke on pull
  requests. Reserve extended workflows and visual checks for nightly
  and manual runs. Exercise the full suite before releases.
- [ ] **8.4. Reports and artifacts.** Retain Linux and DOS logs, JSON,
  JUnit, timings and failure details even on failed runs. Include relevant
  screenshots and visual differences. Exclude credentials and fixture keys.
  Verify missing dependencies, timeouts and unfinished checks fail the job.
- [ ] **8.5. Package acceptance.** Extend `test-release` to extract the
  actual archives into isolated directories, verify required files, launch
  the packaged FINDER.EXE and run essential workflows. Check the FreeDOS
  layout and installer and reuse the SDK example build check.
- [ ] **8.6. Release protection.** Require passing checks before publishing
  the tested archives, preserve diagnostics on failure and document the
  completion rules. Keep release publishing manual via `workflow_dispatch`.
