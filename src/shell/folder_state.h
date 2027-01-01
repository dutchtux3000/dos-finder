#ifndef FINDER_FOLDER_STATE_H
#define FINDER_FOLDER_STATE_H

#include "fs/fs.h"

/* One view's order and presentation. File records stay in the filesystem
 * listing; sorting swaps these references, never the shared records. */
typedef struct {
    FolderRecord *file;
    int selected;
    int x, y;
} FolderItem;

/* One stored comment line. FOLDER_COMMENT_CHARS matches the list column. */
#define FOLDER_COMMENT_CHARS 64
#define FOLDER_COMMENT_N     (FOLDER_COMMENT_CHARS + 1)

typedef struct {
    char text[FOLDER_COMMENT_N];
    unsigned char seen;
} FolderCommentSlot;

typedef struct {
    FolderModel *data;
    char *path; /* Alias of data->path, including after a folder rename. */
    char title[FS_PATH_N];
    int n;
    FolderItem *ents;
    int capacity;
    int show_hidden;
    int longest_label; /* Byte length for the fixed-width list font. */
    int view;          /* 0 icon, 1 list */
    int sort;          /* 0 name, 1 size, 2 kind, 3 date */
    int sort_dir;
    int transient; /* Temporary FTP copy, with no on-disk view preferences. */
    int initial_view, initial_sort, initial_sort_dir;
    int primary, anchor;
    /* First line of a DESCRIPT.ION comment. seen keeps a blank first
     * line ahead of a later row for the same name. Indexed with the
     * listing record, not the sorted row. */
    int comment_file;
    int comment_n;
    FolderCommentSlot *comments;
} FolderView;

static inline void
folder_state_record_view(FolderView *v)
{
    v->initial_view = v->view;
    v->initial_sort = v->sort;
    v->initial_sort_dir = v->sort_dir;
}

/* Bind caller-owned state to a listing; does not acquire a reference.
 * Returns 0 or ENOMEM. Clear caller-owned state with folder_state_clear.
 * File references remain valid until that listing is reloaded/released.
 * Finder opens at most one window for a given listing path. */
int folder_state_init(FolderView *v, FolderModel *data);
void folder_state_clear(FolderView *v);
FolderView *folder_state_acquire(const char *logical);
void folder_state_release(FolderView *v);
/* Reload clears selection and comment text. Callers retaining a
 * selection must snapshot names first, then load comments again. */
int folder_state_reload(FolderView *v);
/* Rebuild from cached records in listing order, clearing selection. */
void folder_state_show_hidden(FolderView *v, int show);
void folder_state_sort(FolderView *v);
/* Repeated columns reverse direction in either view. */
void folder_state_choose_column(FolderView *v, int sort);
int folder_record_compare(const FolderRecord *a, const FolderRecord *b, int sort,
                          int descending);
/* pad_x and pad_y are the first icon's origin. Columns use pad_x. */
void folder_state_layout_xy(FolderView *v, int pad_x, int pad_y, int cell_w, int cell_h,
                            int content_w);
/* Folder icon view. Column count keeps the top pad. The icon is centered. */
void folder_state_layout_icons(FolderView *v, int content_w);
void folder_state_clear_sel(FolderView *v);
/* Shift ranges from anchor; Ctrl toggles; both add a range. */
void folder_state_click_sel(FolderView *v, int idx, int shift, int ctrl);
int folder_state_sel_count(const FolderView *v);
FolderItem *folder_state_primary(FolderView *v);

#endif
