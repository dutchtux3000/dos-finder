#include <stdlib.h>
#include <string.h>
#include "app/folder_state.h"
#include "platform/plat.h"

/* Bind every slot so a caller can populate a fresh listing before setting n. */
void
folder_state_init(FolderView *v, FolderModel *data)
{
    int i;

    memset(v, 0, sizeof(*v));
    v->data = data;
    v->path = data->path;
    v->n = data->n;
    v->primary = v->anchor = -1;
    for (i = 0; i < FS_MAX_ENTRIES; i++) {
        v->ents[i].file = &data->ents[i];
    }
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
    v = (FolderView *)malloc(sizeof(*v));
    if (v == NULL) {
        fs_model_release(data);
        return NULL;
    }
    folder_state_init(v, data);
    return v;
}

void
folder_state_release(FolderView *v)
{
    if (v != NULL) {
        fs_model_release(v->data);
        free(v);
    }
}

int
folder_state_reload(FolderView *v)
{
    int i, err;

    if (v == NULL) {
        return -1;
    }
    err = fs_model_reload(v->data);
    v->n = v->data->n;
    for (i = 0; i < FS_MAX_ENTRIES; i++) {
        v->ents[i].file = &v->data->ents[i];
        v->ents[i].selected = 0;
    }
    v->primary = v->anchor = -1;
    folder_state_sort(v);
    return err;
}

static int
kind_rank(const FolderEntry *e)
{
    return fs_kind(e);
}

static int
cmp_ent(const FolderEntry *a, const FolderEntry *b, int sort, int dir)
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
            r = plat_pathcasecmp(a->label, b->label);
        }
        break;
    case 2:
        ka = kind_rank(a);
        kb = kind_rank(b);
        if (ka != kb) {
            r = ka - kb;
        } else {
            r = plat_pathcasecmp(a->label, b->label);
        }
        break;
    case 3:
        if (a->mtime < b->mtime) {
            r = -1;
        } else if (a->mtime > b->mtime) {
            r = 1;
        } else {
            r = plat_pathcasecmp(a->label, b->label);
        }
        break;
    default:
        r = plat_pathcasecmp(a->label, b->label);
        break;
    }
    if (dir) {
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
        strncpy(primary_name, m->ents[m->primary].file->label, sizeof(primary_name) - 1);
        primary_name[sizeof(primary_name) - 1] = '\0';
    }
    for (i = 0; i < m->n; i++) {
        for (j = i + 1; j < m->n; j++) {
            if (cmp_ent(m->ents[j].file, m->ents[i].file, m->sort, m->sort_dir) < 0) {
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
folder_state_choose_column(FolderView *m, int sort, int from_list)
{
    if (m == NULL) {
        return;
    }
    /* A new folder is already name, ascending. Treating "same column"
     * as a toggle would turn A-Z into Z-A the first time icon view
     * becomes a list. */
    if (from_list && m->sort == sort) {
        m->sort_dir = !m->sort_dir;
    } else {
        m->sort = sort;
        m->sort_dir = 0;
    }
    m->view = 1;
    folder_state_sort(m);
}

void
folder_state_layout_xy(FolderView *m, int pad, int cell_w, int cell_h, int content_w)
{
    int cols, i;
    if (m == NULL) {
        return;
    }
    cols = (content_w - pad) / cell_w;
    if (cols < 1) {
        cols = 1;
    }
    for (i = 0; i < m->n; i++) {
        m->ents[i].x = pad + (i % cols) * cell_w;
        m->ents[i].y = pad + (i / cols) * cell_h;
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
