# Open

Choose **File > View file** (F3) to [inspect a file](viewer.md) in text, binary or hex view.

The Open picker chooses a file to view or edit. It appears when an Open
command needs a file name, including **Ctrl+O** in a document, picture,
or sound window. It keeps the calling window open until you finish the choice.
From a sound window, Open accepts only a sound. Another type is refused
and the current sound stays.

## Finding the file
Open starts in the folder shown by the front window. When that window
shows a file, such as a sound, picture, or document, the picker starts in
the folder that contains the file. The file is a name in the list.
Use **Drive** to choose a drive. **Desktop**, directly under Drive, opens
the Desktop folder in this list. The directory selector above the list
shows the current folder and provides navigation to its ancestors.
Double-click a folder in the list to enter it. Scroll the list to see more
entries. The chosen location uses DOS drive paths such as C:/DOCUMENTS.

Click a file, then choose **Open**. Double-clicking a file also opens it.
The file type determines the result: text opens in the [editor](editor.md),
images in [Pictures](picture.md), and WAV, MP3, MIDI, and tracker
modules (MOD, S3M, and XM) in [Sound](sound.md).
EXE, COM, and BAT files ask for confirmation before running on DOS. Choose
**Run** to start the program or **Cancel** to stay in Finder. A BAT file
also offers **Edit**, which opens it in the [editor](editor.md).

**File > Open With...** lets you choose [Viewer](viewer.md) for any
single file. For local files and files inside a zip, the list also
shows other applications for that type, and the
current choice is marked. **Open** uses the application once. **Always
use this app for .PNG files** saves the choice after the file opens.
Cancel leaves the previous application. A file with no extension does not
save a choice.

When the saved application is not available, Finder explains that and
offers Open With. Installing that application again restores the saved
choice. When several applications can open a file and none is chosen,
Finder asks which one to use. A known type with no application reports
that none is available. Other files try the text editor. A NUL byte in
the first 512 bytes is not text, and Finder then offers Open With.
.LOG files and plain-text .DOC files open in the editor and use the
document icon. A .DOC file that is not text is rejected. .MID and .MIDI
files use the MIDI icon.

For programs, zip archives and remote files, **Open With...** offers
Viewer for one use. Double-click and **File > Open** keep their usual
behavior.

## Running a program
Finder asks about unsaved documents before running a program. Canceling
any save question cancels the launch. Save unnamed documents to restore
them afterward; **Don't Save** discards unsaved changes.

Text messages show when Finder is loading, starting, or restoring its
windows before switching to graphics.

Finder unloads its interface and buffers while a small launcher runs the
program in its own folder, with no command-line arguments. BAT files use
the DOS command interpreter from COMSPEC. After the program finishes,
the launcher shows only "Press any key to return to DOS-finder...".
Press a new key to return to Finder. The same prompt appears after a
failed launch; completion status and errors stay in the optional log.

Finder restores folders, saved text documents, pictures and Viewer windows where their
files are still available. It keeps their order, frames, zoomed frames,
folder views and sorting, picture scale, scroll positions, text caret,
and desktop or window focus. This works even when remembering windows is
disabled in [Settings](settings.md). Other windows close, playback stops,
and clipboard contents, selections, unsaved changes, and picture rotations
are not restored.
Files changed or removed by the program may reopen differently or be
skipped. Programs inside a ZIP must be extracted with their supporting
files before running.

Always start FINDER.EXE, the launcher. Keep FINDUI.EXE beside it; running
FINDUI.EXE directly asks you to use FINDER.EXE and exits.
Startup needs writable temporary space for return state. TEMP and TMP are tried first, then the install directory,
C:/TEMP, and C:/. The temporary files are removed on normal exit. If Finder
cannot restart, the launcher reports where its saved windows remain.
Keep CWSDPMI.EXE beside FINDER.EXE.

## Keyboard and removable media
Tab moves keyboard focus between the picker controls. Arrow keys move the
focused list selection; Home, End, Page Up, and Page Down move through long
lists. Return activates the focused choice or the Open action as appropriate.
The mouse wheel scrolls the file list when enabled in [Settings](settings.md).

Accessing a removable drive can require the disk to be present. Choose the
correct drive before opening the file. An inaccessible directory or invalid
file reports an error and allows another choice.

## Cancel and Help
**Cancel** or Esc dismisses the picker without opening a file. **F1**
opens this help while leaving the picker in place; close Help first to
resume choosing a file. See [Folders](folder.md) for ordinary file browsing,
[Save](save.md) for saving text, or [Choose a folder](pickdir.md) for a
transfer destination.
