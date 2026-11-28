# Connections

Choose **Special > Manage Connections** to save and open FTP connections.
To check DOS network settings before connecting, choose
**DF > Settings > Network**. See [Settings](settings.md).

In **New** or **Edit**, click the **Type** pulldown to choose the
connection type. With the keyboard, use Tab to focus **Type**, press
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
- **Connect** asks for the password if a username is set. On success a
  server-and-globe icon appears below the drives and the starting folder opens.
  Finder stores profiles in CONNECT.INI beside the program and keeps the
  password in memory until disconnect.

While connecting or reading an FTP folder, the progress dialog shows the
current step and an animated bar. The smaller line shows the latest FTP
command verb, such as AUTH or LIST. Command arguments stay hidden.
Choose **Cancel** to stop the request.

Open remote folders as you open local folders. Double-click a file or
choose **File > Open** to download a temporary copy and open it. Pictures
and sounds open in their viewers. ZIP files open as read-only folders.
Text files, including batch files, open in the editor. Use **Save As**
to keep your edits in a local file. Use **File > Copy To** before running
a DOS program. To view a different picture from the server, open it
from the FTP folder.

Select a remote file or folder and choose **File > Get Info** or press
**Ctrl+I**. [Info](info.md) uses details from the current folder listing
and does not download the file.

Finder removes temporary copies when their windows are closed and skips
those windows when remembering open windows.

To keep selected files locally,
drag them to a local drive, folder, or the desktop, or choose
**File > Copy To**. Either way, Finder asks before shortening or
renaming files for the destination. On a drive that requires 8.3
names, it keeps up to three extension characters and adds a number
when a shortened name is already taken. Cancel at that prompt copies
nothing. To upload, select local files, choose **Edit > Copy**, then
**Edit > Paste** in the remote
folder. Cancel in the progress dialog stops the transfer. Use **Rename**
and **Delete** to change a remote file or rename or delete a remote folder.
Delete removes files directly from the server. A folder must be empty
before it can be deleted.

Close a folder window to leave its connection open. To disconnect, choose
**Special > Eject** with a remote folder in front, with one connection icon
selected on the desktop, or with a connected profile selected in
**Manage Connections**. You can also drag a connection icon onto the
Trash. Confirm to remove the icon and close its folder windows.
The saved connection stays in Manage Connections.

With **Remember open windows** on, Finder asks once for each saved
connection with open windows. Choose **Reconnect** to reopen its folders
or **Skip** to leave them closed. See [Settings](settings.md).

## Network setup

The startup check looks for basic local network support. If it fails,
you can still manage saved connections. Connect checks again and reports
what is missing or why the server could not be reached.

Start Finder with **--log** (or **/log** on DOS) to record FTP operations
and Watt-32 assertions in FINDER.LOG beside the program.

On real DOS, load your packet driver before starting Finder and configure
Watt-32 with WATTCP.CFG. On Linux, put ne2000.zip or the extracted
NE2000.COM in dosroot/C/driver and run make run-dosbox. The launcher
enables NE2000 in DOSBox Staging, loads the driver, supplies host
randomness for TLS, and sets up DHCP if WATTCP.CFG is missing.
On DOS, Watt-32 looks up hostnames using DOMAIN.TIMEOUT in WATTCP.CFG.
Finder defaults to 12 seconds when no DNS timeout is set.

For **FTP (explicit TLS)** on real DOS, use a CPU with RDRAND or load
a trusted URANDOM$ driver. Set the DOS date and time for certificate
verification. On DOS, install a PEM CA bundle named CACERT.PEM beside
FINDER.EXE. Linux uses that bundle if present and uses the host trust
store otherwise.
