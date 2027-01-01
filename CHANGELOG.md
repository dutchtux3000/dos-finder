# DOS Finder changelog

<!-- Keep the newest version first. When tagging a release, replace
     Unreleased with the tag date. -->

## 1.4.0 — Unreleased

### Files and folders

- Added 4DOS `DESCRIPT.ION` comments for files and folders. Edit comments
  in **Get Info**, display their first line with **View > Show comments**,
  or find them with **Search in text**.
- Added **View > Show hidden files** for the desktop, folder windows, and
  Open and Save dialogs. Finder remembers the setting.
- Doubled the window limit from 16 to 32, including up to 16 folder windows.
- Fixed DOS “Access denied” errors when changing folder attributes.
- Improved FTP sign-in by prefilling the username and allowing retries
  after a failed login.

### Applications

- Added bookmarks to Kyushiki and support for Page Render Protocol (PRP)
  Levels 1 and 2 alongside WRP. Level 2 includes tabs, Find, text selection
  and copying, uploads, authentication prompts, and JavaScript dialogs.
  Kyushiki uses a draft version of PRP. The protocol is still in development.
- Reduced memory use when zooming into large JPEGs in Picture Viewer by
  decoding the visible area and storing image data on disk.
- Added MP3 audio support and half, normal, and double size presets to
  Video Player.
- Gave the text editor's document, Search field, and Replace field
  separate Undo and Redo histories.
- Added a DVD screensaver with a bouncing icon.

## 1.3.0 — 2026-12-24

- Added Video Player for supported MPEG, AVI, QuickTime, and FLI/FLC/FLX
  files, with fullscreen playback, optional background playback, and
  live playback statistics.
- Added synchronized MP2 audio for MPEG movies and PCM audio for AVI
  movies. Video continues silently if the sound card is busy.
- Separated folder layout from sorting. Switch between icons and lists
  without losing the sort order, or click a list header to reverse it.
  Finder remembers each folder's choices.
- Added a DOS time zone setting so Finder can use the local clock to
  check FTPS and HTTPS certificate dates.

## 1.2.0 — 2026-12-19

- Added **File > View file** (F3). Viewer opens files in Text, Binary,
  or Hex view without modifying or running them. It can restore the
  previous view and reading position.
- Added Kyushiki for browsing web pages through a Web Rendering Proxy
  (WRP) server, with connection speed tests and request statistics.
- Added **Reboot** and **Shut Down** to the Special menu on DOS.
- Updated bundled DOS applications to use Finder SDK ABI 1.1.

## 1.1.0 — 2026-12-12

- Added **DF > Applications**, menu pinning, **Open With**, and default
  file associations by extension.
- Introduced the Finder SDK for building loadable DOS applications.
  Finder now loads bundled apps, media decoders, and networking modules
  on demand to reduce memory use.
- Added a per-application memory breakdown to **About DOS Finder**.
- Added settings to swap the left and right mouse buttons and turn
  wheel scrolling on or off.
- Fixed recursive copies that could skip entries in nested folders.

## 1.0.0 — 2026-12-05

Initial release of DOS Finder, a graphical file manager for 32-bit DOS.

- Browse drives and folders in icon or list view, drag and drop files,
  use long filenames on supported drives, and restore items from Trash.
- Search by name, wildcard, or file contents. Inspect file information
  and change attributes with **Get Info**.
- Browse, create, and extract ZIP archives, including password-protected
  archives. Transfer files over FTP and FTPS.
- Edit text with Find, Replace, Undo, and Redo. View, rotate, and present
  pictures in fullscreen slideshows.
- Play WAV, MP3, MIDI, tracker modules, and audio CDs. Adjust levels with
  Sound Mixer.
- Customize display settings, dark mode, and the screensaver. Restore
  open windows at startup and access built-in Help with F1.
