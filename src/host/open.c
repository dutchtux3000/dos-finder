#include "apps/editor/editor.h"
#include "apps/picture/picture.h"
#include "apps/sound/sound.h"
#include "fs/fs.h"
#include "shell/app.h"
#include "platform/plat.h"
#include "ui/finderui.h"

/* The shell's document router. The text editor does not include
 * the picture viewer or the sound player. */
static int
open_routed(const char *logical, int text_only)
{
    if (logical == NULL || logical[0] == '\0') {
        return -1;
    }
    /* A directory wins over file extension dispatch. */
    if (fs_is_dir(logical) || fs_zip_is_file(logical)) {
        return app_open_folder(logical, -1, -1);
    }
    if (fs_is_image_name(logical)) {
        return picture_open_path(logical);
    }
    if (fs_is_sound_name(logical)) {
        return sound_open_path(logical);
    }
    if (fs_is_app_name(logical) && !text_only) {
        return app_run_program(logical);
    }
    return editor_open_file(logical);
}

int
editor_open_path(const char *logical)
{
    unsigned long started;
    int result;

    started = plat_msec();
    result = open_routed(logical, 0);
    if (result < 0) {
        ui_zoom_cancel();
    }
    plat_log_step(started, "document open %s: result %d",
                  logical != NULL ? logical : "(null)", result);
    return result;
}

int
editor_open_text(const char *logical)
{
    int result;

    result = open_routed(logical, 1);
    if (result < 0) {
        ui_zoom_cancel();
    }
    return result;
}
