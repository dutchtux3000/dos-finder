#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "fs/fs.h"

const char *
fs_err_text(int err)
{
    static char buf[80];
    if (err < 0) {
        err = -err;
    }
    switch (err) {
    case FS_OK:
        return "OK";
    case FS_ERR_SANDBOX:
        return "That item is not in the virtual DOS disk.";
    case FS_ERR_CANCEL:
        return "The operation was cancelled.";
    case FS_ERR_SELF:
        return "Cannot copy a folder into itself.";
    case FS_ERR_TOOMANY:
        sprintf(buf, "This folder has too many items (showing %d).", FS_MAX_ENTRIES);
        return buf;
    case FS_ERR_BADNAME:
        return "That name is not valid.";
    case FS_ERR_NOTZIP:
        return "This file is not a zip archive.";
    case FS_ERR_ZIPAES:
        return "This zip archive uses encryption DOS Finder cannot open.";
    case FS_ERR_ZIPPASS:
        return "The password is not correct.";
    case FS_ERR_ZIPSEEK:
        return "This zip archive is too large to open.";
    case FS_ERR_ZIPMETHOD:
        return "This file uses compression DOS Finder cannot open.";
    case FS_ERR_ORIGIN:
        return "Finder does not know where this item came from.";
    case FS_ERR_HOME:
        return "The original folder is not there.";
    case FS_ERR_NOTRASH:
        return "This disk has no Trash.";
    case FS_ERR_INCOMPLETE:
        return "The item count changed. Check the source and destination.";
    case ENOENT:
        return "The item could not be found.";
    case EACCES:
#ifdef EPERM
    case EPERM:
#endif
#ifdef EROFS
    case EROFS:
#endif
        return "That item is locked or not writable.";
    case ENOSPC:
        return "The disk is full.";
    case EEXIST:
        return "An item with that name already exists.";
#ifdef ENAMETOOLONG
    case ENAMETOOLONG:
        return "That name is too long.";
#endif
    case ENOTDIR:
        return "That item is not a folder.";
    case EISDIR:
        return "That item is a folder.";
    case ENOMEM:
        return "There is not enough memory.";
#ifdef ENODEV
    case ENODEV:
#endif
    case EINVAL:
        return "That disk is not available.";
    default:
        sprintf(buf, "Could not complete the operation. (%d)", err);
        return buf;
    }
}
