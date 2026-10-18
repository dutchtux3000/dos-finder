#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include "fs/fs.h"
#include "platform/plat.h"

static FolderModel g_models[8];

static int
kind_rank(const FolderEntry *e)
{
    return fs_kind(e);
}

static int
cmp_ent(const FolderEntry *a, const FolderEntry *b, int sort, int dir)
{
    int r, ka, kb;
    r = 0;
    switch (sort) {
    case 1:
        ka = (a->attr & FS_ATTR_DIR) ? 1 : 0;
        kb = (b->attr & FS_ATTR_DIR) ? 1 : 0;
        if (ka != kb) {
            r = kb - ka; /* folders first */
        } else if (a->size < b->size) {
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
fs_model_sort(FolderModel *m)
{
    int i, j;
    FolderEntry tmp;
    if (m == NULL) {
        return;
    }
    for (i = 0; i < m->n; i++) {
        for (j = i + 1; j < m->n; j++) {
            if (cmp_ent(&m->ents[j], &m->ents[i], m->sort, m->sort_dir) < 0) {
                tmp = m->ents[i];
                m->ents[i] = m->ents[j];
                m->ents[j] = tmp;
            }
        }
    }
}

void
fs_model_layout_xy(FolderModel *m, int pad, int cell_w, int cell_h, int content_w)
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

static int
fill_dir_ents(const char *logical, FolderEntry *ents, int max, int *out_n)
{
    char host[PLAT_PATH_N];
    DIR *dp;
    struct dirent *de;
    struct stat st;
    char child[FS_PATH_N], hchild[PLAT_PATH_N];
    int err, n, trunc, nl;

    if (out_n) {
        *out_n = 0;
    }
    if (logical == NULL || ents == NULL || max < 0) {
        return -1;
    }
    err = plat_host_path(logical, host, (int)sizeof(host));
    if (err != 0) {
        return err;
    }
    dp = opendir(host);
    if (dp == NULL) {
        return errno ? errno : ENOENT;
    }
    n = 0;
    trunc = 0;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.' && (de->d_name[1] == '\0'
            || (de->d_name[1] == '.' && de->d_name[2] == '\0'))) {
            continue;
        }
        if (n >= max) {
            trunc = 1;
            break;
        }
        if (fs_join(child, (int)sizeof(child), logical, de->d_name) != 0) {
            continue;
        }
        memset(&ents[n], 0, sizeof(ents[n]));
        nl = (int)strlen(de->d_name);
        if (nl > 31) {
            nl = 31;
        }
        memcpy(ents[n].label, de->d_name, (size_t)nl);
        ents[n].label[nl] = '\0';
        if (nl > 12) {
            nl = 12;
        }
        memcpy(ents[n].name83, de->d_name, (size_t)nl);
        ents[n].name83[nl] = '\0';
        ents[n].attr = 0;
        ents[n].size = 0;
        ents[n].mtime = 0;
        if (plat_host_path(child, hchild, (int)sizeof(hchild)) == 0
            && stat(hchild, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                ents[n].attr |= FS_ATTR_DIR;
            }
            ents[n].size = (unsigned long)st.st_size;
            ents[n].mtime = (unsigned long)st.st_mtime;
        }
        n++;
    }
    closedir(dp);
    if (out_n) {
        *out_n = n;
    }
    return trunc ? FS_ERR_TOOMANY : 0;
}

int
fs_list_dir(const char *logical, FolderEntry *ents, int max, int *n)
{
    return fill_dir_ents(logical, ents, max, n);
}

int
fs_volume_mount(int letter)
{
    char path[4];
    char host[PLAT_PATH_N];
    DIR *dp;
    int err;

    if (letter >= 'a' && letter <= 'z') {
        letter = letter - 'a' + 'A';
    }
    if (!fs_volume_is_removable(letter)) {
        return 0;
    }
    path[0] = (char)letter;
    path[1] = ':';
    path[2] = '/';
    path[3] = '\0';
    err = plat_host_path(path, host, (int)sizeof(host));
    if (err != 0) {
        fs_volume_clear_media(letter);
        return err;
    }
    dp = opendir(host);
    if (dp == NULL) {
        fs_volume_clear_media(letter);
        return errno ? errno : ENOENT;
    }
    closedir(dp);
    fs_volume_read_media(letter);
    if (fs_volume_letter(letter) == NULL || !fs_volume_letter(letter)->media) {
        return -1;
    }
    return 0;
}

static int
path_is_root(const char *path)
{
    if (path == NULL || path[0] == '\0' || path[1] != ':') {
        return 0;
    }
    if (path[2] == '\0') {
        return 1;
    }
    if ((path[2] == '/' || path[2] == '\\') && path[3] == '\0') {
        return 1;
    }
    return 0;
}

int
fs_model_reload(FolderModel *m)
{
    int err, n, letter;
    const Volume *vol;

    if (m == NULL) {
        return -1;
    }
    err = fill_dir_ents(m->path, m->ents, FS_MAX_ENTRIES, &n);
    letter = fs_volume_of(m->path);
    if (err != 0 && err != FS_ERR_TOOMANY) {
        m->n = 0;
        /* The drive itself did not list: no disc. A missing folder
         * inside a disc that is already open leaves the size alone. */
        if (path_is_root(m->path) && fs_volume_is_removable(letter)) {
            fs_volume_clear_media(letter);
            m->disk_total_k = 0;
            m->disk_free_k = 0;
        }
        return err;
    }
    m->n = n;
    m->truncated = (err == FS_ERR_TOOMANY);
    /* Listing succeeded, so the disc is in. Read size and label now. */
    if (fs_volume_is_removable(letter)) {
        fs_volume_read_media(letter);
    }
    vol = fs_volume_letter(letter);
    if (vol) {
        m->disk_total_k = vol->total_k;
        m->disk_free_k = vol->free_k;
    } else {
        plat_disk_space(letter, &m->disk_total_k, &m->disk_free_k);
    }
    fs_model_sort(m);
    if (m->primary >= m->n) {
        m->primary = m->n ? 0 : -1;
    }
    if (m->anchor >= m->n) {
        m->anchor = m->primary;
    }
    return err;
}

FolderModel *
fs_model_acquire(const char *logical)
{
    int i, freei;
    FolderModel *m;
    if (logical == NULL || logical[0] == '\0') {
        return NULL;
    }
    freei = -1;
    for (i = 0; i < 8; i++) {
        if (g_models[i].in_use
            && plat_pathcasecmp(g_models[i].path, logical) == 0) {
            g_models[i].refs++;
            return &g_models[i];
        }
        if (!g_models[i].in_use && freei < 0) {
            freei = i;
        }
    }
    if (freei < 0) {
        return NULL;
    }
    m = &g_models[freei];
    memset(m, 0, sizeof(*m));
    m->in_use = 1;
    m->refs = 1;
    m->primary = -1;
    m->anchor = -1;
    strncpy(m->path, logical, FS_PATH_N - 1);
    fs_basename(logical, m->title, (int)sizeof(m->title));
    if (m->title[0] == '\0' || (m->title[1] == ':' && m->title[2] == '\0')) {
        strncpy(m->title, logical, sizeof(m->title) - 1);
    }
    if (fs_model_reload(m) != 0 && fs_model_reload(m) != FS_ERR_TOOMANY) {
        /* still return model so UI can show empty/error */
    }
    return m;
}

void
fs_model_release(FolderModel *m)
{
    if (m == NULL) {
        return;
    }
    if (m->refs > 0) {
        m->refs--;
    }
    if (m->refs <= 0) {
        m->in_use = 0;
    }
}

void
fs_model_clear_sel(FolderModel *m)
{
    int i;
    if (m == NULL) {
        return;
    }
    for (i = 0; i < m->n; i++) {
        m->ents[i].selected = 0;
    }
    m->primary = -1;
}

int
fs_model_sel_count(const FolderModel *m)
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

FolderEntry *
fs_model_primary(FolderModel *m)
{
    if (m == NULL || m->primary < 0 || m->primary >= m->n) {
        return NULL;
    }
    return &m->ents[m->primary];
}

int
fs_exists(const char *logical)
{
    char host[PLAT_PATH_N];
    struct stat st;
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    return stat(host, &st) == 0;
}

int
fs_is_dir(const char *logical)
{
    char host[PLAT_PATH_N];
    struct stat st;
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return 0;
    }
    if (stat(host, &st) != 0) {
        return 0;
    }
    return S_ISDIR(st.st_mode) ? 1 : 0;
}

/* unit 0 is bytes, then K, MB, GB, TB.
 * Bytes stay a whole number. KB and up show two digits after the decimal,
 * truncated. Two remainder steps keep that hundredth exact on 32-bit longs. */
static void
format_scaled(unsigned long amount, int unit, char *tmp)
{
    static const char *suffix[] = { "", "K", "MB", "GB", "TB" };
    unsigned long rem_hi, rem_lo, sub, frac;

    if (unit < 0) {
        unit = 0;
    }
    if (unit > 4) {
        unit = 4;
    }
    rem_hi = 0;
    rem_lo = 0;
    while (unit < 4 && amount >= 1024ul) {
        rem_lo = rem_hi;
        rem_hi = amount % 1024ul;
        amount /= 1024ul;
        unit++;
    }
    if (unit == 0) {
        sprintf(tmp, "%lu", amount);
        return;
    }
    sub = rem_hi * 1024ul + rem_lo;
    frac = (sub * 100ul) / (1024ul * 1024ul);
    sprintf(tmp, "%lu.%02lu%s", amount, frac, suffix[unit]);
}

static void
format_copy(const char *tmp, char *buf, int n)
{
    int i;

    if (buf == NULL || n < 1) {
        return;
    }
    for (i = 0; i < n - 1 && tmp[i] != '\0'; i++) {
        buf[i] = tmp[i];
    }
    buf[i] = '\0';
}

void
fs_format_size(unsigned long bytes, char *buf, int n)
{
    char tmp[32];

    format_scaled(bytes, 0, tmp);
    format_copy(tmp, buf, n);
}

void
fs_format_k(unsigned long kb, char *buf, int n)
{
    char tmp[32];

    format_scaled(kb, 1, tmp);
    format_copy(tmp, buf, n);
}
