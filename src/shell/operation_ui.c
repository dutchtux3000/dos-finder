#include "fileui/fileui.h"
#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"
#include "shell/operation_ui.h"
#include "host/activity.h"

/* One host operation for this Copy, Move, or Delete.
 * Cleared by the matching end, including a cancelled scan.
 * A refused hold cancels the operation through the pump. */
static uint32_t g_hold_op;
static int g_hold_failed;

static void
op_hold(const char *title, const char *path)
{
    if (g_hold_failed) {
        return;
    }
    if (app_file_hold_begin(title, path, &g_hold_op) != 0) {
        ui_error("Playback could not be paused.");
        g_hold_failed = 1;
        g_hold_op = 0;
    }
}

static int
hook_pump(void *ctx)
{
    (void)ctx;
    if (g_hold_failed) {
        return 1;
    }
    return ui_progress_cancelled();
}

static void
hook_discover(void *ctx, const char *title, const char *path, unsigned long nfiles,
              unsigned long ndirs)
{
    (void)ctx;
    op_hold(title, path);
    fileui_progress_discover(title, path, nfiles, ndirs);
}

static void
hook_begin(void *ctx, const char *title, unsigned long total)
{
    (void)ctx;
    op_hold(title, NULL);
    fileui_progress_begin(title, total);
}

static void
hook_update(void *ctx, const char *src, const char *dest, unsigned long done,
            unsigned long total, unsigned long n_done, unsigned long n_total)
{
    (void)ctx;
    fileui_progress_update(src, dest, done, total, n_done, n_total);
}

static void
hook_end(void *ctx)
{
    (void)ctx;
    ui_progress_end();
    app_activity_release_op(g_hold_op);
    g_hold_op = 0;
    g_hold_failed = 0;
}

static void
hook_blocking(void *ctx, int phase, unsigned long nbytes)
{
    (void)ctx;
    if (phase) {
        ui_cursor_begin_io(nbytes);
    } else {
        ui_cursor_end_io();
    }
}

static int
hook_overwrite(void *ctx, const char *name, int many)
{
    char msg[200], base[FS_PATH_N];
    int r;
    (void)ctx;
    fs_basename(name, base, (int)sizeof(base));
    snprintf(msg, sizeof(msg), "An item named \"%s\" already exists. Replace it?",
             base);
    if (!many) {
        return ui_confirm(msg, "No", "Yes") == 2 ? FS_OW_REPLACE : FS_OW_CANCEL;
    }
    r = ui_confirm4(msg, "No", "No to all", "Yes to all", "Yes");
    if (r == 2) {
        return FS_OW_REPLACE;
    }
    if (r == 3) {
        return FS_OW_YES_ALL;
    }
    if (r == 4) {
        return FS_OW_NO_ALL;
    }
    return FS_OW_CANCEL;
}

static int
hook_description(void *ctx, const char *path)
{
    char msg[200], name[FS_NAME_N];

    (void)ctx;
    if (fs_basename(path, name, sizeof(name))) return 0;
    snprintf(msg, sizeof(msg),
             "Replace the existing comment and description data for \"%.120s\"?", name);
    return ui_confirm(msg, "Cancel", "Replace") == 2;
}

static void
hook_moved(void *ctx, const char *from, const char *to)
{
    (void)ctx;
    /* Delete and Put Away use filesystem moves internally. */
    if (!fs_in_trash(from) && !fs_in_trash(to)) {
        app_retarget_open_items(from, to);
    }
}

FsHooks
app_operation_hooks(void)
{
    FsHooks h;
    memset(&h, 0, sizeof(h));
    h.pump = hook_pump;
    h.discover = hook_discover;
    h.begin = hook_begin;
    h.update = hook_update;
    h.end = hook_end;
    h.overwrite = hook_overwrite;
    h.replace_description = hook_description;
    h.blocking = hook_blocking;
    h.moved = hook_moved;
    return h;
}

int
app_operation_rename_names(void *ctx)
{
    (void)ctx;
    return ui_confirm("Some filenames are too long or cannot be used on this disk. "
                      "They will be renamed during extraction. "
                      "Do you want to continue?",
                      "Cancel", "Extract")
           == 2;
}
