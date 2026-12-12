#ifndef FINDER_INSTALL_H
#define FINDER_INSTALL_H

#include "fs/fs.h"

/* Files copied onto a hard disk. FINDER.INI and DESKTOP stay behind.
 * README.TXT and CACERT.PEM are included when they sit beside the
 * installer. README.TXT is not copied onto the desktop. CACERT.PEM is
 * optional. MODULES and the current DOS APPS payload are folder copies
 * outside the six file slots. APPDATA stays behind. */
#define INSTALL_FOLDER     "FINDER"
#define INSTALL_MAX_FILES  6
#define INSTALL_NAME_N     16

/* Hard-disk letters only, in drive order. Floppies and CD-ROM are omitted. */
int install_hard_disks(char *letters, int max);

/* Files that sit in src_dir. NULL src_dir uses plat_install_dir.
 * FINDER.EXE, FINDUI.EXE, CWSDPMI.EXE, and HELP.ZIP are required. README.TXT and
 * CACERT.PEM are included when they are there. *n is the count. On ENOENT,
 * missing receives the first required name that is absent.
 * MODULES is not in this list. */
int install_sources(const char *src_dir, char paths[][FS_PATH_N],
                    char names[][INSTALL_NAME_N], int *n, char *missing, int missing_n);

/* Check MODULES and the Calculator and Sound Mixer payloads. An absent
 * APPS folder is accepted by the Linux installer for older payloads. */
int install_modules(const char *src_dir, char *missing, int missing_n);

/* 1 when letter:/folder/FINDER.EXE already exists.
 * folder is an 8.3 name. An invalid name returns 0. */
int install_has_finder(int letter, const char *folder);

/* 1 when src_dir is already letter:/folder. An invalid name returns 0. */
int install_same_place(const char *src_dir, int letter, const char *folder);

/* Create letter:/folder when needed and copy the source files into it.
 * folder is an 8.3 name. The window starts it as INSTALL_FOLDER.
 * Nothing is written when letter is not a hard disk, folder is not a
 * valid 8.3 name, a required source is missing, MODULES is missing or
 * is a file, folder is a file, or the destination is src_dir. MODULES
 * is copied after the program files. A copy that is cancelled before any file
 * lands removes a folder this call created. The caller confirms an
 * existing FINDER.EXE in that folder first. hk may be NULL. overwrite
 * on hk is not consulted; existing files are replaced. */
int install_copy(const char *src_dir, int letter, const char *folder, FsHooks *hk,
                 char *missing, int missing_n);

/* Copy to a drive-qualified folder on a hard disk. Create the final folder
 * if needed. The parent must exist. An existing folder is reused if confirm
 * is NULL or accepts it. Existing copies of the payload files are replaced. */
int install_copy_to(const char *src_dir, const char *dest, FsHooks *hk,
                    int (*confirm)(const char *), char *missing, int missing_n);

#endif
