# Connections

Choose **Special > Manage Connections** to save and open FTP connections.
To check DOS network settings before connecting, choose
**DF > Settings > Network**. See [Settings](settings.md).

**New** and **Edit** open a separate dialog over **Manage Connections**.
You can move the dialog and use other windows, the desktop, and the
menu bar. The connection list is unavailable until you close the dialog.
The list has a scrollbar on the right. The bar stays when every
connection fits. The arrows move one row and repeat while held. Click
the track to page. Drag the thumb to scroll. The wheel over the list
moves three rows.
At the bottom, **Save** is on the left and **Cancel** is on the right.
Choose **Save** to apply changes, or use **Cancel**, Esc, or the close
box to discard them and return to the connection list.
The pointer changes to an I-beam over editable text fields. Drag or
hold Shift while moving the caret to select text. Delete and Backspace
remove the selection. Ctrl+A selects all. Ctrl+X, Ctrl+C, and Ctrl+V
cut, copy, and paste. The **Edit** menu also acts on the focused field.
Ctrl+Left and Ctrl+Right move by word. Add Shift to select by word.
Ctrl+Z undoes a text edit. Ctrl+Y or Ctrl+Shift+Z redoes it.
Tab and Shift+Tab move between fields and buttons
in both the manager and editor. Tab reaches Save before Cancel.

In the dialog, click the **Type** pulldown to choose the connection
type. With the keyboard, use Tab to focus **Type**, press
Space to open it, use the arrow keys, then press Enter to choose.
Esc closes the pulldown without changing the type.

- **FTP (explicit TLS)** is the default. Finder verifies the server
  certificate and encrypts both login and file transfers. A server
  that refuses TLS causes the connection to fail.
- **FTP (no TLS)** sends usernames, passwords, and files in cleartext.

- **New** saves a name, host, port, starting folder, and username. Port
  21 is the default. Start the remote folder with a slash. Leave the
  username empty for anonymous login.
- **Edit** changes a saved connection. Eject it before changing its server
  settings. **Delete** removes a saved connection after you eject it.
- **Connect** fills in the saved username and puts the caret in
  **Password**. Type your password and press Enter to log in. To change
  the username for this session, press Shift+Tab, type the new name,
  then press Tab to return to **Password**. Esc cancels.
  If the server rejects the login, choose **Retry** to try again with
  the last username and a blank password, or **Cancel** to stop.
  Profiles with no username connect and retry anonymously without a
  login dialog. On success a
  server-and-globe icon appears below the drives and the starting folder opens.
  Finder stores profiles in CONNECT.INI beside the program and keeps the
  password in memory until disconnect.
- **Disconnect** replaces **Connect** when the selected server is connected.
  Press Enter on the list to use the action shown on the button.

## Self-signed certificates

In **New** or **Edit**, select **FTP (explicit TLS)**. Use the **...**
button to the right of **PEM file** to pick a public PEM certificate or PEM CA
bundle from a local drive. Use the hostname or IP address on the
certificate. **Save** stores the path for this connection, so keep the
file at that path. **Clear** restores the default trust store for this
connection. Tab reaches the PEM buttons, and Enter or Space activates
the focused button. Eject an open connection before editing it.

Check **Skip certificate verification** to bypass verification for this
connection. Tab reaches the checkbox and Space toggles it. FTP still
requires TLS for login and file transfers, but Finder accepts any server
certificate and hostname, which allows an impostor to intercept
credentials and files. Leave the checkbox off to verify with the selected
PEM file or the default trust store. Verification is on by default.

## Working with remote files

While connecting or reading an FTP folder, the progress dialog shows the
current step and an animated bar. The smaller line shows the latest FTP
command verb, such as AUTH or LIST. Command arguments stay hidden.
Choose **Cancel** to stop the request.

Open remote folders as you open local folders. Double-click a file or
choose **File > Open** to download a temporary copy and open it. Pictures
and sounds open in their viewers. ZIP files open as read-only folders.
Text files, including batch files, open in the editor. Use **Save As**
to keep your edits in a local file. Use **File > Copy To** before running
a DOS program. In the [picture viewer](picture.md), press **N** for the
next image or **P** for the previous image. Finder downloads it from
the same FTP folder. You can close the folder window and keep browsing
pictures while the connection is open.

Select a remote file or folder and choose **File > Get Info** or press
**Ctrl+I**. [Info](info.md) uses details from the current folder listing
and does not download the file.

Finder removes temporary copies when their windows are closed and skips
those windows when remembering open windows. A temporary ZIP and its
subfolders start in the default Files window view. View changes last
until the window closes.

To download, use Copy or Cut and Paste, choose **File > Copy To**, or
drag the selection to a local drive, folder, or the desktop. Selected
folders include their contents and empty subfolders. When Finder discovers
a subfolder directly inside a selected folder, it asks once before reading
that subfolder. Choose **Download** to continue with the whole selection
or **Cancel** to leave the destination untouched.

Finder also asks before changing names for the destination. If a folder
name is already taken, Finder gives the download a new name. On a drive
that requires 8.3 names, Finder keeps up to three file extension
characters and adds a number when a shortened name is already taken.
Cancel at the name prompt copies nothing.

One progress dialog shows the whole download. **Cancel** stops the
transfer, removes the incomplete file, and keeps completed files and
folders already created.

Select files or folders in a local or remote Files window, then choose
**Edit > Copy** (**Ctrl+C**) to copy them or **Edit > Cut** (**Ctrl+X**)
to move them. Bring the destination folder to the front and choose
**Edit > Paste** (**Ctrl+V**). The desktop also works as a local
destination. Keep the FTP connections open until the transfer finishes.

Folders include their contents, including empty subfolders. You can paste
a copy again. Pasting a copy in the same remote folder gives it a numbered
name. A move within one connection uses a server rename. For other moves,
Finder removes each source only after its copy finishes. Cancel keeps
completed transfers and leaves unfinished moves on the file clipboard.

Finder asks before replacing an existing file. Uploads stop if the
destination already has a folder with that name or if a move between
connections would replace an existing file. Copies between FTP windows
use local temporary space for one file at a time. Use a writable local
folder for downloads and a regular local drive folder for uploads.

You can also drag selected local files or folders into an FTP folder
window, onto a folder icon inside it, or onto the connection icon on
the desktop. A folder is uploaded with its contents, including empty
subfolders. Dropping onto the connection icon uploads copies to its
starting folder.
The server must allow creating folders, writing files, and renaming the
temporary uploads used to complete the transfer.

One progress dialog shows the whole upload. The count includes every
file in the selection and the files inside a selected folder.

Use **File > New Folder** (**Ctrl+N**) to create a folder in the FTP
folder that is in front. The name starts as NEWFOLDR. Cancel creates
nothing. If that name is already listed, Finder reports it and leaves
the server unchanged. The new folder is selected. A name the server
refuses is reported, and the folder stays as it was.

Use **Rename** and **Delete** to change a remote file or rename or
delete a remote folder. Delete removes files directly from the server.
A folder must be empty before it can be deleted.

Close a folder window to leave its connection open. To disconnect, select
the server in **Manage Connections** and choose **Disconnect**. You can
also choose **Special > Eject** with a remote folder in front or with the
connection selected in the manager or on the desktop. Dragging a connection
icon onto the Trash opens the same confirmation. Choose **Disconnect** in
the confirmation to remove the icon and close that server's folder windows.
Choose **Cancel** to keep the connection open. The saved profile stays in
Manage Connections, where you can select it and choose **Connect** again.

With **Remember open windows** on, Finder asks once for each saved
connection with open windows. Choose **Reconnect** to reopen its folders
or **Skip** to leave them closed. See [Settings](settings.md).

## Network setup

The startup check looks for basic local network support. If it fails,
you can still manage saved connections. Connect checks again and reports
what is missing or why the server could not be reached.

Start Finder with **--log** or **/log** to record FTP operations
and Watt-32 assertions in FINDER.LOG beside the program.
For an SSL connect error, look for an `ftp TLS detail` line. It can
show whether the TLS random generator failed to start or the handshake
failed later.

Load your packet driver before starting Finder and configure Watt-32 with
WATTCP.CFG. Watt-32 uses DOMAIN.TIMEOUT in that file for hostname lookups.
Finder defaults to 12 seconds when no DNS timeout is set.

Keep the MODULES folder from the Finder download beside FINDER.EXE.
If Finder reports that it cannot load NETWORK.DXE or CURL.DXE,
restore those files inside MODULES and try the connection again.

For **FTP (explicit TLS)**, use a CPU with RDRAND or load
a trusted URANDOM$ driver. Set the DOS date and time and choose your
**Time zone** under **Settings > Date and Time** so Finder can check
certificate dates using UTC. See [Settings](settings.md) for choosing the current
UTC offset. The default trust store is the PEM CA bundle CACERT.PEM
beside FINDER.EXE. The installer copies that file when it is beside
the installer. It is optional.
