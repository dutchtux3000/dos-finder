#ifndef FINDER_FS_H
#define FINDER_FS_H

#define FS_MAX_VOLS     26
#define FS_MAX_MODELS   16
#define FS_MAX_ENTRIES  2048
#define FS_PATH_N       260
#define FS_NAME_N       256
#define FS_OK           0
#define FS_ERR_SANDBOX  1000
#define FS_ERR_CANCEL   1001
#define FS_ERR_SELF     1002
#define FS_ERR_TOOMANY  1003
#define FS_ERR_BADNAME  1004
#define FS_ERR_NOTZIP   1010
#define FS_ERR_ZIPAES   1011
#define FS_ERR_ZIPPASS  1012
#define FS_ERR_ZIPSEEK  1013
#define FS_ERR_ZIPMETHOD 1014
#define FS_ERR_ORIGIN   1015
#define FS_ERR_HOME     1016
#define FS_ERR_NOTRASH  1017
#define FS_ERR_INCOMPLETE 1018
/* Answers from FsHooks.overwrite. Cancel aborts the whole copy/move. */
#define FS_OW_CANCEL    0
#define FS_OW_REPLACE   1
#define FS_OW_YES_ALL   2
#define FS_OW_NO_ALL    3
#define FS_ATTR_DIR     0x10
/* DOS read-only attribute. Same value as PLAT_ATTR_RDONLY.
 * Listings keep it on a file or a directory. The folder-window
 * lock is the open folder. The icon badge uses this bit on a
 * child when that open folder can still be written. */
#define FS_ATTR_RDONLY  0x01
#define FS_ATTR_HIDDEN  0x02
/* Above the DOS attribute byte. An audio-CD track is not a file. */
#define FS_ATTR_TRACK   0x100
/* A listing supplied the modification date without a time of day. */
#define FS_ATTR_DATE_ONLY 0x200
/* The listing came from an archive. A member can itself have a .ZIP name. */
#define FS_ATTR_ZIP_MEMBER 0x400

typedef struct {
    int present;
    char letter;
    int drive; /* PLAT_DRIVE_HARD, FLOPPY, or CDROM */
    char label[12];
    unsigned long total_k;
    unsigned long free_k;
    /* 1 after size or label was read. Floppy and CD-ROM stay 0 until
     * a listing of that disc succeeds. Unavailable sizes remain zero. */
    int media;
    char root[FS_PATH_N];
} Volume;

typedef struct {
    char label[FS_NAME_N];
    unsigned long size;
    unsigned long mtime;
    unsigned attr;
} FolderEntry;

/* Owned listings keep names once, at their actual length. Borrowed label
 * pointers and record pointers expire on reload or clear. */
typedef struct {
    const char *label;
    unsigned long size;
    unsigned long mtime;
    unsigned attr;
} FolderRecord;

typedef struct {
    FolderRecord *ents;
    int n, capacity;
    char *names;
    unsigned long names_used, names_capacity;
    int truncated;
} FolderListing;

typedef struct {
    int in_use;
    int refs;
    char path[FS_PATH_N];
    FolderListing listing;
    unsigned long disk_total_k, disk_free_k;
    /* Last reload error. 0 when the list succeeded or was only truncated. */
    int load_err;
} FolderModel;

typedef struct {
    int (*pump)(void *ctx);
    /* Live counts while the tree is walked. The first call is (NULL, 0, 0)
     * before the first stat. path is the item just counted. Copy, move,
     * delete, extract, and compress pass file and folder counts. Search
     * passes the hit count and the entries examined in those two arguments.
     * When set, pump may cancel the walk; nothing is copied or deleted yet. */
    void (*discover)(void *ctx, const char *title, const char *path,
                     unsigned long nfiles, unsigned long ndirs);
    void (*begin)(void *ctx, const char *title, unsigned long total);
    /* src is the source. dest is NULL while deleting.
     * done and total are bytes written to the destination, out of how
     * many will be written. When that running total is not known, they
     * are this item only: bytes of this item written, out of its size.
     * n_done and n_total stay the item counts either way. */
    void (*update)(void *ctx, const char *src, const char *dest, unsigned long done,
                   unsigned long total, unsigned long n_done, unsigned long n_total);
    void (*end)(void *ctx);
    /* many is 1 when more than one name can conflict. */
    int (*overwrite)(void *ctx, const char *name, int many);
    /* phase 1 is just before a blocking read or write of nbytes.
     * phase 0 is when that transfer returns. NULL skips it.
     * Phase 1 paints before it returns. */
    void (*blocking)(void *ctx, int phase, unsigned long nbytes);
    /* Called once before ZIP extraction/copy writes when names need shortening or
     * conversion for the destination. 1 continues; 0 cancels without writes.
     * NULL refuses conversions. */
    int (*rename_names)(void *ctx);
    /* A completed top-level move and its actual destination. */
    void (*moved)(void *ctx, const char *from, const char *to);
    void *ctx;
    /* Resolve a conflicting DESCRIPT.ION row before replacing the item. */
    int (*replace_description)(void *ctx, const char *path);
} FsHooks;

const char *fs_err_text(int err);

int fs_init(void);
int fs_refresh_volumes(void);
int fs_volume_count(void);
const Volume *fs_volume_at(int i);
const Volume *fs_volume_letter(int letter);
int fs_volume_is_removable(int letter);
/* FAT labels: 1-11 characters, internal spaces allowed, stored uppercase. */
int fs_valid_volume_label(const char *label);
int fs_volume_rename(int letter, const char *label);
/* Floppy and CD-ROM only. Reads size and label onto that Volume.
 * No-op for a hard disk or an unknown letter. */
void fs_volume_read_media(int letter);
/* List a floppy or CD-ROM. When the listing succeeds, store size and
 * label. When it fails, clear them. 0 when the disc listed. */
int fs_volume_mount(int letter);
/* Floppy and CD-ROM only. Drops the stored size and label. */
void fs_volume_clear_media(int letter);
int fs_volume_of(const char *logical);
int fs_desktop_path(char *out, int n);
int fs_ensure_desktop(void);
/* Trash root of the hard disk that holds the program. -1 when that
 * drive is not a connected hard disk. */
int fs_trash_path(char *out, int n);
/* Trash root of one connected hard disk: X:/TRASH. -1 for a floppy,
 * a CD-ROM, or a drive that is not connected. */
int fs_trash_for(int letter, char *out, int n);
/* 1 when path is the trash root of a connected hard disk. */
int fs_trash_is(const char *path);
/* 1 when path is that folder, or any path inside it. */
int fs_in_trash(const char *path);
/* 1 for TRASH.MAP and TRASH.TMP. Those files record origins. They are
 * not thrown-away items. */
int fs_trash_private_name(const char *name);
/* Move a leftover X:/TRASH.MAP into X:/TRASH when that folder exists.
 * A floppy, a CD-ROM, or a missing folder is left alone. */
void fs_trash_adopt_root(int letter);
/* Create X:/TRASH on every connected hard disk. A file named TRASH is
 * ENOTDIR. Floppy and CD-ROM drives are skipped. Finder does not call
 * this at startup. A move creates the folder on the disk that receives
 * an item. */
int fs_ensure_trash(void);
/* 0 when every hard-disk Trash is missing or empty, -1 on a read error,
 * otherwise the number of thrown-away items across those folders.
 * TRASH.MAP and TRASH.TMP are not counted. Cached. */
int fs_trash_count(void);
void fs_trash_invalidate(void);
/* Move each item into the Trash folder on its own hard disk. That folder
 * is created at the drive root when an item is placed there. A name
 * already there is kept under another name. Items already in that Trash
 * are skipped and do not create a folder. A floppy, a CD-ROM, or any
 * other drive is FS_ERR_NOTRASH and nothing is written. Does not ask.
 * Callers do not pass a zip entry. */
int fs_trash_move(char *const *srcs, int nsrc, FsHooks *hk);
/* Move direct Trash children back to the recorded original folder. */
int fs_trash_put_away(char *const *srcs, int nsrc, FsHooks *hk);
/* Delete thrown-away items in every hard-disk Trash. The folders stay.
 * TRASH.MAP is removed with them and is not listed as an item. */
int fs_trash_empty(FsHooks *hk);
/* Keep TRASH.MAP aligned with a move, rename, or delete that already
 * happened. A map failure is logged and does not change that result. */
void fs_trash_note_move(const char *src, const char *dest);
void fs_trash_note_rename(const char *src, const char *new_name);
void fs_trash_note_delete(const char *src);
int fs_list_dir(const char *logical, FolderEntry *ents, int max, int *n);
/* Filter before applying the desktop icon limit. */
int fs_list_desktop(const char *logical, FolderEntry *ents, int max, int *n,
                    int show_hidden);
/* Immediate item count, and the total size of the files inside this
 * folder, including files in folders inside it. files is how many of
 * those are files, including nested ones. A directory's own entry is
 * not added. A link back to a folder already counted is skipped.
 * FS_ERR_TOOMANY still fills the outputs from the names that fit.
 * One level stops at FS_MAX_ENTRIES. The walk stops after 32 levels. */
int fs_dir_usage(const char *logical, int *count, unsigned long *bytes, int *files);
/* Packed DOS date and time for the file list.
 * date and time are the FAT words (year since 1980, seconds in steps of 2).
 * A zero or invalid date is 0, which the list shows as "-".
 * Linux stores the calendar as UTC.
 * DOS stores it with mktime, the same conversion stat() uses, so the
 * list and Get Info show that calendar day. */
unsigned long fs_fat_mtime(unsigned int date, unsigned int time);

int fs_join(char *out, int n, const char *dir, const char *name);
int fs_parent(const char *path, char *out, int n);
int fs_basename(const char *path, char *out, int n);
/* Rewrite a matching path or a path below the renamed directory in place. */
void fs_retarget_path(char *path, int n, const char *from, const char *to);
/* Copy path into out. A path of max_chars or fewer is unchanged. A longer
 * path keeps the start of the location and the file name, with "..." between
 * them. max_chars counts bytes. */
void fs_fit_path(char *out, int n, const char *path, int max_chars);
/* 1024-based. Bytes stay whole ("123B", "1023B"). KB and up show two digits
 * after the decimal, truncated ("1.50KB", "2.00MB", "1.00GB", "3.99TB").
 * kb is already kilobytes ("0.00KB", "512.00KB", "1.00MB"). buf holds the text. */
void fs_format_list_size(unsigned attr, unsigned long bytes, char *buf, int n);
void fs_format_size(unsigned long bytes, char *buf, int n);
void fs_format_k(unsigned long kb, char *buf, int n);
/* Memory rows separate the value and unit. Pass bytes unless in_kb is set. */
void fs_format_memory(unsigned long amount, int in_kb, char *buf, int n);
int fs_is_text_name(const char *name);
int fs_is_app_name(const char *name);
/* .BMP, .PCX, .JPG, .JPEG, .PNG, .GIF, .TGA, .PCD, .TIF, .TIFF,
 * .PIC, and .PSD, any case. */
int fs_is_image_name(const char *name);
/* .MID and .MIDI, any case. A directory stays a folder. */
int fs_is_midi_name(const char *name);
/* .WAV, .MP3, .MOD, .S3M, .XM, .MID, and .MIDI, any case.
 * A directory stays a folder. */
int fs_is_sound_name(const char *name);
/* .ZIP, any case. A directory with that name is still a folder. */
int fs_is_zip_name(const char *name);
/* Video kind for known movie extensions, NULL otherwise. */
const char *fs_video_kind(const char *name);
int fs_kind(const FolderEntry *e);
int fs_name_kind(const char *name, unsigned attr);
const char *fs_kind_label(const char *name, unsigned attr);
/* Local scratch paths for opening files, with extensions that fit DOS 8.3. */
void fs_temp_directory(char *dir, int n);
void fs_temp_extension(const char *name, char *ext, int n);

/* Audio CD. The folder list uses tracks only for an audio-only root.
 * The player uses fs_cd_tracks for every disc, including a hybrid.
 * While a drive is playing or paused, track info and a new folder
 * listing use the last table of contents. A name lookup is not sent
 * to that drive: on MS-DOS it leaves play mode. */
typedef struct FsCdTrack {
    int number;
    unsigned long start_frame;
    unsigned long frames;
    unsigned long bytes;
} FsCdTrack;

int fs_cd_drives(char *letters, int max);
/* 1 after a table of contents for this letter had audio tracks. */
int fs_cd_cached_audio(int letter);
/* D: or D: (LABEL) when that label is already stored. Does not read media. */
void fs_cd_drive_label(int letter, char *out, int n);
int fs_cd_tracks(int letter, FolderEntry *ents, int max, int *n);
int fs_cd_audio(int letter, FsCdTrack *out, int max, int *n);
/* After a directory read of logical. err is that read's result.
 * An audio-only root with no names, or a failed read, becomes tracks
 * and returns 0. Anything else returns err unchanged. */
int fs_cd_finish(const char *logical, FolderEntry *ents, int max, int *n, int err);
/* 1 when logical is a volume root plus "Track N" or "Track NN",
 * number 1..99, either case, with at most one slash after the colon.
 * letter is uppercase. A nested folder is not a track. */
int fs_cd_track_path(const char *logical, int *letter, int *number);
/* MM:SS from Red Book frames (75 per second). Minutes stop at 999. */
void fs_cd_format_time(unsigned long frames, char *out, int n);

/* Initialize a listing to zero before first use. Reading replaces its storage;
 * errors other than truncation leave it empty. No folder-pool slot is used. */
int fs_listing_read(FolderListing *listing, const char *logical);
/* Optional application-owned virtual folders. The provider owns its I/O. */
void fs_folder_provider(int (*matches)(const char *),
                        int (*read)(const char *, FolderListing *));
int fs_folder_is_virtual(const char *logical);
void fs_listing_clear(FolderListing *listing);

/* Shared listing data: directories first, then names ascending.
 * Application views must keep their own order and selection. */
FolderModel *fs_model_acquire(const char *logical);
void fs_model_release(FolderModel *m);
int fs_model_reload(FolderModel *m);

int fs_exists(const char *logical);
int fs_is_dir(const char *logical);
/* Create dir/name. The name must be 8.3. An existing name is EEXIST.
 * Does not invent NEWFOLDR / NEWFOLD1. */
int fs_mkdir(const char *dir, const char *name);
int fs_mkdir_newfolder(const char *dir, char *created, int n);
int fs_duplicate_name(const char *dir, const char *name, char *out, int n);
int fs_valid_83(const char *name);
int fs_valid_component(const char *name);
int fs_name_max(const char *dir);
/* Case-insensitive lookup, including on the Linux sandbox. */
int fs_name_taken(const char *dir, const char *name, int *taken);
int fs_valid_name(const char *dir, const char *name);
/* Generate a replacement component. The caller checks for collisions. */
int fs_fit_copy_name(const char *name, int dir, int lfn, int limit, int number,
                     char *out);
int fs_duplicate_candidate(const char *dir, const char *name, int index, char *out,
                           int n);
int fs_rename(const char *src, const char *new_name);
int fs_copy(char *const *srcs, int nsrc, const char *dest_dir, int move, FsHooks *hk);
/* Like fs_copy. dest_names[i], when set, is the name created in dest_dir.
 * A NULL list or entry uses the source base name. A slash or colon in a
 * name is FS_ERR_BADNAME. A destination equal to its source is FS_ERR_SELF
 * and nothing is copied. */
int fs_copy_as(char *const *srcs, int nsrc, const char *dest_dir,
               char *const *dest_names, int move, FsHooks *hk);
int fs_delete(char *const *srcs, int nsrc, FsHooks *hk);
/* Optional watcher receives logical paths affected by completed mutations.
 * Batch operations can report paths after a partial failure or cancellation. */
void fs_watch_changes(void (*changed)(const char *logical));
void fs_note_change(const char *logical);
/* Byte count of the file operation in progress. A zip path reports the
 * bytes it wrote before returning to the host wrapper. */
void fs_op_bytes(unsigned long n);
unsigned long fs_op_byte_count(void);

/* One search hit. path is the full logical path. The parent shown in
 * the Location column is derived from path. */
typedef struct FsSearchHit {
    char name[FS_NAME_N];
    char path[FS_PATH_N];
    unsigned long size;
    unsigned long mtime;
    unsigned attr;
} FsSearchHit;

/* Case-insensitive substring of the file or folder name, and of a
 * file's bytes or of that item's comment in the folder's DESCRIPT.ION.
 * The comment is the text Get Info shows. An empty name matches every
 * name. An empty text pattern does not open files or comment files.
 * Wildcards apply to the name only. A folder matches by name when the
 * text pattern is empty, and by its comment when the text is filled in.
 * Both patterns empty returns EINVAL and does not walk or log the
 * patterns.
 * Stays inside location. A .ZIP file matches like any other file;
 * its entries are walked only when location is already that zip.
 * *n is the number of hits kept. *truncated is 1 when a directory
 * listing or the hit list stopped at its cap. Cancel returns
 * FS_ERR_CANCEL and keeps the hits found before Cancel.
 * hk may be NULL. discover, when set, is titled "Search".
 * When discover runs, the hits found so far are already stored
 * at the front of hits. The hit count is the nfiles argument. */
int fs_search(const char *name_pat, const char *location, const char *text_pat,
              FsSearchHit *hits, int max, int *n, int *truncated, FsHooks *hk);
/* Grow a releasable hit buffer as matches arrive. Start with NULL/0 or a
 * buffer from this API. The pointer is updated before discover runs. Failure
 * and Cancel preserve the hits already found. Free with plat_block_free. */
int fs_search_dynamic(const char *name_pat, const char *location, const char *text_pat,
                      FsSearchHit **hits, int *capacity, int max, int *n,
                      int *truncated, FsHooks *hk);

/* Front folder when that path is non-empty, otherwise the top folder,
 * otherwise the drive root of install_dir (D:/FINDER -> D:/). */
int fs_search_default_location(const char *front_folder, const char *top_folder,
                               const char *install_dir, char *out, int n);

/* A .ZIP file is a folder. Paths inside it are not host paths.
 * fs_zip_is_file is the archive itself. fs_zip_is_inside is an entry.
 * fs_zip_contains is either. A real directory named .ZIP is neither. */
int fs_zip_is_file(const char *logical);
int fs_zip_is_inside(const char *logical);
/* 1 when logical is an archive or a member. archive receives the .ZIP file. */
int fs_zip_archive(const char *logical, char *archive, int n);
int fs_zip_contains(const char *logical);
/* 1 when a drag of these sources onto dest would take a zip entry out of
 * its archive. A drag inside that archive, and a drag of the archive file
 * itself, return 0. */
int fs_zip_drag_leaves(char *const *srcs, int nsrc, const char *dest);
int fs_zip_probe(const char *logical, int *encrypted);
int fs_zip_password_ok(const char *logical, const char *password);
void fs_zip_set_password(const char *logical, const char *password);
int fs_zip_have_password(const char *logical);
void fs_zip_retarget(const char *oldp, const char *newp);
/* 0 when logical is an archive path. The title is NAME.ZIP or NAME.ZIP/path. */
int fs_zip_title(const char *logical, char *out, int n);
/* mtime is the entry's DOS modification time, or 0 when it has none.
 * An implied folder (no directory entry) is 0. Created is not stored.
 * Get Info shows that time as Date. */
int fs_zip_stat(const char *logical, int *is_dir, unsigned long *size,
                unsigned long *mtime);
int fs_zip_read(const char *logical, void **out, unsigned long *len);
/* Caller-owned storage; capacity excludes its terminator. EFBIG means the
 * entry no longer fits. Failure leaves *len zero; contents may be partial. */
int fs_zip_read_into(const char *logical, void *buffer, unsigned long capacity,
                     unsigned long *len);
int fs_zip_write(const char *logical, const void *data, unsigned long len);
/* Copy the archive beside itself and replace one member in that copy
 * from the file at data_host. The original archive is not modified.
 * On failure the copy is removed. On success stage_logical names the copy. */
int fs_zip_stage_member(const char *logical, const char *data_host, char *stage_logical,
                        int stage_n);
int fs_zip_writable(const char *logical);
int fs_zip_list(const char *logical, FolderEntry *ents, int max, int *out_n);
int fs_zip_op_needed(char *const *srcs, int nsrc, const char *dest);
int fs_zip_mkdir(const char *dir, const char *name);
int fs_zip_rename(const char *src, const char *new_name);
int fs_zip_copy(char *const *srcs, int nsrc, const char *dest_dir,
                char *const *dest_names, int move, FsHooks *hk);
/* Create dest_dir/<name> (the archive name without .ZIP) and write every
 * entry there. The archive file stays. An existing directory is reused.
 * An existing file of that name is EEXIST and nothing is written.
 * Unstorable names require hk->rename_names approval before any write;
 * source entry names stay intact and mapped destination names are unique. */
int fs_zip_extract(const char *archive, const char *dest_dir, FsHooks *hk);
/* Copy one entry out to ~Z#####.ext and leave the archive unchanged.
 * The directory is an existing temp folder (TEMP, then TMP, then
 * \TEMP on a hard disk, C: first). If none exists, TEMP is created
 * in the install directory when that drive is a hard disk. Otherwise
 * the file is placed in C:/. .JPEG is written as .JPG, .TIFF as
 * .TIF, and .MIDI as .MID. *out is the logical path. A failure
 * leaves no temp file and leaves *out empty. */
int fs_zip_extract_temp(const char *logical, char *out, int n);
/* Zip path for src: the same folder, 8.3 stem plus .ZIP.
 * NOTES.TXT and a folder NOTES both name NOTES.ZIP. */
int fs_zip_compress_dest(const char *src, char *out, int n);
/* Write one zip at dest_path. The name is the caller's. A file is stored
 * under its name. A folder is stored under its name, with its contents
 * inside. The sources stay. replace 0 adds into an existing zip (same
 * names are replaced). replace 1 writes a new archive over the old file.
 * A directory of that name is EISDIR and is left alone. The archive itself
 * is not stored inside it. Nothing is written when every source is that
 * archive (FS_ERR_SELF). */
int fs_zip_compress_at(char *const *srcs, int nsrc, const char *dest_path, int replace,
                       FsHooks *hk);
/* Same write as fs_zip_compress_at. A non-empty password encrypts a new
 * or replaced archive with traditional PKWARE. NULL and an empty password
 * leave it unprotected. Merge keeps the password already on that archive.
 * A new or replaced archive does not keep this password in the session
 * table, and a password already cached for that path is dropped. The
 * password is not written to the log. */
int fs_zip_compress_password(char *const *srcs, int nsrc, const char *dest_path,
                             int replace, const char *password, FsHooks *hk);
/* Write one zip beside srcs[0]. Same rules as fs_zip_compress_at. */
int fs_zip_compress(char *const *srcs, int nsrc, int replace, FsHooks *hk);
int fs_zip_delete(char *const *srcs, int nsrc, FsHooks *hk);

#endif
