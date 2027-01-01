#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include "shell/folder_state.h"
#include "ui/ui_metrics.h"
#include "platform/plat.h"
#include "platform/perf.h"
#include "platform/plat_memory.h"

static void
drop_comments(FolderView *v)
{
    plat_block_free(v->comments);
    v->comments = NULL;
    v->comment_n = 0;
    v->comment_file = 0;
}

/* The shared listing stays complete for Info and other consumers. */
static void
fill_items(FolderView *v)
{
    FolderRecord *file;
    int i, len;

    v->n = 0;
    v->primary = v->anchor = -1;
    v->longest_label = 0;
    for (i = 0; i < v->capacity; i++) {
        file = &v->data->listing.ents[i];
        if (!v->show_hidden && (file->attr & FS_ATTR_HIDDEN)) continue;
        v->ents[v->n++].file = file;
        len = file->label ? (int)strlen(file->label) : 0;
        if (len > v->longest_label) {
            v->longest_label = len;
        }
    }
}

void
folder_state_show_hidden(FolderView *v, int show)
{
    if (v->show_hidden == show) return;
    v->show_hidden = show;
    if (v->capacity) {
        memset(v->ents, 0, (size_t)v->capacity * sizeof(*v->ents));
    }
    fill_items(v);
}

/* Rebind only after storage is available. A failed resize leaves no view
 * references into a listing that has just been reloaded. */
static int
bind_items(FolderView *v)
{
    FolderItem *items;
    int n;

    n = v->data->listing.n;
    items = NULL;
    if (n > 0) {
        items = (FolderItem *)plat_block_alloc((unsigned long)n * sizeof(*items));
        if (items == NULL) {
            folder_state_clear(v);
            return ENOMEM;
        }
        memset(items, 0, (size_t)n * sizeof(*items));
    }
    plat_block_free(v->ents);
    v->ents = items;
    v->capacity = n;
    fill_items(v);
    return 0;
}

int
folder_state_init(FolderView *v, FolderModel *data)
{
    memset(v, 0, sizeof(*v));
    v->data = data;
    v->path = data->path;
    v->primary = v->anchor = -1;
    return bind_items(v);
}

void
folder_state_clear(FolderView *v)
{
    drop_comments(v);
    plat_block_free(v->ents);
    v->ents = NULL;
    v->n = v->capacity = 0;
    v->longest_label = 0;
    v->primary = v->anchor = -1;
}

FolderView *
folder_state_acquire(const char *logical)
{
    FolderView *v;
    FolderModel *data;

    data = fs_model_acquire(logical);
    if (data == NULL) {
        return NULL;
    }
    v = (FolderView *)plat_block_alloc(sizeof(*v));
    if (v == NULL) {
        fs_model_release(data);
        return NULL;
    }
    if (folder_state_init(v, data) != 0) {
        fs_model_release(data);
        plat_block_free(v);
        return NULL;
    }
    return v;
}

void
folder_state_release(FolderView *v)
{
    if (v != NULL) {
        folder_state_clear(v);
        fs_model_release(v->data);
        plat_block_free(v);
    }
}

int
folder_state_reload(FolderView *v)
{
    unsigned long started;
    int err, bind_err, n;
    const char *kind;

    if (v == NULL) {
        return -1;
    }
    drop_comments(v);
    started = 0;
    if (perf_on()) {
        started = plat_msec();
    }
    err = fs_model_reload(v->data);
    bind_err = bind_items(v);
    if (bind_err == 0) {
        folder_state_sort(v);
    }
    if (perf_on()) {
        n = 0;
        kind = "folder";
        if (v->data != NULL) {
            n = v->data->listing.n;
            if (fs_zip_contains(v->data->path)) {
                kind = "zip";
            }
        }
        perf_task(PERF_TASK_LIST, plat_msec() - started, (unsigned long)n, kind);
    }
    if (bind_err != 0) {
        return bind_err;
    }
    return err;
}

static int
kind_rank(const FolderRecord *e)
{
    return fs_name_kind(e->label, e->attr);
}

int
folder_record_compare(const FolderRecord *a, const FolderRecord *b, int sort,
                      int descending)
{
    int r, ka, kb, da, db;
    /* Folders stay above files for every column and both directions. */
    da = (a->attr & FS_ATTR_DIR) ? 0 : 1;
    db = (b->attr & FS_ATTR_DIR) ? 0 : 1;
    if (da != db) {
        return da - db;
    }
    r = 0;
    switch (sort) {
    case 1:
        if (a->size < b->size) {
            r = -1;
        } else if (a->size > b->size) {
            r = 1;
        } else {
            r = plat_natcasecmp(a->label, b->label);
        }
        break;
    case 2:
        ka = kind_rank(a);
        kb = kind_rank(b);
        if (ka != kb) {
            r = ka - kb;
        } else {
            r = plat_natcasecmp(a->label, b->label);
        }
        break;
    case 3:
        if (a->mtime < b->mtime) {
            r = -1;
        } else if (a->mtime > b->mtime) {
            r = 1;
        } else {
            r = plat_natcasecmp(a->label, b->label);
        }
        break;
    default:
        r = plat_natcasecmp(a->label, b->label);
        break;
    }
    if (descending) {
        r = -r;
    }
    return r;
}

void
folder_state_sort(FolderView *m)
{
    int i, j;
    char anchor_name[FS_NAME_N], primary_name[FS_NAME_N];
    FolderItem tmp;
    if (m == NULL) {
        return;
    }
    /* The anchor and the primary follow their files through the sort,
     * so a later Shift-click still starts at the file that was clicked. */
    anchor_name[0] = '\0';
    primary_name[0] = '\0';
    if (m->anchor >= 0 && m->anchor < m->n) {
        strncpy(anchor_name, m->ents[m->anchor].file->label, sizeof(anchor_name) - 1);
        anchor_name[sizeof(anchor_name) - 1] = '\0';
    }
    if (m->primary >= 0 && m->primary < m->n) {
        strncpy(primary_name, m->ents[m->primary].file->label,
                sizeof(primary_name) - 1);
        primary_name[sizeof(primary_name) - 1] = '\0';
    }
    for (i = 0; i < m->n; i++) {
        for (j = i + 1; j < m->n; j++) {
            if (folder_record_compare(m->ents[j].file, m->ents[i].file, m->sort,
                                      m->sort_dir)
                < 0) {
                tmp = m->ents[i];
                m->ents[i] = m->ents[j];
                m->ents[j] = tmp;
            }
        }
    }
    if (anchor_name[0] != '\0') {
        m->anchor = -1;
        for (i = 0; i < m->n; i++) {
            if (plat_pathcasecmp(m->ents[i].file->label, anchor_name) == 0) {
                m->anchor = i;
                break;
            }
        }
    }
    if (primary_name[0] != '\0') {
        m->primary = -1;
        for (i = 0; i < m->n; i++) {
            if (plat_pathcasecmp(m->ents[i].file->label, primary_name) == 0) {
                m->primary = i;
                break;
            }
        }
    }
}

void
folder_state_choose_column(FolderView *m, int sort)
{
    if (m == NULL) {
        return;
    }
    m->sort_dir = m->sort == sort && !m->sort_dir;
    m->sort = sort;
    folder_state_sort(m);
}

void
folder_state_layout_xy(FolderView *m, int pad_x, int pad_y, int cell_w, int cell_h,
                       int content_w)
{
    int cols, i;
    if (m == NULL) {
        return;
    }
    cols = (content_w - pad_x) / cell_w;
    if (cols < 1) {
        cols = 1;
    }
    for (i = 0; i < m->n; i++) {
        m->ents[i].x = pad_x + (i % cols) * cell_w;
        m->ents[i].y = pad_y + (i / cols) * cell_h;
    }
}

void
folder_state_layout_icons(FolderView *m, int content_w)
{
    int cols, i;

    if (m == NULL) {
        return;
    }
    /* Count columns from the top pad so centering does not drop one. */
    cols = (content_w - UI_ICON_VIEW_PAD) / UI_ICON_GRID_W;
    if (cols < 1) {
        cols = 1;
    }
    for (i = 0; i < m->n; i++) {
        m->ents[i].x = UI_ICON_VIEW_X + (i % cols) * UI_ICON_GRID_W;
        m->ents[i].y = UI_ICON_VIEW_PAD + (i / cols) * UI_ICON_GRID_H;
    }
}
void
folder_state_clear_sel(FolderView *m)
{
    int i;
    if (m == NULL) {
        return;
    }
    for (i = 0; i < m->n; i++) {
        m->ents[i].selected = 0;
    }
    m->primary = -1;
    m->anchor = -1;
}

void
folder_state_click_sel(FolderView *m, int idx, int shift, int ctrl)
{
    int i, a, b, t, best, dist, d;

    if (m == NULL || idx < 0 || idx >= m->n) {
        return;
    }
    if (shift) {
        a = m->anchor;
        if (a < 0 || a >= m->n) {
            a = idx;
            m->anchor = idx;
        }
        b = idx;
        if (a > b) {
            t = a;
            a = b;
            b = t;
        }
        if (!ctrl) {
            for (i = 0; i < m->n; i++) {
                m->ents[i].selected = 0;
            }
        }
        for (i = a; i <= b; i++) {
            m->ents[i].selected = 1;
        }
        m->primary = idx;
        return;
    }
    if (ctrl) {
        if (m->ents[idx].selected) {
            m->ents[idx].selected = 0;
            if (m->primary == idx || m->primary < 0 || m->primary >= m->n
                || !m->ents[m->primary].selected) {
                best = -1;
                dist = m->n + 1;
                for (i = 0; i < m->n; i++) {
                    if (!m->ents[i].selected) {
                        continue;
                    }
                    d = i - idx;
                    if (d < 0) {
                        d = -d;
                    }
                    if (d < dist) {
                        dist = d;
                        best = i;
                    }
                }
                m->primary = best;
            }
        } else {
            m->ents[idx].selected = 1;
            m->primary = idx;
        }
        m->anchor = idx;
        return;
    }
    folder_state_clear_sel(m);
    m->ents[idx].selected = 1;
    m->primary = idx;
    m->anchor = idx;
}

int
folder_state_sel_count(const FolderView *m)
{
    int i, n;
    if (m == NULL) {
        return 0;
    }
    n = 0;
    for (i = 0; i < m->n; i++) {
        if (m->ents[i].selected) {
            n++;
        }
    }
    return n;
}

FolderItem *
folder_state_primary(FolderView *m)
{
    if (m == NULL || m->primary < 0 || m->primary >= m->n) {
        return NULL;
    }
    return &m->ents[m->primary];
}
