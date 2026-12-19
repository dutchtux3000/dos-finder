# DOS power probe

`POWERCHK.EXE` is a standalone DJGPP experiment. Use a disposable DOS
guest or boot a dedicated DOS test disk. The power commands act on the
machine running DOS.

Build from the repository root with the pinned DJGPP toolchain:

```sh
mkdir -p build/power-probe
tools/djgpp/bin/i586-pc-msdosdjgpp-gcc -Os -s -std=gnu11 -Wall -Wextra -Wshadow \
    -Wmissing-prototypes -Wstrict-prototypes -Werror \
    -o build/power-probe/POWERCHK.EXE tests/dos_power_probe.c
cp bin/CWSDPMI.EXE build/power-probe/
```

## Commands

| DOS command | What it checks |
| --- | --- |
| `POWERCHK --info` | Read the APM installation response and look for the Intel 8086:7110 PCI-to-ISA bridge. Redirect to `POWERINF.TXT` to save it. |
| `POWERCHK --reboot` | Use the PIIX4 hard-reset register when the PCI BIOS identifies that bridge. Try the 8042 keyboard controller if the bridge is absent or reset returns. |
| `POWERCHK --shutdown` | Request APM Off. The probe tries APM 1.1 if 1.2 negotiation fails and can activate disabled or disengaged APM on a connection it owns. |
| `POWERCHK --shutdown A:\FDAPM.COM` | Try APM first, then run the specified FreeDOS FDAPM binary with its explicit `ACPIOFF` command. |
| `POWERCHK --acpi A:\FDAPM.COM` | Try the same ACPI S5 helper directly to distinguish a working ACPI path from a working APM path. |

Use the `BIN/FDAPM.COM` file from the [FreeDOS FDAPM package](https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/repositories/1.4/base/fdapm.zip)
and substitute its actual DOS path in the commands. The power commands
append their attempts and any returned BIOS status to `POWER.LOG` in the
current directory. A successful reset or power-off ends the log at the
request and must be confirmed by observing the machine.

## Guest checks

Mount a copy of that directory as C: in DOSBox-X. Under `[cpu]`, set
`core=normal` and `cycles=fixed 12000` so the emulator's dynamic core does
not interfere with keyboard-controller reset. Enable `allow output port
reset` under `[keyboard]`.

| DOSBox-X configuration | Command | Expected result |
| --- | --- | --- |
| `apmbios=true`, `apmbios allow realmode=true` | `POWERCHK --shutdown` | DOSBox-X powers off and the command never returns. |
| `apmbios=false` | `POWERCHK --shutdown` | The screen says “It is now safe to turn off your computer.” Escape leaves the screen up. R reboots the guest. |
| `apmbios=true`, `apmbios allow realmode=false` | `POWERCHK --shutdown` | The same fallback appears when the BIOS refuses the real-mode connection. |
| Either APM setting | `POWERCHK --reboot` | The guest resets and runs its startup commands again. |

For QEMU, boot a FreeDOS test floppy with the probe and CWSDPMI. Use
`-machine pc,x-south-bridge=piix4-isa` to exercise PIIX4 reset. Use
`--acpi A:\FDAPM.COM` on a default PC guest to exercise S5 and repeat with
`-machine pc,acpi=off` to exercise the helper returning. The fallback stays
on screen if the helper returns, even if its exit status is zero.

For headless checks, put an empty-file guard in the startup batch. On first
boot, write `STARTED.TXT`, run the probe, and write `RETURNED.TXT` if it
returns. On a subsequent boot, write `REBOOTED.TXT` and exit. On the fallback
path, schedule `AUTOTYPE -w 2 -p 2 esc r` before invoking the probe. Repeat
with just `esc` to check that the guest stays on without returning or
rebooting.

The probe requests a DOS disk reset and commits a detected SMARTDrive 4.x
cache. ACPI reset registers, other write-behind caches, and Finder's save
and cleanup handoff are outside this experiment.
