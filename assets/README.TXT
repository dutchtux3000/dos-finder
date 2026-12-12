==================================================
                   DOS FINDER
                     README
==================================================

This file tells you what DOS Finder can do, what
you need to run it, and how to install it. Press
F1 inside DOS Finder for help on the window in
front.


--------------------------------------------------
WHAT YOU CAN DO
--------------------------------------------------

  - Browse disks, folders, and files in
    overlapping windows.
  - Use the Trash on each hard disk.
  - View icons, or a list sorted by name, size,
    kind, or date.
  - Make a folder or a text file. Open, rename,
    duplicate, copy, move, and delete, and watch
    the progress window.
  - Edit text, including word wrap.
  - View pictures: BMP, PCX, JPEG, PNG, GIF, TGA,
    Kodak Photo CD, PIC, TIFF, and PSD.
  - Open a ZIP archive as a folder, then extract
    files or compress them.
  - Open FTP folders, save connections, and
    transfer files.
  - Play WAV, MP3, MIDI, and tracker modules
    (MOD, S3M, and XM).
  - Play an audio CD in its own window.
  - Change sound levels in the mixer.
  - Search for files.
  - Use the calculator.
  - Change the screen, the mouse, the keyboard,
    and the desktop pattern in Settings.

Long names are used when the disk supports them.
Without that support, new names stay in 8.3 form.
Press F1 for help on the window in front.


--------------------------------------------------
REQUIREMENTS
--------------------------------------------------

DOS Finder has been tested on a 486DX2 running at
66 MHz with 16 MB of memory. A Pentium at 133 MHz
with at least 32 MB of memory is recommended.

You also need DOS or FreeDOS, a VGA display, and
a mouse. The program opens at 640x480. Pictures
need 256 colors or more.

On bare DOS, CWSDPMI.EXE must sit in the same
folder as FINDER.EXE. DOSBox supplies its own
DPMI and can skip that file.
Keep HELP.ZIP beside FINDER.EXE for Help.


--------------------------------------------------
INSTALLING WITH INSTALL.EXE
--------------------------------------------------

Copy the download into one directory, then run
INSTALL.

LICENSE
-------
  Read the license and choose Next.

LOCATION
--------
  Choose a hard disk and a folder name. The name
  starts as FINDER. Choose Install.
  If FINDER.EXE is already there, the installer
  asks before replacing it.

  These files are copied into that folder:

    FINDER.EXE
    FINDUI.EXE
    CWSDPMI.EXE
    HELP.ZIP
    README.TXT

FINISHED
--------
  The page shows how to start Finder. After an
  install to C:\FINDER, run:

    C:\FINDER\FINDER

  Always start FINDER.EXE. Choose Done to leave.

INSTALLER OPTIONS
-----------------
  INSTALL /? lists every switch.

  /D directory   Install to a folder, such as
                 C:\FINDER.
  /Y             Replace files without asking.
  /NOUI          Use the text screen. Use it
                 with /D and /Y.

  Example:

    INSTALL /D C:\FINDER /Y


--------------------------------------------------
INSTALLING THE FREEDOS PACKAGE
--------------------------------------------------

If you have FINDER.ZIP, run one of these at the
FreeDOS prompt:

  FDINST INSTALL FINDER.ZIP

  FDNPKG INSTALL FINDER.ZIP

Start FINDER.EXE from the installed FINDER
folder. This README.TXT is in that same folder.

==================================================
