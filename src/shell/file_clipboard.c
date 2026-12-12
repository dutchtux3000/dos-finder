#include "shell/desktop_model.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "ui/finderui.h"
#include "shell/app.h"
#include "shell/connections.h"
#include "shell/selection.h"
#include "shell/file_clipboard.h"
#include "shell/operation_ui.h"
#include "platform/plat.h"

/* Edit → Cut / Copy / Paste for files. Not the text clipboard (plat_clip).
 * The list grows with the selection, up to the folder listing limit. */
static char *g_file_clip;
static int g_file_clip_cap;
static int g_file_clip_n;
static int g_file_clip_cut;
/* Remote entries store names relative to this case-sensitive folder. */
static char g_file_clip_folder[FS_PATH_N];

static char *
clip_at(int i)
{
    return g_file_clip + (size_t)i * FS_PATH_N;
}

static int
clip_reserve(int need)
{
    char *block;

    if (need <= g_file_clip_cap) {
        return 0;
    }
    block = (char *)realloc(g_file_clip, (size_t)need * FS_PATH_N);
    if (block == NULL) {
        return -1;
    }
    g_file_clip = block;
    g_file_clip_cap = need;
    return 0;
}

static void
file_clip_store(int cut)
{
    FolderView *m;
    UiState *ui;
    int i, n, w, remote;

    if (app_selection_has_track()) {
        plat_beep();
        return;
    }
    m = app_selection_front_folder();
    ui = ui_get();
    remote = m && connection_path_id(m->path);
    if (m == NULL && app_selection_desktop_front()) {
        /* A disk is not a file. Refuse the whole selection so a mixed
         * selection does not quietly drop the disk. */
        if (app_selection_has_volumes()) {
            ui_error(cut ? "Cannot cut a disk." : "Cannot copy a disk.");
            return;
        }
    }
    n = 0;
    if (m) {
        for (i = 0; i < m->n && n < APP_SEL_MAX; i++) {
            if (m->ents[i].selected) {
                n++;
            }
        }
    } else if (app_selection_desktop_front()) {
        for (i = 0; i < ui->ndesk && n < APP_SEL_MAX; i++) {
            if (!ui->desk[i].selected || app_desktop_item(i)->is_trash
                || app_desktop_item(i)->volume
                || app_desktop_item(i)->path[0] == '\0') {
                continue;
            }
            n++;
        }
    }
    if (n <= 0) {
        plat_beep();
        return;
    }
    if (clip_reserve(n) != 0) {
        ui_error(fs_err_text(ENOMEM));
        return;
    }
    w = 0;
    if (m) {
        for (i = 0; i < m->n && w < n; i++) {
            if (!m->ents[i].selected) {
                continue;
            }
            if (remote) {
                strcpy(clip_at(w), m->ents[i].file->label);
            } else if (fs_join(clip_at(w), FS_PATH_N, m->path, m->ents[i].file->label)
                       != 0) {
                continue;
            }
            w++;
        }
    } else if (app_selection_desktop_front()) {
        for (i = 0; i < ui->ndesk && w < n; i++) {
            if (!ui->desk[i].selected || app_desktop_item(i)->is_trash
                || app_desktop_item(i)->volume
                || app_desktop_item(i)->path[0] == '\0') {
                continue;
            }
            strncpy(clip_at(w), app_desktop_item(i)->path, FS_PATH_N - 1);
            clip_at(w)[FS_PATH_N - 1] = '\0';
            w++;
        }
    }
    if (w <= 0) {
        plat_beep();
        return;
    }
    strcpy(g_file_clip_folder, remote ? m->path : "");
    g_file_clip_n = w;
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
pick_dup_name(const char *dir, const char *name, char *taken, int ntaken, char *out,
              int n)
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
            if (plat_pathcasecmp(taken + (size_t)k * FS_NAME_N, cand) == 0) {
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
    char *names;
    char **namep;
    char base[FS_PATH_N];
    FsHooks h;
    int i, e;

    names = NULL;
    namep = NULL;
    if (n <= 0) {
        return 0;
    }
    if (n > APP_SEL_MAX) {
        return EINVAL;
    }
    names = (char *)malloc((size_t)n * FS_NAME_N);
    namep = (char **)malloc((size_t)n * sizeof(*namep));
    if (names == NULL || namep == NULL) {
        e = ENOMEM;
        goto done;
    }
    for (i = 0; i < n; i++) {
        fs_basename(srcs[i], base, (int)sizeof(base));
        e = pick_dup_name(dir, base, names, i, names + (size_t)i * FS_NAME_N,
                          FS_NAME_N);
        if (e != 0) {
            goto done;
        }
        namep[i] = names + (size_t)i * FS_NAME_N;
    }
    h = app_operation_hooks();
    e = fs_copy_as(srcs, n, dir, namep, 0, &h);
done:
    free(names);
    free(namep);
    return e;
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
    char **go;
    char **stay;
    int i, ngo, nstay, e, cut;
    FsHooks h;

    go = NULL;
    stay = NULL;
    if (!app_file_can_paste()) {
        plat_beep();
        return;
    }
    if (paste_dest(dest, (int)sizeof(dest)) != 0) {
        plat_beep();
        return;
    }
    go = (char **)malloc((size_t)g_file_clip_n * sizeof(*go));
    if (g_file_clip_folder[0] || connection_path_id(dest)) {
        if (!go) {
            ui_error(fs_err_text(ENOMEM));
            return;
        }
        for (i = 0; i < g_file_clip_n; i++) {
            go[i] = clip_at(i);
        }
        app_connection_paste(g_file_clip_folder, go, g_file_clip_n, dest,
                             g_file_clip_cut);
        if (g_file_clip_cut) {
            ngo = 0;
            for (i = 0; i < g_file_clip_n; i++) {
                if (!go[i]) continue;
                if (ngo != i) {
                    strcpy(clip_at(ngo), go[i]);
                }
                ngo++;
            }
            g_file_clip_n = ngo;
        }
        free(go);
        return;
    }
    stay = (char **)malloc((size_t)g_file_clip_n * sizeof(*stay));
    if (go == NULL || stay == NULL) {
        free(go);
        free(stay);
        ui_error(fs_err_text(ENOMEM));
        return;
    }
    ngo = 0;
    nstay = 0;
    for (i = 0; i < g_file_clip_n; i++) {
        if (path_in_dir(clip_at(i), dest)) {
            stay[nstay++] = clip_at(i);
        } else {
            go[ngo++] = clip_at(i);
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
    free(go);
    free(stay);
    app_refresh_folders();
}

int
app_file_can_paste(void)
{
    char dest[FS_PATH_N];

    if (g_file_clip_n <= 0 || paste_dest(dest, sizeof(dest)) != 0) return 0;
    if (connection_path_id(dest)) {
        return app_connection_session(connection_path_id(dest)) != NULL
               && (!g_file_clip_folder[0]
                   || app_connection_session(connection_path_id(g_file_clip_folder))
                          != NULL);
    }
    if (g_file_clip_folder[0]) {
        return app_connection_session(connection_path_id(g_file_clip_folder)) != NULL;
    }
    return 1;
}
