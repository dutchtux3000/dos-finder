# Installing DOS Finder

Choose **Help > Help** or press **F1** for the current installer page.
Help stays separate from the installation window; close it with Esc or its
close box to continue. **File > Exit** or **Ctrl+Q** leaves the installer.
Help's Previous and Next buttons revisit its reading history, not the
wizard's pages. A dotted button has no page to visit. The buttons stay
above the double-line separator; the scrollbar beside the text starts
at that line.

The installation buttons are centered vertically in the footer below
each wizard page's separator. Tab and Shift+Tab move between the page
controls and footer buttons. Enter or Space activates a focused button.

## License
Read the license before continuing. The license viewport has its own
scrollbar. Up and Down move a line; Page Up, Page Down, and Space move
farther; Home and End move to the beginning and end. The wheel also scrolls
this page even though the installer has no mouse-settings checkbox.

Choose **Next** to reach Location. Reading the license does not start a
copy. Cancel asks whether to cancel installation and quit; choosing No
keeps the page and your choices. Esc and the close box exit the installer.

The installer expects FINDER.EXE, FINDUI.EXE, and CWSDPMI.EXE next to itself before it
opens the wizard. README.TXT and CACERT.PEM are copied when available.
Keep these files together when preparing installation media. README.TXT
is placed in the installation folder only. It is not copied onto the
desktop. CACERT.PEM is the optional CA bundle used for FTP with TLS.

## Location
Choose a hard disk from the list and enter the installation folder name.
The drive list has a scrollbar on its right, including when every
drive fits.
Floppy and CD-ROM drives are not offered as installation targets. The
folder field uses DOS 8.3 naming limits; FINDER is the normal folder name.
Ctrl+Left and Ctrl+Right move by word in the folder field. Add Shift to
select by word. Ctrl+Z undoes a text edit, and Ctrl+Y or Ctrl+Shift+Z redoes it.
Choose **Back** to reread the license without losing the destination choice.

Choose **Install** to start copying. Review the Replace confirmation when
the destination already contains Finder. The copy set is FINDER.EXE,
FINDUI.EXE, CWSDPMI.EXE, and optional README.TXT and CACERT.PEM. The installer does not copy an old
FINDER.INI or DESKTOP tree over your settings and desktop files.

A progress window reports the copy. It is drawn when the copy starts,
about twice a second while files are copied, and when the copy finishes.
If the copy fails or is cancelled,
the wizard returns to Location so you can correct the destination or retry.
Already copied files can remain; cancellation is not an uninstall action.
A read-only or full destination cannot accept a complete installation.

## Finished
The Finished page identifies the chosen destination and shows how to start
Finder. Choose **Done** to close the installer. The DOS text screen also
prints the installed path and a command to run it after successful setup.

For example, after installing to C: in FINDER, run C:\FINDER\FINDER at
the DOS prompt. Keep CWSDPMI.EXE beside FINDER.EXE for bare-DOS startup.
FINDER.EXE is the small program launcher. It starts the separate
FINDUI.EXE beside it. Always run FINDER.EXE to start Finder. See
[Open](open.md) for temporary return-state storage and running programs.
Finder creates or uses its own settings and desktop when it starts; the
installer does not need to remain open.

To stop before a successful installation, use Cancel where available or
File > Exit. Closing Help only closes this documentation window.

## Command line
Run INSTALL /? or INSTALL /HELP for a list of switches. Switches
ignore case. Run INSTALL by itself to open the License page.

INSTALL /D C:\FINDER starts the copy directly and shows the graphical
progress and Finished pages. The folder must be on a hard disk, and its
parent must already exist. If the folder exists, the installer asks
before replacing installation files. Add /Y to skip that question.

INSTALL /D C:\FINDER /Y /NOUI runs in the console. /NOUI requires both
/D and /Y. It prints each file as it is copied and returns DOS
ERRORLEVEL 0 on success or 1 on error. The copy can replace the program
files, README.TXT, and CACERT.PEM when that file is present. Existing
settings and desktop files stay in place.

Use /DEBUG-REDRAW to show repaint regions and timings. F12 forces a
full redraw. /PERF shows task timings, and F11 toggles that meter.
/MEM shows memory use, and F10 toggles that meter. Each key requires its
matching option at startup. These displays are available in graphical
mode. /LOG writes INSTALL.LOG beside the installer, including in
console mode.

## FreeDOS package
If you downloaded FINDER.ZIP for the FreeDOS package manager, run
FDINST INSTALL FINDER.ZIP or FDNPKG INSTALL FINDER.ZIP at the FreeDOS
prompt. Start FINDER.EXE from the installed FINDER folder. Run
FDNPKG LISTFILES FINDER to see where FreeDOS installed the files.
README.TXT and CACERT.PEM are installed in the FINDER program folder,
next to FINDER.EXE. CACERT.PEM is included when the package contains it.
Press F1 inside Finder for help on the window in front.
