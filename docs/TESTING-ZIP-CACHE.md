# DOSBox-X directory cache reset during ZIP tests

Pre-fix investigation on 2026-12-12 at `3b46388`. Tested with DJGPP
12.2.0 and Flatpak DOSBox-X 2026.12.01 on a mounted host directory.
See the [original finding](TESTING-FINDINGS.md).

**An interrupted directory search could make Finder report a partial copy
as complete.** See the [Finder fix and verification](#finder-fix-and-verification).

An assembly-only test reproduced interrupted
enumeration on all three emulators. The ordinary ZIP and recursive copy
checks passed in supported modes. With extra lookups deliberately injected
during enumeration, Finder reported success on all three emulators after
copying only 53 of 262 files in the last-entry test. See the
[cross-emulator results](#cross-emulator-results).

## Reproduction and isolation

For the original baseline, run `make test-zip-lfn` and `make test-report`
at `3b46388`. In the same guest, compare
`emulator.log`, `RUN.STA`, `SHORT.STA`, `LFNTEST.OUT` and `SFNTEST.OUT`.
Both batches reached DONE and RESULT OK. The warning appeared once
between the two writes to RUN.STA, before the short-name batch.

For isolated runs, stage the [same input files](../scripts/run-zip-lfn-test.sh)
in a fresh guest per run. Keep DOS 7.1 and `lfn=true`. Run only
`call RUN.BAT` for long names, or only `set LFN=n` then `call SHORT.BAT`
for DJGPP short names. The latter leaves the emulator's LFN support enabled.

| Guest or diagnostic variant | Resets | Result |
| --- | ---: | --- |
| Original combined session | 1 | Both batches passed |
| Long names alone | 1 | Passed |
| Short names alone | 0 | Passed |
| Three 260-entry listings and native search only | 0 | Passed |
| Long-name batch without those listings and search | 1 | Passed |
| Full prefix through creation of the writable file | 0 | Passed |
| Same prefix plus extraction of `Long archive filename.ZIP` | 1 | Passed |
| Each of wide extraction, selected subtree drop and ordinary long-name extraction in its own guest | 0 | All passed |

Temporary builds of [the test program](../tests/zip_lfn_dos_test.c) stopped
immediately before and after the first ordinary long-name extraction.
That call crossed the limit in the original sequence. It took accumulated
lookups to trigger the reset. The later locked-folder check was unnecessary.

## Data checks

- Diagnostic builds recorded every label from MEMDIR, MEMLIST.ZIP and
  MEMLONG.ZIP and every native search hit. In each mode all four sets
  contained 260 expected names including multiplicity. The comparison
  folded DOS case and retained the 160-character prefix for MEMLONG.ZIP.
  All 2,080 observations matched. These listings precede the reset.
- Host checks verified the three input sets and compared output directory
  trees, names and complete file bytes in combined and isolated runs.
  The long-name batch produced eight files including both collision pairs,
  the writable file, the 70,000-byte image and the nested file. The empty
  directory survived and the unselected entry was absent.
- Both short-name destinations contained exactly four files each, including
  the two numbered aliases, reserved name and nested child. The checks
  excluded DOSBox-X attribute sidecars.

## Cause and impact

A temporary linker wrapper around DJGPP's `__dpmi_int` recorded 702
successful LFN FindFirst calls (AX=714Eh) and 702 successful FindClose
calls (AX=71A1h). Matching by handle showed a maximum of one outstanding
search and none left at exit. The warning still occurred. These counts
cover the guest calls observed by the wrapper, not emulator-internal searches.

In the matching upstream source, the [per-drive cache limit](https://github.com/joncampbell123/dosbox-x/blob/dosbox-x-v2026.12.01/include/dos_system.h#L204)
is 2,048 search slots. [Cache allocation and cleanup](https://github.com/joncampbell123/dosbox-x/blob/dosbox-x-v2026.12.01/src/dos/drive_cache.cpp#L943-L1035)
clear every slot on exhaustion, including active searches. The
[path resolver](https://github.com/joncampbell123/dosbox-x/blob/dosbox-x-v2026.12.01/src/dos/dos_files.cpp#L421-L499)
uses internal FindFirst calls for individual components and takes the
first match without draining or closing those successful searches.
Both [LFN FindFirst](https://github.com/joncampbell123/dosbox-x/blob/dosbox-x-v2026.12.01/src/dos/dos.cpp#L5513-L5542)
and [path conversion](https://github.com/joncampbell123/dosbox-x/blob/dosbox-x-v2026.12.01/src/dos/dos.cpp#L5656-L5689)
can enter this resolver. One guest call can consume several slots.

### Independent control

In each fresh guest, use DJGPP `findfirst` on `C:/MEMDIR/F*.TXT` and
retain the first result. While that search is open, repeatedly request
INT 21h AX=7160h on the existing file `C:\READIN.ZIP`. Resume with
`findnext` until exhaustion. All conversion calls succeeded.

| Conversion | Calls | Resets | Names returned including first |
| --- | ---: | ---: | ---: |
| CL=0, canonical path | 2,200 | 0 | 260 |
| CL=1, short path | 1,800 | 0 | 260 |
| CL=1, short path | 2,200 | 1 | 1 |
| CL=2, long path | 2,200 | 1 | 1 |

The interrupted and complete searches both ended with DJGPP errno 38
(`ENMFILE`, no more files).
The two one-name results deliberately failed the control's count check.
This demonstrates silent truncation in the emulator under interleaved
lookups. It does not establish that a normal Finder operation uses that
sequence or that other DOS environments behave the same way.

## Cross-emulator results

The comparison used fresh mounted drives, the same ZIPLFN.EXE and inputs,
and headless DOSBox-X 2026.12.01, DOSBox Staging 0.83.1 and DOSBox
Automation 0.85.1 (7567ec4). Automation ran the DOS batches directly.
No Finder UI was driven.

| Test | DOSBox-X | Staging | Automation |
| --- | --- | --- | --- |
| Original 8.3 ZIP test | Pass | Pass | Pass |
| Original long-name ZIP test | Pass, one reset | Failed LFN detection | Failed LFN detection |
| Ordinary recursive copy | 262/262 files | 262/262 files | 262/262 files |
| Recursive copy with 2,200 injected stat calls on the last root entry | 53/262, success | 53/262, success | 53/262, success |
| Active DOS search after 2,200 undrained secondary searches | 1/260 names | 1/260 names | 1/260 names |
| Same test with secondary searches exhausted | 260/260 | 260/260 | 260/260 |

Both short-name ZIP destinations matched their expected trees and bytes
on all engines. Staging and Automation returned AX=7100h with carry set on
all 2,200 short-path conversion attempts. DOSBox-X with `lfn=false` did
the same. An unsupported conversion leaves the search intact and cannot
serve as a passing LFN control. Keep DOSBox-X for the long-name suite.

### DOS-only control

A 16-bit COM program assembled with NASM removed DJGPP, Finder and ZIP
from the experiment. It set a DOS disk transfer area (DTA), found the
first of 260 files with INT 21h AH=4Eh, switched to a separate DTA for
the intervening work, restored the first DTA and continued with AH=4Fh.
The same COM binaries ran on each engine.

- Reading attributes on READIN.ZIP 2,200 times with AX=4300h preserved
  all 260 names on all three engines.
- Repeating an exact-name FindFirst on READIN.ZIP without advancing it
  preserved 260 names at 1,800 calls and only one at 2,200. DOSBox-X
  logged a reset even with LFN disabled. The other engines showed the
  same loss without the DOSBox-X warning. Their internal mechanism was
  not independently established.
- Advancing each one-match secondary search to exhaustion preserved all
  names at 2,200 calls. Normal and interrupted searches both returned
  DOS error 18 at the end. The program detected loss by counting names.
- DOSBox-X with LFN enabled also lost the active search using only
  AX=7160h CL=1 conversions in between. This control does not open any
  secondary search in guest code.

### Finder recursive copy

A temporary DJGPP harness linked the actual [filesystem operations](../src/fs/ops.c)
and called `fs_copy` with move disabled. It copied SOURCE into an empty
DEST. The tree contained ten subdirectories with 26 distinct binary
files and an empty directory each, a deeper file and a zero-byte file.
Including SOURCE, the expected total was 262 files and 22 directories.
Host verification compared all relative paths case-insensitively and
every file byte, excluding emulator attribute sidecars.

With counting callbacks only, all 284 items matched on each emulator.
DOSBox-X recorded 15 resets with LFN enabled and one with it disabled.
An additional DOSBox-X run with a long directory and filename also passed
(263 files and 23 directories). A reset count alone cannot tell whether
an active search was lost.

For the stress case, the progress update marked the first destination
directory as created. On the fifth pump call after that update, while
the source directory was being read, the diagnostic callback performed
2,200 successful `stat("C:\\READIN.ZIP")` calls. The prescan had already
counted all 284 items. The same executable ran on each engine.

| Engine | Destination files | Destination directories | `fs_copy` return |
| --- | ---: | ---: | --- |
| DOSBox-X, LFN enabled | 53 | 6 | 0, success |
| DOSBox-X, LFN disabled | 53 | 6 | 22, DJGPP ENOENT |
| Staging | 53 | 6 | 22, DJGPP ENOENT |
| Automation | 53 | 6 | 22, DJGPP ENOENT |

The 53 copied files matched byte for byte. **209 files and 16 directories
were missing.** The source remained intact. On DOSBox-X, substituting
2,200 short-path conversions for the stat calls also produced false
success. Canonical-path conversions instead copied all 284 items.

### What the directory reader returned

An additional diagnostic build recorded the return values of `readdir`
without writing logs during the search. With just one stat call all
three engines returned D00 through D09 and ZERO.BIN, then normal end of
directory. With 2,200 calls on READIN.ZIP, all three returned D00 and D01
before the callback. Their next results differed.

- DOSBox-X with LFN enabled returned NULL with errno zero immediately.
  Finder saw a normal end of directory.
- Staging and Automation continued with RUN.BAT, RUN.STA, SFN.ZIP,
  SHORT.BAT, WIDE.ZIP and ZIPLFN.EXE. Those files belong to the drive
  root. Finder looked for them inside SOURCE, where they did not exist.
  That explains the file-not-found result.

Changing only the stat target to `C:\ZIPLFN.EXE`, the last entry in
that root listing, reproduced **false success on all three engines**.
Each trace ended immediately after D01 with NULL and errno zero.
Each `fs_copy` returned zero at 59/284 items. The host found the same
53 files and six directories on all three destinations and verified
that the original source trees were intact. Staging and Automation
printed no cache warning. Switching emulators or checking logs alone
would miss this failure.

Before the fix, the [copy loop](../src/fs/ops.c) collected names before recursing, but
`dir_names_load` called the pump between directory reads. It accepted
both errno zero and ENMFILE as normal completion. The outer copy could
return zero even when the final progress count fell short of the prescan. The regular
[operation hook](../src/shell/operation_ui.c) calls
[UI progress handling](../src/ui/ui_progress.c). The high-volume lookup
callback was synthetic. No ordinary UI action was shown to generate it.

## Finder fix and verification

The shared directory reader now checks for cancellation before opening
the directory and again after closing it. No progress callback can start a
nested search while the name list is being collected. Cancellation can
therefore wait for one directory listing. Processing children and copying
file data still poll for cancellation.

For ordinary filesystem copies and moves, Finder compares the cumulative
item count with the prescan after each selected source. A mismatch returns
`FS_ERR_INCOMPLETE` and stops the batch. A deliberate skip or a whole-tree
rename accounts for the items it covers. This check cannot detect two
identically truncated passes or substitutions with the same count. It
does not roll back completed work.

- `make test-fs` simulates an error-free early EOF separately in the
  prescan and transfer. Omitting a zero-byte file leaves byte totals
  unchanged. Both cases previously returned success and now report the
  mismatch and close progress.
- `make test-zip-lfn` runs the real DJGPP copy on DOSBox-X alongside the
  existing long- and short-name tests. The new callback uses the second
  pump after the first directory update so it runs in both versions.
  Before the fix it ran inside the search. Now it runs after close.
  The guest checks 2,200 successful lookups and 284 completed items.
  The host compares paths, directory types and file bytes.
- `make check-test-tools` simulates a guest reporting success despite a
  same-length change to a copied file. The runner must fail in the LFN
  host check.

The separate cross-emulator probe used the same second-pump trigger and
`ZIPLFN.EXE` lookup on all three engines. With the original `ops.c`, each
run returned success after creating only the destination root (1/284).
Each fixed run copied all 262 files and 22 directories (284/284).
Host verification checked the original fixture,
the executable and every destination entry. DOSBox-X still logged 23
resets in this run. Staging and Automation ran the 8.3 fixture without LFN.

All nine targets in `make test-group GROUP="filesystem installer"` passed,
including the cancellation, skip and overwrite cases. `make test-report`
recorded five passing DOS modes. Both Linux and DOS builds passed.

The emulator issue remains reproducible independently of Finder. The
conversion-only reproducer above is suitable for a separate upstream
report. No report has been submitted.
