#include "fileui/fileui.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui/finderui.h"
#include "shell/app.h"
#include "shell/selection.h"
#include "shell/operation_ui.h"
#include "platform/plat.h"

/* Sources chosen when Compress to opened. The window can stay up while
 * the selection changes, so the command keeps its own copy. */
static char *g_src_block;
static char **g_srcs;
static int g_nsrc;

static int
job_store(char *const *srcs, int n)
{
    char *block;
    char **ptrs;
    int i;

    if (n < 0) {
        n = 0;
    }
    if (n > APP_SEL_MAX) {
        n = APP_SEL_MAX;
    }
    block = NULL;
    ptrs = NULL;
    if (n > 0) {
        block = (char *)malloc((size_t)n * FS_PATH_N);
        ptrs = (char **)malloc((size_t)n * sizeof(*ptrs));
        if (block == NULL || ptrs == NULL) {
            free(block);
            free(ptrs);
            return -1;
        }
        for (i = 0; i < n; i++) {
            block[(size_t)i * FS_PATH_N] = '\0';
            if (srcs != NULL && srcs[i] != NULL) {
                strncpy(block + (size_t)i * FS_PATH_N, srcs[i], FS_PATH_N - 1);
                block[(size_t)i * FS_PATH_N + FS_PATH_N - 1] = '\0';
            }
            ptrs[i] = block + (size_t)i * FS_PATH_N;
        }
    }
    free(g_src_block);
    free(g_srcs);
    g_src_block = block;
    g_srcs = ptrs;
    g_nsrc = n;
    return 0;
}

static void
compress_run(char *const *srcs, int n, const char *dest, const char *pass)
{
    char base[FS_PATH_N];
    char msg[200];
    char pw[16];
    int i, keep, e, replace, choice;
    FsHooks h;

    pw[0] = '\0';
    if (pass != NULL && pass[0] != '\0') {
        strncpy(pw, pass, sizeof(pw) - 1);
        pw[sizeof(pw) - 1] = '\0';
    }
    keep = 0;
    for (i = 0; i < n; i++) {
        if (srcs != NULL && srcs[i] != NULL && dest != NULL
            && plat_pathcasecmp(srcs[i], dest) != 0) {
            keep++;
        }
    }
    if (keep == 0) {
        ui_error("Cannot compress an item into itself.");
        memset(pw, 0, sizeof(pw));
        return;
    }
    replace = 0;
    if (dest != NULL && fs_exists(dest) && !fs_is_dir(dest)) {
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
            memset(pw, 0, sizeof(pw));
            return;
        }
    }
    if (!replace && dest != NULL && fs_exists(dest) && !fs_is_dir(dest)) {
        if (app_zip_prepare(dest) != 0) {
            app_refresh_folders();
            memset(pw, 0, sizeof(pw));
            return;
        }
    } else if (dest != NULL && fs_zip_is_inside(dest)) {
        if (app_zip_prepare(dest) != 0) {
            app_refresh_folders();
            memset(pw, 0, sizeof(pw));
            return;
        }
    }
    h = app_operation_hooks();
    e = fs_zip_compress_password(srcs, n, dest, replace, pw, &h);
    memset(pw, 0, sizeof(pw));
    if (e == FS_ERR_CANCEL) {
        ui_alert("Compress was cancelled.");
    } else if (e == FS_ERR_SELF) {
        ui_error("Cannot compress an item into itself.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
    }
    app_refresh_folders();
}

/* The window closed with a name. A read-only parent opens it again and
 * does not alert. The password from that attempt is not kept. */
static void
compress_chosen(void *ctx, const char *path, const char *pass)
{
    char parent[FS_PATH_N];
    char shown[FS_PATH_N];

    (void)ctx;
    if (path == NULL || path[0] == '\0'
        || (int)strlen(path) >= FS_PATH_N
        || fs_parent(path, parent, (int)sizeof(parent)) != 0) {
        ui_error("That name is too long.");
        return;
    }
    if (app_path_is_locked(parent)) {
        strncpy(shown, path, sizeof(shown) - 1);
        shown[sizeof(shown) - 1] = '\0';
        fileui_compress_show(shown, compress_chosen, NULL);
        return;
    }
    compress_run(g_srcs, g_nsrc, path, pass);
}

/* A CD-ROM, or a folder with the read-only attribute, cannot take the
 * new file. Shift asks even when the folder can be written. Ask until
 * the chosen folder can be written. Cancel returns 0 and the caller
 * writes nothing. */
static int
ask_writable_parent(char *parent, int n, int force)
{
    char picked[FS_PATH_N];

    if (parent == NULL || n < 4 || parent[0] == '\0') {
        return 0;
    }
    while (force || app_path_is_locked(parent)) {
        if (!fileui_pick_folder(picked, (int)sizeof(picked)) || picked[0] == '\0') {
            return 0;
        }
        if ((int)strlen(picked) >= n) {
            ui_error("That name is too long.");
            return 0;
        }
        strncpy(parent, picked, (size_t)n - 1);
        parent[n - 1] = '\0';
        force = 0;
    }
    return 1;
}

void
app_extract_zips(void)
{
    char *srcs[APP_SEL_MAX];
    char parent[FS_PATH_N];
    int n, i, nz, e, got;
    FsHooks h;

    n = app_selection_take(srcs, APP_SEL_MAX);
    if (n < 0) {
        return;
    }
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
    if (!ask_writable_parent(parent, (int)sizeof(parent),
                             ui_get()->kb_shift)) {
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
    char *srcs[APP_SEL_MAX];
    char dest[FS_PATH_N];
    char parent[FS_PATH_N];
    int n, e;

    if (app_selection_has_track()) {
        plat_beep();
        return;
    }
    n = app_selection_take(srcs, APP_SEL_MAX);
    if (n < 0) {
        return;
    }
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
    if (ui_get()->kb_shift || app_path_is_locked(parent)) {
        if (!fileui_compress_is_open()) {
            if (job_store(srcs, n) != 0) {
                ui_error(fs_err_text(ENOMEM));
                return;
            }
        }
        fileui_compress_show(dest, compress_chosen, NULL);
        return;
    }
    compress_run(srcs, n, dest, "");
}
