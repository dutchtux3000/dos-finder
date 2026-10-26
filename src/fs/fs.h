#ifndef FINDER_FS_H
#define FINDER_FS_H

#define FS_MAX_VOLS     26
#define FS_MAX_ENTRIES  512
#define FS_PATH_N       260
#define FS_OK           0
#define FS_ERR_SANDBOX  1000
#define FS_ERR_CANCEL   1001
#define FS_ERR_SELF     1002
#define FS_ERR_TOOMANY  1003
#define FS_ERR_BADNAME  1004
/* Answers from FsHooks.overwrite. Cancel aborts the whole copy/move. */
#define FS_OW_CANCEL    0
#define FS_OW_REPLACE   1
#define FS_OW_YES_ALL   2
#define FS_OW_NO_ALL    3
#define FS_ATTR_DIR     0x10

typedef struct {
    int present;
    char letter;
    int drive;             /* PLAT_DRIVE_HARD, FLOPPY, or CDROM */
    char label[12];
    unsigned long total_k;
    unsigned long free_k;
    /* 1 after label and sizes were read. Floppy and CD-ROM stay 0 until
     * a listing of that disc succeeds. */
    int media;
    char root[FS_PATH_N];
} Volume;

typedef struct {
    char name83[13];
    char label[32];
    unsigned long size;
    unsigned long mtime;
    unsigned attr;
    int selected;
    int x, y;
} FolderEntry;

typedef struct {
    int in_use;
    int refs;
    char path[FS_PATH_N];
    char title[64];
    int n;
    FolderEntry ents[FS_MAX_ENTRIES];
    unsigned long disk_total_k, disk_free_k;
    int view;      /* 0 icon, 1 list */
    int sort;      /* 0 name, 1 size, 2 kind, 3 date */
    int sort_dir;  /* 0 asc, 1 desc */
    int primary;
    int anchor;
    int truncated;
} FolderModel;

typedef struct {
    int (*pump)(void *ctx);
    /* Live counts while the tree is walked. The first call is (NULL, 0, 0)
     * before the first stat. path is the item just counted. When set, pump
     * may cancel the walk; nothing is copied or deleted yet. */
    void (*discover)(void *ctx, const char *title, const char *path,
                     unsigned long nfiles, unsigned long ndirs);
    void (*begin)(void *ctx, const char *title, unsigned long total);
    /* src is the source. dest is NULL while deleting. */
    void (*update)(void *ctx, const char *src, const char *dest,
                   unsigned long done, unsigned long total,
                   unsigned long n_done, unsigned long n_total);
    void (*end)(void *ctx);
    /* many is 1 when more than one name can conflict. */
    int (*overwrite)(void *ctx, const char *name, int many);
    /* phase 1 is just before a blocking read or write of nbytes.
     * phase 0 is when that transfer returns. NULL skips it.
     * Phase 1 paints before it returns. */
    void (*blocking)(void *ctx, int phase, unsigned long nbytes);
    void *ctx;
} FsHooks;

const char *fs_err_text(int err);

int  fs_init(void);
int  fs_refresh_volumes(void);
int  fs_volume_count(void);
const Volume *fs_volume_at(int i);
const Volume *fs_volume_letter(int letter);
int  fs_volume_is_removable(int letter);
/* Floppy and CD-ROM only. Reads size and label onto that Volume.
 * No-op for a hard disk or an unknown letter. */
void fs_volume_read_media(int letter);
/* List a floppy or CD-ROM. When the listing succeeds, store size and
 * label. When it fails, clear them. 0 when the disc listed. */
int  fs_volume_mount(int letter);
/* Floppy and CD-ROM only. Drops the stored size and label. */
void fs_volume_clear_media(int letter);
int  fs_volume_of(const char *logical);
int  fs_desktop_path(char *out, int n);
int  fs_ensure_desktop(void);
int  fs_list_dir(const char *logical, FolderEntry *ents, int max, int *n);
/* Packed DOS date and time as the UTC time the file list prints.
 * date and time are the FAT words (year since 1980, seconds in steps of 2).
 * A zero or invalid date is 0, which the list shows as "-". */
unsigned long fs_fat_mtime(unsigned int date, unsigned int time);

int  fs_join(char *out, int n, const char *dir, const char *name);
int  fs_parent(const char *path, char *out, int n);
int  fs_basename(const char *path, char *out, int n);
/* Copy path into out. A path of max_chars or fewer is unchanged. A longer
 * path keeps the start of the location and the file name, with "..." between
 * them. max_chars counts bytes. */
void fs_fit_path(char *out, int n, const char *path, int max_chars);
/* 1024-based. Bytes stay whole ("123", "1023"). KB and up show two digits
 * after the decimal, truncated ("1.50K", "2.00MB", "1.00GB", "3.99TB").
 * kb is already kilobytes ("0.00K", "512.00K", "1.00MB"). buf holds the text. */
void fs_format_size(unsigned long bytes, char *buf, int n);
void fs_format_k(unsigned long kb, char *buf, int n);
int  fs_is_text_name(const char *name);
int  fs_is_app_name(const char *name);
/* .BMP, .PCX, .JPG, .JPEG, .PNG, and .GIF, any case. */
int  fs_is_image_name(const char *name);
int  fs_kind(const FolderEntry *e);

FolderModel *fs_model_acquire(const char *logical);
void fs_model_release(FolderModel *m);
int  fs_model_reload(FolderModel *m);
void fs_model_sort(FolderModel *m);
void fs_model_layout_xy(FolderModel *m, int pad, int cell_w, int cell_h, int content_w);
void fs_model_clear_sel(FolderModel *m);
int  fs_model_sel_count(const FolderModel *m);
FolderEntry *fs_model_primary(FolderModel *m);

int  fs_exists(const char *logical);
int  fs_is_dir(const char *logical);
/* Create dir/name. The name must be 8.3. An existing name is EEXIST.
 * Does not invent NEWFOLDR / NEWFOLD1. */
int  fs_mkdir(const char *dir, const char *name);
int  fs_mkdir_newfolder(const char *dir, char *created, int n);
int  fs_duplicate_name(const char *dir, const char *name, char *out, int n);
int  fs_valid_83(const char *name);
int  fs_rename(const char *src, const char *new_name);
int  fs_copy(char *const *srcs, int nsrc, const char *dest_dir, int move, FsHooks *hk);
/* Like fs_copy. dest_names[i], when set, is the name created in dest_dir.
 * A NULL list or entry uses the source base name. A slash or colon in a
 * name is FS_ERR_BADNAME. A destination equal to its source is FS_ERR_SELF
 * and nothing is copied. */
int  fs_copy_as(char *const *srcs, int nsrc, const char *dest_dir,
                char *const *dest_names, int move, FsHooks *hk);
int  fs_delete(char *const *srcs, int nsrc, FsHooks *hk);

#endif
