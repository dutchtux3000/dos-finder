#include "fileui/fileui.h"
#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"
#include "app/app.h"
#include "app/selection.h"
#include "app/operation_ui.h"
#include "platform/plat.h"

/* A CD-ROM, or a folder with the read-only attribute, cannot take the
 * new file. Ask until the chosen folder can be written. Cancel returns
 * 0 and the caller writes nothing. */
static int
ask_writable_parent(char *parent, int n)
{
    char picked[FS_PATH_N];

    if (parent == NULL || n < 4 || parent[0] == '\0') {
        return 0;
    }
    while (app_path_is_locked(parent)) {
        if (!fileui_pick_folder(picked, (int)sizeof(picked)) || picked[0] == '\0') {
            return 0;
        }
        if ((int)strlen(picked) >= n) {
            ui_error("That name is too long.");
            return 0;
        }
        strncpy(parent, picked, (size_t)n - 1);
        parent[n - 1] = '\0';
    }
    return 1;
}

void
app_extract_zips(void)
{
    char *srcs[64];
    char parent[FS_PATH_N];
    int n, i, nz, e, got;
    FsHooks h;

    n = app_selection_collect(srcs, 64);
    nz = 0;
    got = 0;
    parent[0] = '\0';
    for (i = 0; i < n; i++) {
        if (srcs[i] == NULL || !fs_zip_is_file(srcs[i])) {
            continue;
        }
        nz++;
        if (got) {
            continue;
        }
        if (fs_parent(srcs[i], parent, (int)sizeof(parent)) != 0) {
            ui_error("That name is too long.");
            return;
        }
        got = 1;
    }
    if (nz <= 0) {
        if (app_selection_front_folder() == NULL && app_selection_has_volumes()) {
            ui_error("Cannot extract a disk.");
        } else {
            ui_alert("Select a zip file.");
        }
        return;
    }
    if (!ask_writable_parent(parent, (int)sizeof(parent))) {
        return;
    }
    for (i = 0; i < n; i++) {
        if (srcs[i] == NULL || !fs_zip_is_file(srcs[i])) {
            continue;
        }
        if (app_zip_prepare(srcs[i]) != 0) {
            app_refresh_folders();
            return;
        }
        h = app_operation_hooks();
        h.rename_names = app_operation_rename_names;
        e = fs_zip_extract(srcs[i], parent, &h);
        if (e == FS_ERR_CANCEL) {
            ui_alert("Extract was cancelled.");
            app_refresh_folders();
            return;
        }
        if (e != 0) {
            ui_error(fs_err_text(e));
            app_refresh_folders();
            return;
        }
    }
    app_refresh_folders();
}

void
app_compress_sel(void)
{
    char *srcs[64];
    char dest[FS_PATH_N];
    char parent[FS_PATH_N];
    char base[FS_PATH_N];
    char msg[200];
    int n, i, keep, e, replace, choice;
    FsHooks h;

    if (app_selection_has_track()) {
        plat_beep();
        return;
    }
    n = app_selection_collect(srcs, 64);
    if (n <= 0) {
        if (app_selection_front_folder() == NULL && app_selection_has_volumes()) {
            ui_error("Cannot compress a disk.");
        } else {
            ui_alert("Select items to compress.");
        }
        return;
    }
    if (app_selection_front_folder() == NULL && app_selection_has_volumes()) {
        ui_error("Cannot compress a disk.");
        return;
    }
    e = fs_zip_compress_dest(srcs[0], dest, (int)sizeof(dest));
    if (e != 0) {
        ui_error(fs_err_text(e));
        return;
    }
    if (fs_parent(srcs[0], parent, (int)sizeof(parent)) != 0) {
        ui_error("That name is too long.");
        return;
    }
    if (!ask_writable_parent(parent, (int)sizeof(parent))) {
        return;
    }
    /* The stem stays. Only the folder from the picker replaces the parent. */
    if (fs_basename(dest, base, (int)sizeof(base)) != 0
        || fs_join(dest, (int)sizeof(dest), parent, base) != 0) {
        ui_error("That name is too long.");
        return;
    }
    keep = 0;
    for (i = 0; i < n; i++) {
        if (srcs[i] != NULL && plat_pathcasecmp(srcs[i], dest) != 0) {
            keep++;
        }
    }
    if (keep == 0) {
        ui_error("Cannot compress an item into itself.");
        return;
    }
    replace = 0;
    if (fs_exists(dest) && !fs_is_dir(dest)) {
        fs_basename(dest, base, (int)sizeof(base));
        snprintf(msg, sizeof(msg),
                "A zip file named \"%s\" already exists. "
                "Merge the selected items into it, or replace the zip file?",
                base);
        choice = ui_confirm3(msg, "Merge", "Cancel", "Replace");
        if (choice == 1) {
            replace = 0;
        } else if (choice == 2) {
            replace = 1;
        } else {
            ui_alert("Compress was cancelled.");
            return;
        }
    }
    if (!replace && fs_exists(dest) && !fs_is_dir(dest)) {
        if (app_zip_prepare(dest) != 0) {
            app_refresh_folders();
            return;
        }
    } else if (fs_zip_is_inside(dest)) {
        if (app_zip_prepare(dest) != 0) {
            app_refresh_folders();
            return;
        }
    }
    h = app_operation_hooks();
    e = fs_zip_compress_at(srcs, n, dest, replace, &h);
    if (e == FS_ERR_CANCEL) {
        ui_alert("Compress was cancelled.");
    } else if (e == FS_ERR_SELF) {
        ui_error("Cannot compress an item into itself.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
    }
    app_refresh_folders();
}
