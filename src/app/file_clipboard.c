#include "app/desktop_model.h"
#include <errno.h>
#include <string.h>
#include "ui/finderui.h"
#include "app/app.h"
#include "app/selection.h"
#include "app/file_clipboard.h"
#include "app/operation_ui.h"
#include "platform/plat.h"

/* Edit → Cut / Copy / Paste for files. Not the text clipboard (plat_clip). */
#define FILE_CLIP_MAX 64
static char g_file_clip[FILE_CLIP_MAX][FS_PATH_N];
static int g_file_clip_n;
static int g_file_clip_cut;

static void
file_clip_store(int cut)
{
    FolderView *m;
    UiState *ui;
    int i, n;

    n = 0;
    if (app_selection_has_track()) {
        plat_beep();
        return;
    }
    m = app_selection_front_folder();
    if (m) {
        for (i = 0; i < m->n && n < FILE_CLIP_MAX; i++) {
            if (!m->ents[i].selected) {
                continue;
            }
            if (fs_join(g_file_clip[n], FS_PATH_N, m->path,
                        m->ents[i].file->label) != 0) {
                continue;
            }
            n++;
        }
    } else if (app_selection_desktop_front()) {
        /* A disk is not a file. Refuse the whole selection so a mixed
         * selection does not quietly drop the disk. */
        if (app_selection_has_volumes()) {
            ui_error(cut ? "Cannot cut a disk." : "Cannot copy a disk.");
            return;
        }
        ui = ui_get();
        for (i = 0; i < ui->ndesk && n < FILE_CLIP_MAX; i++) {
            if (!ui->desk[i].selected || app_desktop_item(i)->is_trash
                || app_desktop_item(i)->volume || app_desktop_item(i)->path[0] == '\0') {
                continue;
            }
            strncpy(g_file_clip[n], app_desktop_item(i)->path, FS_PATH_N - 1);
            g_file_clip[n][FS_PATH_N - 1] = '\0';
            n++;
        }
    }
    if (n <= 0) {
        plat_beep();
        return;
    }
    g_file_clip_n = n;
    g_file_clip_cut = cut ? 1 : 0;
}

void
app_file_cut(void)
{
    file_clip_store(1);
}

void
app_file_copy(void)
{
    file_clip_store(0);
}

/* 1 when path is a direct child of dir. */
static int
path_in_dir(const char *path, const char *dir)
{
    char parent[FS_PATH_N];
    if (path == NULL || dir == NULL) {
        return 0;
    }
    if (fs_parent(path, parent, (int)sizeof(parent)) != 0) {
        return 0;
    }
    return plat_pathcasecmp(parent, dir) == 0;
}

static int
paste_dest(char *out, int n)
{
    FolderView *m;
    int np;
    if (out == NULL || n < 2) {
        return -1;
    }
    m = app_selection_front_folder();
    if (m) {
        np = (int)strlen(m->path);
        if (np >= n) {
            return -1;
        }
        memcpy(out, m->path, (size_t)np + 1);
        return 0;
    }
    if (app_selection_desktop_front()) {
        return fs_desktop_path(out, n);
    }
    return -1;
}

/* Next free duplicate name, skipping names already reserved in taken. */
static int
pick_dup_name(const char *dir, const char *name, char taken[][FS_NAME_N], int ntaken,
              char *out, int n)
{
    char cand[FS_NAME_N];
    int i, k, sl, used, e;

    for (i = 1; i <= 999; i++) {
        e = fs_duplicate_candidate(dir, name, i, cand, sizeof(cand));
        if (e != 0) {
            return e;
        }
        used = 0;
        for (k = 0; k < ntaken; k++) {
            if (plat_pathcasecmp(taken[k], cand) == 0) {
                used = 1;
                break;
            }
        }
        if (used) {
            continue;
        }
        e = fs_name_taken(dir, cand, &used);
        if (e != 0) {
            return e;
        }
        if (!used) {
            sl = (int)strlen(cand);
            if (sl >= n) {
                return -1;
            }
            memcpy(out, cand, (size_t)sl + 1);
            return 0;
        }
    }
    return EEXIST;
}

/* Copy sources into dir under Duplicate names. Same-folder paste must not
 * overwrite the source with itself. */
static int
copy_with_new_names(char **srcs, int n, const char *dir)
{
    static char names[FILE_CLIP_MAX][FS_NAME_N];
    char *namep[FILE_CLIP_MAX];
    char base[FS_PATH_N];
    FsHooks h;
    int i, e;

    if (n > FILE_CLIP_MAX) {
        n = FILE_CLIP_MAX;
    }
    for (i = 0; i < n; i++) {
        fs_basename(srcs[i], base, (int)sizeof(base));
        e = pick_dup_name(dir, base, names, i, names[i], FS_NAME_N);
        if (e != 0) {
            return e;
        }
        namep[i] = names[i];
    }
    h = app_operation_hooks();
    return fs_copy_as(srcs, n, dir, namep, 0, &h);
}

static void
report_transfer(int e, int move)
{
    if (e == FS_ERR_CANCEL) {
        ui_alert(move ? "Move was cancelled." : "Copy was cancelled.");
    } else if (e != 0) {
        ui_error(fs_err_text(e));
    }
}

void
app_file_paste(void)
{
    char dest[FS_PATH_N];
    char *go[FILE_CLIP_MAX];
    char *stay[FILE_CLIP_MAX];
    int i, ngo, nstay, e, cut;
    FsHooks h;

    if (g_file_clip_n <= 0) {
        plat_beep();
        return;
    }
    if (paste_dest(dest, (int)sizeof(dest)) != 0) {
        plat_beep();
        return;
    }
    ngo = 0;
    nstay = 0;
    for (i = 0; i < g_file_clip_n; i++) {
        if (path_in_dir(g_file_clip[i], dest)) {
            stay[nstay++] = g_file_clip[i];
        } else {
            go[ngo++] = g_file_clip[i];
        }
    }
    cut = g_file_clip_cut;
    e = 0;
    if (ngo > 0) {
        h = app_operation_hooks();
        e = fs_copy(go, ngo, dest, cut, &h);
    }
    /* Items already in this folder: a copy gets a numbered name. A cut is
     * already here, so the paste spends it without moving them. */
    if (e == 0 && !cut && nstay > 0) {
        e = copy_with_new_names(stay, nstay, dest);
    }
    report_transfer(e, cut);
    if (e == 0 && cut) {
        g_file_clip_n = 0;
        g_file_clip_cut = 0;
    }
    app_refresh_folders();
}

int
app_file_can_paste(void)
{
    return g_file_clip_n > 0
        && (app_selection_front_folder() != NULL || app_selection_desktop_front());
}
