# Watt-32 and the project-local NASM assembler

## Resolution on 2026-12-12

`make bootstrap-djgpp` and the DOS FTP dependency build use
[fetch-nasm.sh](../scripts/fetch-nasm.sh). The script checks the source
archive against [the project pins](../scripts/pins.txt), builds the host
assembler and verifies its version before installing it at
`tools/nasm/bin/nasm`. The NASM license stays in `tools/nasm/LICENSE`.
NASM is a build tool and is excluded from Finder release packages.
An explicit `W32_NASM_` override takes precedence.
`make test-doctor` checks the same selection without fetching anything.

### Clean verification

A fresh source tree contained the tracked sources plus the build changes,
cached download archives and the NE2000 driver. It started with no
installed toolchain, generated Watt-32 files or build stamps. System
NASM was still absent.

1. `make bootstrap-djgpp` built NASM 2.16.03 and installed DJGPP 12.2.0.
2. All 23 `make test-doctor` checks passed.
3. The DOS FTP dependency build invoked `tools/nasm/bin/nasm` on
   `asmpkt.nas`, produced the 224-byte packet stub and built `libwatt.a`.
4. `make test-ftp-dos` built the network modules and passed all 14
   DOSBox Staging modes. `make test-report` confirmed zero failures.

## Original investigation

Pre-fix investigation of the [first testing follow-up](TESTING-FINDINGS.md)
on 2026-12-12 at commit `d45f49c`. Host OS was Fedora Linux 44 with
DJGPP GCC 12.2.0.

**Confirmed.** The host cannot build the Watt-32 packet driver stub from
source. The existing network modules still work in DOSBox Staging.

| Check | Observed result |
| --- | --- |
| `command -v nasm`, `rpm -q nasm`, `printenv W32_NASM_` | No executable on PATH, no installed NASM RPM and no override |
| `make test-doctor` | Exit 2. Only the NASM check failed. The other 22 checks passed. |
| Fresh Watt-32 build | Exit 2. The assembler command failed with error 127 before producing `libwatt.a`. |
| `CCACHE_DISABLE=1 make test-ftp-dos` in the existing checkout | Exit 0. All 14 local NE2000 FTP and FTPS modes passed. The build log shows no Watt-32 rebuild. |

## Reproduction

The probe used a temporary directory under `build/` with the tracked
`scripts/` and `patches/watt32-djgpp/` from the commit above, a link to
the existing DJGPP toolchain and a copy of the pinned source archive
`third_party/dist/watt32-9dab1c2.tar.gz`. The probe started without an
extracted Watt-32 tree, object files or build stamps. It isolated the
first failing dependency. A full fresh checkout build remains unverified.

Running `FTP_BUILD_JOBS=1 CCACHE_DISABLE=1 sh scripts/build-ftp.sh dos`
there verified the archive against the project pins, unpacked it and
generated the DJGPP makefile. The first failing command was

```text
nasm -f bin -l asmpkt.lst -o asmpkt.bin asmpkt.nas
make: nasm: No such file or directory
make: *** [djgpp.mak:295: pkt_stub.h] Error 127
```

## Why the cached tests pass

The [doctor](../tests/doctor.sh) checks for the configured assembler
on every run. The [Makefile](../Makefile) uses `build/ftp-dos/ready`
to decide when to run the [FTP dependency build](../scripts/build-ftp.sh).
The existing checkout already contained that stamp as well as
`third_party/watt32/lib/libwatt.a` and `third_party/watt32/src/pkt_stub.h`.
Even `make clean` leaves
`third_party/watt32/` intact, so the generated stub can survive a rebuild.
Disabling the compiler cache does not invalidate these files.
