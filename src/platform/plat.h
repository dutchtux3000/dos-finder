#ifndef FINDER_PLAT_H
#define FINDER_PLAT_H

#define PLAT_PATH_N 260
#define PLAT_ERR_SANDBOX 1000

int  plat_clamp_int(int v, int lo, int hi);
/* Kilobytes in `clusters` clusters of `bytes_per_cluster` bytes.
 * A 512-byte cluster stays a half kilobyte per cluster, not zero. */
unsigned long plat_k_from_clusters(unsigned long bytes_per_cluster,
                                   unsigned long clusters);
int  plat_init(void);
int  plat_init_ex(const char *dosroot);
void plat_set_exe(const char *argv0);
int  plat_install_dir(char *logical, int n);
void plat_shutdown(void);
void plat_beep(void);
int  plat_is_dos(void);
void plat_mem_info(unsigned long *total_k, unsigned long *unused_k);
unsigned long plat_mem_remaining(void);
int  plat_pathcasecmp(const char *a, const char *b);
int  plat_mkdir(const char *host);
int  plat_host_path(const char *logical, char *host, int n);
const char *plat_sandbox(void);
#define PLAT_DRIVE_HARD    0
#define PLAT_DRIVE_FLOPPY  1
#define PLAT_DRIVE_CDROM   2

int  plat_list_drives(char *letters, int max);
int  plat_drive_kind(int letter);
/* 0 when letter is a CD-ROM and the tray was opened (DOS) or the volume
 * was hidden for this process (Linux). The letter stays off the drive
 * list until the program starts again. -1 otherwise. */
int  plat_eject(int letter);
/* On DOS, A:, B:, and CD-ROM return empty without touching the disc.
 * Hard disks are read. Linux reads every letter. */
int  plat_disk_space(int letter, unsigned long *total_k, unsigned long *free_k);
int  plat_volume_label(int letter, char *out, int n);
/* Always read the disc. On DOS this can hang or raise Abort/Retry when
 * the drive is empty. Call only after a listing of that drive succeeded. */
int  plat_media_space(int letter, unsigned long *total_k, unsigned long *free_k);
int  plat_media_label(int letter, char *out, int n);

/* DOS attribute byte. Read only is the write permission on Linux.
 * Hidden, System, and Archive are the DOS bits (user.DOSATTRIB there). */
#define PLAT_ATTR_RDONLY   0x01
#define PLAT_ATTR_HIDDEN   0x02
#define PLAT_ATTR_SYSTEM   0x04
#define PLAT_ATTR_ARCH     0x20
#define PLAT_ATTR_MASK     (PLAT_ATTR_RDONLY | PLAT_ATTR_HIDDEN \
                            | PLAT_ATTR_SYSTEM | PLAT_ATTR_ARCH)

/* 0 on success. *attrs receives PLAT_ATTR_* bits only. */
int  plat_get_attrs(const char *host, int *attrs);
/* Writes those bits and leaves every other DOS attribute as it was.
 * 0 on success. */
int  plat_set_attrs(const char *host, int attrs);
/* 1 when the item is read-only, 0 when it is writable, -1 on error. */
int  plat_readonly(const char *host);
/* on is 1 to set the read-only attribute, 0 to clear it. Other
 * attributes stay as they are. 0 on success. */
int  plat_set_readonly(const char *host, int on);
/* 1 and writes a unix time when the filesystem has a creation time. */
int  plat_creation_time(const char *host, unsigned long *out);

/* Local civil time. hund is hundredths of a second, 0..99.
 * Returns 0 on success. */
int  plat_local_now(int *year, int *mon, int *day,
                    int *hour, int *min, int *sec, int *hund);

#endif
