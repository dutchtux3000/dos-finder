#include <errno.h>
#include <stddef.h>
#include <string.h>

#include "fs/description.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "shell/folder_comments.h"
#include "ui/ui_metrics.h"

_Static_assert(FOLDER_COMMENT_CHARS == UI_LIST_COMMENT_CHARS, "list comment width");
_Static_assert(UI_LIST_COL_COMMENT == 200, "list comment pixels");

typedef struct {
    FolderView *view;
    int exact;
    int filled;
} CommentFill;

static void
clear_cache(FolderView *v)
{
    plat_block_free(v->comments);
    v->comments = NULL;
    v->comment_n = 0;
    v->comment_file = 0;
}

static void
comment_label(const FolderView *v, char *label, int n)
{
    if (fs_join(label, n, v->path, DESC_NAME) != 0) {
        strncpy(label, v->path, (size_t)n - 1);
        label[n - 1] = '\0';
    }
}

static int
names_match(const char *a, const char *b, int exact)
{
    if (a == NULL || b == NULL) {
        return 0;
    }
    if (exact) {
        return strcmp(a, b) == 0;
    }
    return plat_pathcasecmp(a, b) == 0;
}

static int
ensure_slots(FolderView *v)
{
    int n;

    if (v->comments != NULL) {
        return 0;
    }
    n = v->data->listing.n;
    if (n <= 0) {
        return 0;
    }
    if (n > FS_MAX_ENTRIES) {
        return EINVAL;
    }
    v->comments =
        (FolderCommentSlot *)plat_block_alloc((unsigned long)n * sizeof(*v->comments));
    if (v->comments == NULL) {
        return ENOMEM;
    }
    memset(v->comments, 0, (size_t)n * sizeof(*v->comments));
    v->comment_n = n;
    return 0;
}

static int
comment_visit(void *ctx, const char *name, const char *text)
{
    CommentFill *fill;
    FolderListing *listing;
    int i, err;

    fill = (CommentFill *)ctx;
    err = ensure_slots(fill->view);
    if (err != 0) {
        return err;
    }
    listing = &fill->view->data->listing;
    for (i = 0; i < listing->n; i++) {
        if (!names_match(listing->ents[i].label, name, fill->exact)) {
            continue;
        }
        if (fill->view->comments == NULL) {
            return 0;
        }
        if (fill->view->comments[i].seen) {
            return 0;
        }
        folder_comment_first_line(fill->view->comments[i].text,
                                  (int)sizeof(fill->view->comments[i].text), text);
        fill->view->comments[i].seen = 1;
        fill->filled++;
        return 0;
    }
    return 0;
}

static int
finish_sync(FolderView *v, int present, int rows, int err, unsigned long started,
            const char *label)
{
    if (err == ENOMEM) {
        clear_cache(v);
    } else if (present) {
        v->comment_file = 1;
    } else {
        clear_cache(v);
    }
    if (present || err != 0) {
        plat_log_step(started, "read comments %s: %d rows, error %d",
                      label != NULL ? label : "?", rows, err);
    }
    if (err == ENOMEM) {
        return ENOMEM;
    }
    return 0;
}

int
folder_list_shows_comment(int content_w, int enabled, int has_file)
{
    int need;

    if (!enabled || !has_file) {
        return 0;
    }
    need = FOLDER_LIST_NAME_MIN + UI_LIST_COL_SIZE + UI_LIST_COL_KIND + UI_LIST_COL_DATE
           + UI_LIST_COL_COMMENT;
    return content_w >= need;
}

void
folder_comment_first_line(char *dst, int dst_n, const char *text)
{
    int i, limit;

    if (dst == NULL || dst_n <= 0) {
        return;
    }
    dst[0] = '\0';
    if (text == NULL) {
        return;
    }
    limit = dst_n - 1;
    if (limit > FOLDER_COMMENT_CHARS) {
        limit = FOLDER_COMMENT_CHARS;
    }
    for (i = 0; i < limit; i++) {
        if (text[i] == '\0' || text[i] == '\n' || text[i] == '\r') {
            break;
        }
        dst[i] = text[i];
    }
    dst[i] = '\0';
}

const char *
folder_comments_text(const FolderView *v, const FolderRecord *file)
{
    ptrdiff_t idx;

    if (v == NULL || file == NULL || v->comments == NULL || v->data == NULL
        || v->data->listing.ents == NULL) {
        return "";
    }
    idx = file - v->data->listing.ents;
    if (idx < 0 || idx >= v->comment_n || !v->comments[idx].seen) {
        return "";
    }
    return v->comments[idx].text;
}

void
folder_comments_mark_present(FolderView *v)
{
    if (v == NULL) {
        return;
    }
    clear_cache(v);
    v->comment_file = 1;
}

int
folder_comments_sync(FolderView *v, int enabled)
{
    CommentFill fill;
    char label[FS_PATH_N];
    unsigned long started;
    int present, err;

    if (v == NULL || v->data == NULL || v->path == NULL) {
        return EINVAL;
    }
    clear_cache(v);
    if (!enabled) {
        return 0;
    }
    present = 0;
    fill.view = v;
    fill.exact = 0;
    fill.filled = 0;
    comment_label(v, label, (int)sizeof(label));
    started = plat_msec();
    err =
        desc_each_comment_present(v->path, NULL, comment_visit, NULL, &fill, &present);
    return finish_sync(v, present, fill.filled, err, started, label);
}

int
folder_comments_sync_file(FolderView *v, FILE *file, int exact, const char *label)
{
    CommentFill fill;
    unsigned long started;
    int err;

    if (v == NULL || v->data == NULL || file == NULL) {
        return EINVAL;
    }
    clear_cache(v);
    v->comment_file = 1;
    fill.view = v;
    fill.exact = exact;
    fill.filled = 0;
    started = plat_msec();
    err = desc_walk_file(file, comment_visit, NULL, &fill);
    return finish_sync(v, 1, fill.filled, err, started, label);
}
