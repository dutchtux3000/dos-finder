#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "fs/fs.h"
#include "fs/description.h"
#include "platform/plat.h"
#include "platform/perf.h"
#include "platform/plat_memory.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif

#define SEARCH_DEPTH_MAX 40
#define SEARCH_CHUNK     4096
#define SEARCH_CARRY_MAX 256

#define READ_NONE   0
#define READ_MATCH  1
#define READ_ERR    (-1)
#define READ_CANCEL (-2)

struct SearchNode {
    char *path;
    int depth;
};

struct SearchWalk {
    const char *name_pat;
    const char *text_pat;
    FsSearchHit *hits;
    FsSearchHit **dynamic_hits;
    int *capacity;
    int max;
    int hits_n;
    int truncated;
    int stop;
    unsigned long nfiles;
    unsigned long ndirs;
    int opened;
    FsHooks *hk;
    struct SearchNode *stack;
    int sp;
    int scap;
};

static int
norm_loc(const char *in, char *out, int n)
{
    char tmp[FS_PATH_N];
    int i, len;

    if (in == NULL || in[0] == '\0' || out == NULL || n < 4) {
        return -1;
    }
    tmp[0] = '\0';
    tmp[1] = '\0';
    len = 0;
    for (i = 0; in[i] != '\0'; i++) {
        if (len >= FS_PATH_N - 1) {
            return -1;
        }
        tmp[len++] = (in[i] == '\\') ? '/' : in[i];
    }
    tmp[len] = '\0';
    if (len >= 2 && tmp[1] == ':' && len == 2) {
        tmp[2] = '/';
        tmp[3] = '\0';
        len = 3;
    }
    while (len > 3 && tmp[len - 1] == '/') {
        tmp[--len] = '\0';
    }
    if (tmp[1] == ':' && tmp[0] >= 'a' && tmp[0] <= 'z') {
        tmp[0] = (char)(tmp[0] - 'a' + 'A');
    }
    if (len >= n) {
        return -1;
    }
    memcpy(out, tmp, (size_t)len + 1);
    return 0;
}

static int
fold_byte(unsigned char c)
{
    if (c >= 'A' && c <= 'Z') {
        return (int)(c - 'A' + 'a');
    }
    return (int)c;
}

static int
bytes_match(const unsigned char *hay, size_t hlen, const unsigned char *nd, size_t nlen)
{
    size_t i, j;

    if (nlen == 0) {
        return 1;
    }
    if (hay == NULL || hlen < nlen) {
        return 0;
    }
    for (i = 0; i + nlen <= hlen; i++) {
        for (j = 0; j < nlen; j++) {
            if (fold_byte(hay[i + j]) != fold_byte(nd[j])) {
                break;
            }
        }
        if (j == nlen) {
            return 1;
        }
    }
    return 0;
}

static int
name_has(const char *hay, const char *needle)
{
    size_t hlen, nlen, i, j;

    if (needle == NULL || needle[0] == '\0') {
        return 1;
    }
    if (hay == NULL) {
        return 0;
    }
    hlen = strlen(hay);
    nlen = strlen(needle);
    for (i = 0; i + nlen <= hlen; i++) {
        for (j = 0; j < nlen; j++) {
            if (fold_byte((unsigned char)hay[i + j])
                != fold_byte((unsigned char)needle[j])) {
                break;
            }
        }
        if (j == nlen) {
            return 1;
        }
    }
    return 0;
}

static int
name_wild(const char *pat)
{
    const char *p;

    if (pat == NULL) {
        return 0;
    }
    for (p = pat; *p != '\0'; p++) {
        if (*p == '*' || *p == '?') {
            return 1;
        }
    }
    return 0;
}

/* * is any run of characters. ? is one character. The whole name must match. */
static int
glob_match(const char *name, const char *pat)
{
    const char *star;
    const char *back;

    star = NULL;
    back = name;
    if (name == NULL || pat == NULL) {
        return 0;
    }
    while (*name != '\0') {
        if (*pat == '*') {
            star = pat++;
            back = name;
            continue;
        }
        if (*pat == '?'
            || (*pat != '\0'
                && fold_byte((unsigned char)*name) == fold_byte((unsigned char)*pat))) {
            name++;
            pat++;
            continue;
        }
        if (star != NULL) {
            pat = star + 1;
            name = ++back;
            continue;
        }
        return 0;
    }
    while (*pat == '*') {
        pat++;
    }
    return *pat == '\0';
}

static int
name_match(const char *name, const char *pat)
{
    if (pat == NULL || pat[0] == '\0') {
        return 1;
    }
    if (name_wild(pat)) {
        return glob_match(name, pat);
    }
    return name_has(name, pat);
}

static int
pump_cancel(FsHooks *hk)
{
    if (hk != NULL && hk->pump != NULL && hk->pump(hk->ctx) != 0) {
        return 1;
    }
    return 0;
}

static void
tell(struct SearchWalk *w, const char *path)
{
    /* The shared discover hook has two counts. Search stores the hits
     * found so far in the file count and the entries examined so far in
     * the folder count. The progress window reads that pair when the
     * title is Search. Copy and delete still pass real file and folder
     * counts under their own titles. */
    if (w->hk != NULL && w->hk->discover != NULL) {
        w->hk->discover(w->hk->ctx, "Search", path, (unsigned long)w->hits_n,
                        w->nfiles + w->ndirs);
        w->opened = 1;
    }
}

static void
log_search(unsigned long started, const char *loc, int hits, unsigned long walked,
           int err)
{
    plat_log_step(started, "search %s: %d hits, error %d (%s)", loc != NULL ? loc : "",
                  hits, err, fs_err_text(err));
    if (perf_on()) {
        perf_task(PERF_TASK_SEARCH, plat_msec() - started, walked, NULL);
    }
}

static void
log_read(const char *path, int err)
{
    plat_log("search read %s: error %d (%s)", path != NULL ? path : "", err,
             fs_err_text(err));
}

static void
log_list(const char *path, int err)
{
    plat_log("search list %s: error %d (%s)", path != NULL ? path : "", err,
             fs_err_text(err));
}

static int
file_has(struct SearchWalk *w, const char *path)
{
    const unsigned char *nd;
    unsigned char stack_win[SEARCH_CARRY_MAX + SEARCH_CHUNK];
    unsigned char chunk[SEARCH_CHUNK];
    unsigned char *win;
    void *data;
    char host[PLAT_PATH_N];
    size_t nlen, carry_n, wlen, wcap;
    unsigned long zlen;
    ssize_t nread;
    int fd, st, found, own;

    nd = (const unsigned char *)w->text_pat;
    nlen = strlen(w->text_pat);
    if (nlen == 0) {
        return READ_MATCH;
    }
    if (pump_cancel(w->hk)) {
        return READ_CANCEL;
    }
    if (fs_zip_is_inside(path)) {
        data = NULL;
        zlen = 0;
        st = fs_zip_read(path, &data, &zlen);
        if (st != 0) {
            log_read(path, st);
            free(data);
            return READ_ERR;
        }
        found = bytes_match((const unsigned char *)data, (size_t)zlen, nd, nlen);
        free(data);
        return found ? READ_MATCH : READ_NONE;
    }
    if (plat_host_path(path, host, (int)sizeof(host)) != 0) {
        log_read(path, FS_ERR_SANDBOX);
        return READ_ERR;
    }
    fd = open(host, O_RDONLY | O_BINARY);
    if (fd < 0) {
        log_read(path, errno ? errno : EIO);
        return READ_ERR;
    }
    carry_n = nlen - 1;
    wcap = carry_n + SEARCH_CHUNK;
    own = 0;
    win = stack_win;
    if (wcap > sizeof(stack_win)) {
        win = (unsigned char *)malloc(wcap);
        if (win == NULL) {
            close(fd);
            log_read(path, ENOMEM);
            return READ_ERR;
        }
        own = 1;
    }
    wlen = 0;
    found = READ_NONE;
    while ((nread = read(fd, chunk, sizeof(chunk))) > 0) {
        if (pump_cancel(w->hk)) {
            found = READ_CANCEL;
            break;
        }
        if (wlen + (size_t)nread > wcap) {
            nread = (ssize_t)(wcap - wlen);
        }
        memcpy(win + wlen, chunk, (size_t)nread);
        wlen += (size_t)nread;
        if (bytes_match(win, wlen, nd, nlen)) {
            found = READ_MATCH;
            break;
        }
        if (wlen > carry_n) {
            memmove(win, win + (wlen - carry_n), carry_n);
            wlen = carry_n;
        }
    }
    if (nread < 0 && found == READ_NONE) {
        log_read(path, errno ? errno : EIO);
        found = READ_ERR;
    }
    close(fd);
    if (own) {
        free(win);
    }
    return found;
}

static void
copy_bounded(char *dst, int n, const char *src)
{
    int i;

    if (n < 1) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    for (i = 0; i < n - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static int
add_hit(struct SearchWalk *w, const FolderRecord *e, const char *path)
{
    FsSearchHit *h;

    if (w->hits_n >= w->max) {
        w->truncated = 1;
        w->stop = 1;
        return 1;
    }
    if (w->dynamic_hits != NULL && w->hits_n >= *w->capacity) {
        FsSearchHit *grown;
        int cap;

        cap = *w->capacity > 0 ? *w->capacity * 2 : 16;
        if (cap > w->max) {
            cap = w->max;
        }
        grown = (FsSearchHit *)plat_block_realloc(w->hits,
                                                  (unsigned long)cap * sizeof(*grown));
        if (grown == NULL) {
            w->stop = 3;
            return 1;
        }
        w->hits = grown;
        *w->dynamic_hits = grown;
        *w->capacity = cap;
    }
    h = &w->hits[w->hits_n];
    memset(h, 0, sizeof(*h));
    copy_bounded(h->name, FS_NAME_N, e->label);
    copy_bounded(h->path, FS_PATH_N, path);
    h->size = e->size;
    h->mtime = e->mtime;
    h->attr = e->attr;
    w->hits_n++;
    return 0;
}

static int
push_node(struct SearchWalk *w, const char *path, int depth)
{
    struct SearchNode *grown;
    char *copy;
    int ncap;

    if (w->sp >= w->scap) {
        ncap = (w->scap == 0) ? 32 : w->scap * 2;
        grown = (struct SearchNode *)realloc(w->stack, (size_t)ncap * sizeof(*grown));
        if (grown == NULL) {
            return -1;
        }
        w->stack = grown;
        w->scap = ncap;
    }
    copy = (char *)malloc(strlen(path) + 1);
    if (copy == NULL) {
        return -1;
    }
    strcpy(copy, path);
    w->stack[w->sp].path = copy;
    w->stack[w->sp].depth = depth;
    w->sp++;
    return 0;
}

static void
free_stack(struct SearchWalk *w)
{
    int i;

    for (i = 0; i < w->sp; i++) {
        free(w->stack[i].path);
        w->stack[i].path = NULL;
    }
    free(w->stack);
    w->stack = NULL;
    w->sp = 0;
    w->scap = 0;
}

struct CommentMark {
    const FolderRecord *ents;
    const char *needle;
    unsigned char *marks;
    struct SearchWalk *walk;
    size_t nlen;
    int n;
};

static int
dot_name(const char *name)
{
    if (name == NULL) {
        return 1;
    }
    if (name[0] == '.' && name[1] == '\0') {
        return 1;
    }
    if (name[0] == '.' && name[1] == '.' && name[2] == '\0') {
        return 1;
    }
    return 0;
}

static void
log_comment(const char *dir, int err)
{
    char side[FS_PATH_N];

    if (dir != NULL && fs_join(side, (int)sizeof(side), dir, DESC_NAME) == 0) {
        log_read(side, err);
        return;
    }
    log_read(dir, err);
}

/* 0 and *name set when the listing has one sidecar file. EEXIST when
 * more than one spelling is present. */
static int
find_listed_sidecar(const FolderRecord *ents, int n, const char **name)
{
    int i, found;

    *name = NULL;
    found = 0;
    for (i = 0; i < n; i++) {
        if ((ents[i].attr & FS_ATTR_DIR) != 0) {
            continue;
        }
        if (plat_pathcasecmp(ents[i].label, DESC_NAME) != 0) {
            continue;
        }
        *name = ents[i].label;
        found++;
    }
    if (found > 1) {
        return EEXIST;
    }
    return 0;
}

static int
comment_visit(void *ctx, const char *name, const char *text)
{
    struct CommentMark *mark;
    int i;

    mark = (struct CommentMark *)ctx;
    if (text == NULL
        || !bytes_match((const unsigned char *)text, strlen(text),
                        (const unsigned char *)mark->needle, mark->nlen)) {
        return 0;
    }
    for (i = 0; i < mark->n; i++) {
        if (plat_pathcasecmp(mark->ents[i].label, name) == 0) {
            mark->marks[i] = 1;
        }
    }
    return 0;
}

static int
comment_pump(void *ctx)
{
    struct CommentMark *mark;

    mark = (struct CommentMark *)ctx;
    return pump_cancel(mark->walk->hk);
}

/* Search in text also matches the comment Get Info shows.
 * An empty text pattern does not open the sidecar, so a filename
 * search leaves comments unread. Trash hides DESCRIPT.ION from its
 * listing, so that folder is resolved even when the name is absent. */
static unsigned char *
comment_marks(struct SearchWalk *w, const char *dir, const FolderRecord *ents, int nn,
              int listing_truncated)
{
    struct CommentMark mark;
    const char *side_name;
    unsigned char *marks;
    int err;

    if (nn <= 0 || w->text_pat[0] == '\0') {
        return NULL;
    }
    side_name = NULL;
    err = find_listed_sidecar(ents, nn, &side_name);
    if (err != 0) {
        log_comment(dir, err);
        return NULL;
    }
    if (side_name == NULL && !listing_truncated && !fs_trash_is(dir)) {
        return NULL;
    }
    if (pump_cancel(w->hk)) {
        w->stop = 2;
        return NULL;
    }
    marks = (unsigned char *)calloc((size_t)nn, 1);
    if (marks == NULL) {
        w->stop = 3;
        return NULL;
    }
    memset(&mark, 0, sizeof(mark));
    mark.ents = ents;
    mark.n = nn;
    mark.needle = w->text_pat;
    mark.nlen = strlen(w->text_pat);
    mark.marks = marks;
    mark.walk = w;
    err = desc_each_comment(dir, side_name, comment_visit, comment_pump, &mark);
    if (err == FS_ERR_CANCEL || err == ENOMEM) {
        w->stop = err == FS_ERR_CANCEL ? 2 : 3;
        free(marks);
        return NULL;
    }
    if (err != 0) {
        log_comment(dir, err);
    }
    return marks;
}

static void
process_listing(struct SearchWalk *w, const char *dir, FolderRecord *ents, int nn,
                int depth, int listing_truncated)
{
    FolderRecord *e;
    unsigned char *marks;
    char child[FS_PATH_N];
    int i, is_dir, is_track, got;
    int name_ok, comment_ok;

    marks = comment_marks(w, dir, ents, nn, listing_truncated);
    if (w->stop != 0) {
        free(marks);
        return;
    }
    for (i = 0; i < nn; i++) {
        e = &ents[i];
        if (dot_name(e->label)) {
            continue;
        }
        if (pump_cancel(w->hk)) {
            w->stop = 2;
            free(marks);
            return;
        }
        if (fs_join(child, (int)sizeof(child), dir, e->label) != 0) {
            log_list(dir, ENAMETOOLONG);
            continue;
        }
        is_dir = (e->attr & FS_ATTR_DIR) != 0;
        is_track = (e->attr & FS_ATTR_TRACK) != 0;
        comment_ok = marks != NULL && marks[i] != 0;
        name_ok = name_match(e->label, w->name_pat);
        if (name_ok && (w->text_pat[0] == '\0' || comment_ok)) {
            if (add_hit(w, e, child)) {
                free(marks);
                return;
            }
        } else if (name_ok && !is_dir && !is_track) {
            got = file_has(w, child);
            if (got == READ_CANCEL) {
                w->stop = 2;
                free(marks);
                return;
            }
            if (got == READ_MATCH && add_hit(w, e, child)) {
                free(marks);
                return;
            }
        }
        if (is_dir && !is_track) {
            if (depth + 1 >= SEARCH_DEPTH_MAX) {
                plat_log("search depth %s", child);
            } else if (push_node(w, child, depth + 1) != 0) {
                log_list(child, ENOMEM);
            }
        }
        if (is_dir) {
            w->ndirs++;
        } else {
            w->nfiles++;
        }
        tell(w, child);
        if (pump_cancel(w->hk)) {
            w->stop = 2;
            free(marks);
            return;
        }
    }
    free(marks);
}

static int
search_impl(const char *name_pat, const char *location, const char *text_pat,
            FsSearchHit *hits, int max, int *n, int *truncated, FsHooks *hk,
            FsSearchHit **dynamic_hits, int *capacity)
{
    struct SearchWalk w;
    FolderListing listing;
    char loc[FS_PATH_N];
    char *dir;
    unsigned long started;
    int err, depth, letter, list_err;

    if (n != NULL) {
        *n = 0;
    }
    if (truncated != NULL) {
        *truncated = 0;
    }
    if ((hits == NULL && dynamic_hits == NULL) || n == NULL || max < 1
        || location == NULL) {
        return EINVAL;
    }
    if (name_pat == NULL) {
        name_pat = "";
    }
    if (text_pat == NULL) {
        text_pat = "";
    }
    if (name_pat[0] == '\0' && text_pat[0] == '\0') {
        return EINVAL;
    }
    if (norm_loc(location, loc, (int)sizeof(loc)) != 0) {
        return EINVAL;
    }
    started = plat_msec();
    memset(&listing, 0, sizeof(listing));
    letter = fs_volume_of(loc);
    if (fs_volume_is_removable(letter)) {
        plat_log("search drive %c: query", letter);
    }
    if (!fs_zip_contains(loc) && !fs_is_dir(loc)) {
        fs_listing_clear(&listing);
        log_search(started, loc, 0, 0, ENOENT);
        return ENOENT;
    }
    memset(&w, 0, sizeof(w));
    w.name_pat = name_pat;
    w.text_pat = text_pat;
    w.hits = hits;
    w.dynamic_hits = dynamic_hits;
    w.capacity = capacity;
    w.max = max;
    w.hk = hk;
    list_err = fs_listing_read(&listing, loc);
    if (list_err != 0 && list_err != FS_ERR_TOOMANY) {
        fs_listing_clear(&listing);
        log_search(started, loc, 0, 0, list_err);
        return list_err;
    }
    if (list_err == FS_ERR_TOOMANY) {
        w.truncated = 1;
    }
    tell(&w, NULL);
    process_listing(&w, loc, listing.ents, listing.n, 0, list_err == FS_ERR_TOOMANY);
    while (w.stop == 0 && w.sp > 0) {
        w.sp--;
        dir = w.stack[w.sp].path;
        depth = w.stack[w.sp].depth;
        w.stack[w.sp].path = NULL;
        list_err = fs_listing_read(&listing, dir);
        if (list_err != 0 && list_err != FS_ERR_TOOMANY) {
            log_list(dir, list_err);
            free(dir);
            if (list_err == ENOMEM) {
                w.stop = 3;
                break;
            }
            continue;
        }
        if (list_err == FS_ERR_TOOMANY) {
            w.truncated = 1;
        }
        process_listing(&w, dir, listing.ents, listing.n, depth,
                        list_err == FS_ERR_TOOMANY);
        free(dir);
    }
    if (w.opened && hk != NULL && hk->end != NULL) {
        hk->end(hk->ctx);
    }
    free_stack(&w);
    fs_listing_clear(&listing);
    *n = w.hits_n;
    if (truncated != NULL) {
        *truncated = w.truncated;
    }
    if (w.stop == 3) {
        err = ENOMEM;
    } else if (w.stop == 2) {
        err = FS_ERR_CANCEL;
    } else if (w.stop == 1 || w.truncated) {
        err = FS_ERR_TOOMANY;
    } else {
        err = 0;
    }
    log_search(started, loc, w.hits_n, w.nfiles + w.ndirs, err);
    return err;
}

int
fs_search(const char *name_pat, const char *location, const char *text_pat,
          FsSearchHit *hits, int max, int *n, int *truncated, FsHooks *hk)
{
    return search_impl(name_pat, location, text_pat, hits, max, n, truncated, hk, NULL,
                       NULL);
}

int
fs_search_dynamic(const char *name_pat, const char *location, const char *text_pat,
                  FsSearchHit **hits, int *capacity, int max, int *n, int *truncated,
                  FsHooks *hk)
{
    if (hits == NULL || capacity == NULL || max < 1 || max > FS_MAX_ENTRIES
        || *capacity < 0 || *capacity > FS_MAX_ENTRIES
        || ((*hits == NULL) != (*capacity == 0))) {
        return EINVAL;
    }
    return search_impl(name_pat, location, text_pat, *hits, max, n, truncated, hk, hits,
                       capacity);
}

int
fs_search_default_location(const char *front_folder, const char *top_folder,
                           const char *install_dir, char *out, int n)
{
    const char *src;
    char norm[FS_PATH_N];
    int letter;

    if (out == NULL || n < 4) {
        return -1;
    }
    out[0] = '\0';
    src = NULL;
    if (front_folder != NULL && front_folder[0] != '\0') {
        src = front_folder;
    } else if (top_folder != NULL && top_folder[0] != '\0') {
        src = top_folder;
    }
    if (src != NULL) {
        if (norm_loc(src, norm, (int)sizeof(norm)) != 0 || (int)strlen(norm) >= n) {
            return -1;
        }
        memcpy(out, norm, strlen(norm) + 1);
        return 0;
    }
    letter = 'C';
    if (install_dir != NULL && install_dir[0] != '\0') {
        letter = (unsigned char)install_dir[0];
        if (letter >= 'a' && letter <= 'z') {
            letter = letter - 'a' + 'A';
        }
        if (letter < 'A' || letter > 'Z'
            || (install_dir[1] != ':' && install_dir[1] != '/'
                && install_dir[1] != '\\')) {
            letter = 'C';
        }
    }
    out[0] = (char)letter;
    out[1] = ':';
    out[2] = '/';
    out[3] = '\0';
    return 0;
}
