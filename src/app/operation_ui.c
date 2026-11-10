#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"
#include "app/operation_ui.h"
#include "sound/sound.h"

/* Set on the first Copy, Move, or Delete discover or begin.
 * Cleared by the matching end, including a cancelled scan. */
static int g_op_held;

static int
op_pauses(const char *title)
{
    if (title == NULL) {
        return 0;
    }
    if (strcmp(title, "Copy") == 0 || strcmp(title, "Move") == 0
        || strcmp(title, "Delete") == 0) {
        return 1;
    }
    return 0;
}

/* 1 when this path is on the disc that is playing. */
static int
copy_from_playing_cd(const char *path)
{
    int letter;

    letter = sound_cd_drive();
    if (letter == 0 || path == NULL || path[0] == '\0') {
        return 0;
    }
    return fs_volume_of(path) == letter;
}

static void
op_hold(const char *title, const char *path)
{
    int playing;

    if (g_op_held || !op_pauses(title)) {
        return;
    }
    /* A copy leaves a disc alone unless it reads the disc that
     * is playing. The opening discover has no path, so wait for
     * a real source. A paused or stopped disc stays as it is. */
    if (title != NULL && strcmp(title, "Copy") == 0) {
        playing = sound_cd_drive();
        if (playing == 0) {
            if (sound_cd_loaded() != 0) {
                return;
            }
        } else if (!copy_from_playing_cd(path)) {
            return;
        }
    }
    sound_pause();
    g_op_held = 1;
}

static int
hook_pump(void *ctx)
{
    (void)ctx;
    return ui_progress_cancelled();
}

static void
hook_discover(void *ctx, const char *title, const char *path,
              unsigned long nfiles, unsigned long ndirs)
{
    (void)ctx;
    op_hold(title, path);
    ui_progress_discover(title, path, nfiles, ndirs);
}

static void
hook_begin(void *ctx, const char *title, unsigned long total)
{
    (void)ctx;
    op_hold(title, NULL);
    ui_progress_begin(title, total);
}

static void
hook_update(void *ctx, const char *src, const char *dest, unsigned long done,
            unsigned long total, unsigned long n_done, unsigned long n_total)
{
    (void)ctx;
    ui_progress_update(src, dest, done, total, n_done, n_total);
}

static void
hook_end(void *ctx)
{
    (void)ctx;
    ui_progress_end();
    if (g_op_held) {
        g_op_held = 0;
        sound_resume();
    }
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
    snprintf(msg, sizeof(msg), "An item named \"%s\" already exists. Replace it?", base);
    if (!many) {
        return ui_confirm(msg, "Cancel", "OK") == 2 ? FS_OW_REPLACE : FS_OW_CANCEL;
    }
    r = ui_confirm4(msg, "Cancel", "No to all", "Yes to all", "OK");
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
    h.blocking = hook_blocking;
    return h;
}

int
app_operation_rename_names(void *ctx)
{
    (void)ctx;
    return ui_confirm("Some filenames are too long or cannot be used on this disk. "
                      "They will be renamed during extraction. "
                      "Do you want to continue?", "Cancel", "Extract") == 2;
}
