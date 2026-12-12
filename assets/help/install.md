# Installing DOS Finder

Press **F1** for help with the current installer page. Press **Esc** to
close Help and return to setup.

## License
Unpack the download and keep its files and folders together. Run
**INSTALL.EXE**, read the license, then choose **Next**.

## Location
Choose the hard disk where you want to install Finder. Keep **FINDER** as
the folder name or enter another DOS name with up to 8 characters and an
optional extension of up to 3 characters. Choose **Install** to continue.
You can choose **Back** to review the license.

If Finder is already in that folder, choose **Replace** to update it.
Your existing Finder settings and desktop files stay in place.

Choose **Cancel** to stop copying. Files copied before you stopped may
remain. If setup cannot finish, check that the disk is writable and has
free space, then try again or choose another hard disk. To leave setup,
choose **File > Exit**.

## Finished
Choose **Done** to close the installer. To start Finder, run **FINDER.EXE**
from the folder shown on the Finished page. For example, if you installed
to C:\FINDER, type **C:\FINDER\FINDER.EXE** at the DOS prompt.

## Command line
To choose the destination from the DOS prompt, type
**INSTALL /D C:\FINDER**. If the folder exists, setup asks before replacing
its installation files. Add **/Y** to skip that prompt, or add
**/Y /NOUI** to install entirely at the DOS prompt. Run **INSTALL /?**
for the full list of options.

## FreeDOS package
If you downloaded the FreeDOS package, run **FDINST INSTALL FINDER.ZIP**
or **FDNPKG INSTALL FINDER.ZIP**. To find the installed folder, run
**FDNPKG LISTFILES FINDER**. Start **FINDER.EXE** from that folder and
press **F1** for help using Finder.
