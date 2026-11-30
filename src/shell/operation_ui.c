#include "fileui/fileui.h"
#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"
#include "shell/operation_ui.h"
#include "apps/cd/cdplay.h"
#include "apps/sound/sound.h"

/* Set on the first Copy, Move, or Delete discover or begin.
 * Cleared by the matching end, including a cancelled scan.
 * The disc is separate: it is held only for a Copy that reads
 * the playing CD. */
static int g_sound_held;
static int g_cd_held;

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

/* 1 when this Copy reads the disc that is playing. A paused
 * disc, and a path that is not on that disc, stay 0. */
static int
copy_from_playing_cd(const char *title, const char *path)
{
    int letter;

    if (title == NULL || strcmp(title, "Copy") != 0) {
        return 0;
    }
    letter = cdplay_drive();
    if (letter == 0 || path == NULL || path[0] == '\0') {
        return 0;
    }
    return fs_volume_of(path) == letter;
}

static void
op_hold(const char *title, const char *path)
{
    if (!g_sound_held && op_pauses(title)) {
        sound_pause();
        g_sound_held = 1;
    }
    if (!g_cd_held && copy_from_playing_cd(title, path)) {
        cdplay_pause();
        g_cd_held = 1;
    }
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
    if (g_sound_held) {
        g_sound_held = 0;
        sound_resume();
    }
    if (g_cd_held) {
        g_cd_held = 0;
        cdplay_resume();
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
