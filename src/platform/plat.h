#ifndef FINDER_PLAT_H
#define FINDER_PLAT_H

#ifdef __DJGPP__
#define PLAT_PATH_N 260
#else
/* Host paths include the sandbox prefix as well as a 259-byte DOS path. */
#define PLAT_PATH_N 4096
#endif
#define PLAT_ERR_SANDBOX 1000

int plat_clamp_int(int v, int lo, int hi);
/* Kilobytes in `clusters` clusters of `bytes_per_cluster` bytes.
 * A 512-byte cluster stays a half kilobyte per cluster, not zero. */
unsigned long plat_k_from_clusters(unsigned long bytes_per_cluster,
                                   unsigned long clusters);
/* Wall-clock milliseconds, independent of the graphics mode. */
unsigned long plat_msec(void);
int plat_log_switch(const char *arg);
int plat_log_requested(int argc, char **argv);
/* Replace the named file in plat_install_dir. Failure never stops boot. */
void plat_log_open(const char *name);
void plat_log_append(const char *name);
void plat_log_close(void);
int plat_log_active(void);
void plat_log(const char *fmt, ...);
void plat_log_step(unsigned long started, const char *fmt, ...);
int plat_init(void);
int plat_init_ex(const char *dosroot);
void plat_set_exe(const char *argv0);
int plat_install_dir(char *logical, int n);
/* Native path to a file beside the program, independent of the working directory. */
int plat_sibling_path(const char *name, char *out, int n);
void plat_shutdown(void);
void plat_beep(void);
/* 1 while either Shift key is held. Used to retitle an open menu. */
int plat_shift_down(void);
int plat_is_dos(void);
/* DOS: run Z:\RESCAN.COM or Z:\SYSTEM\RESCAN.COM for letter (A-Z)
 * with stdout sent to NUL. The file is looked up once and is not
 * executed to test it. 1 ran, 0 no program, -1 bad letter or a
 * failed run. Linux returns 0 and does not spawn. */
int plat_dosbox_rescan(int letter);
/* 1 and writes the true DOS version, major.minor ("6.22").
 * The high byte is the major version. 0 when this is not DOS. */
int plat_dos_version(char *out, int n);
/* Writes major.minor from a _get_dos_version word.
 * High byte major, low byte minor: 0x0500 is "5.00", 0x070A is "7.10". */
void plat_format_dos_version(unsigned v, char *out, int n);
/* 1 and writes the processor name. 0 when it cannot be read.
 * libcpuid brand string when that string is not empty, otherwise the
 * codename. A processor without CPUID keeps plat_cpu_label. Linux
 * falls back to the model name from /proc/cpuinfo. The caller cuts it.
 * CPUID runs only after the ID bit says the instruction exists.
 * On DOS, a name with no MHz or GHz gains " @ N MHz". A 386 or
 * 486 is timed with an instruction loop. A Pentium or later uses
 * the time-stamp counter. An 80286 is left as read. Linux is left
 * as read. */
int plat_cpu_name(char *out, int n);
/* 1 and writes that same libcpuid name from the current processor.
 * 0 when identification fails. Does not use the DPMI or /proc fallback.
 * Does not append a measured speed. */
int plat_cpu_identify(char *out, int n);
/* 1 and writes the libcpuid name from a raw dump file. 0 on failure.
 * Brand string when not empty, otherwise the codename.
 * Does not append a measured speed. */
int plat_cpu_identify_file(const char *path, char *out, int n);
/* First numeric MHz or GHz value. Returns NULL when absent. When found,
 * end receives the first character after the unit, if supplied. */
const char *plat_cpu_name_speed(const char *name, const char **end);
/* 1 when name contains a number followed by MHz or GHz. */
int plat_cpu_name_has_speed(const char *name);
/* Nearest megahertz from a time-stamp delta and a timer delta.
 * ticks_per_sec is the timer rate. 0 when the interval is under 50 ms,
 * a count is zero, or the result is outside 1..9999. */
int plat_cpu_mhz(unsigned long long cycles, unsigned long long ticks,
                 unsigned long long ticks_per_sec);
/* Appends " @ N MHz" when name has no speed, mhz is positive, and the
 * suffix fits. An empty name, a name that already has a speed, and a
 * short buffer stay as they are. */
void plat_cpu_append_mhz(char *name, int n, int mhz);
/* Cycles in one NOP / DEC / taken-Jcc iteration.
 * 3 (80386) is 12. 4 (80486) is 5. Other families return 0.
 * Pentium and later are timed with the time-stamp counter. */
int plat_cpu_loop_cycles(int family);
/* 1 and writes the DOS name for a DPMI cpu type.
 * 2, 3, and 4 are 80286, 80386, and 80486. 5 and above is
 * "Pentium or higher". Any other type is the decimal number. */
int plat_cpu_label(unsigned cpu, char *out, int n);
/* Kilobytes of installed RAM from BIOS INT 15h AX=E801h.
 * ax (or cx when ax and bx are both 0) is KB between 1MB and 16MB.
 * bx (or dx) is the number of 64KB blocks above 16MB.
 * The first MB is included. 0 when that pair is not a size past
 * the first MB, or when the below-16MB value is above 15MB. */
unsigned long plat_e801_ram_kb(unsigned ax, unsigned bx, unsigned cx, unsigned dx);
/* Kilobytes of installed RAM from BIOS INT 15h AH=88h.
 * ax is KB of extended memory above 1MB. The first MB is included.
 * 0 when ax is 0. */
unsigned long plat_ah88_ram_kb(unsigned ax);
/* All figures are KiB. Physical is installed RAM (startup BIOS reading
 * on DOS, host total on Linux). Used is the program's total allocation,
 * including retained heap storage, not its resident RAM or swap usage.
 * Virtual figures are host-wide; validity flags distinguish missing data
 * from a genuine zero. Linux uses the host commitment budget. */
typedef struct {
    unsigned long physical_k;
    unsigned long used_k;
    unsigned long virtual_allocated_k;
    unsigned long virtual_available_k;
    int have_virtual_allocated;
    int have_virtual_available;
} PlatMemStats;
void plat_mem_stats(PlatMemStats *stats);
/* Compatibility accessor for installed physical and total program memory. */
void plat_mem_info(unsigned long *phys_k, unsigned long *used_k);
unsigned long plat_mem_remaining(void);
int plat_pathcasecmp(const char *a, const char *b);
/* Case-insensitive order. A run of digits compares as a number,
 * so "2" comes before "10". An equal number with fewer leading
 * zeros comes first. NULL compares as an empty string. */
int plat_natcasecmp(const char *a, const char *b);
/* Per-path filename policy. Limits include NUL for paths only. */
int plat_name_limits(const char *logical, int *component, int *path);
int plat_mkdir(const char *host);
/* Pure DOS path normalization, also exercised by host-side tests.
 * Retains complete components, resolves dot/parent components, and
 * rejects output beyond the DOS 259-character path limit. */
int plat_dos_path(const char *logical, char *host, int n);
/* Command-line path to a logical DOS path. A full path includes the
 * drive (C:\DIR\FILE or C:/DIR/FILE). C: is that drive's current
 * directory, and C:NAME is a name in it. An absolute path starts at
 * the current drive (\DIR\FILE or /DIR/FILE). A relative path starts
 * in the current directory. On Linux that directory is the process
 * directory when it lies inside the sandbox, and C:/ otherwise. A
 * host path inside the sandbox is accepted. A host path outside it
 * is read as a DOS path and is not opened on the host. 0 on success.
 * PLAT_ERR_SANDBOX or ENAMETOOLONG on failure, leaving logical unchanged. */
int plat_user_path(const char *arg, char *logical, int n);
int plat_host_path(const char *logical, char *host, int n);
const char *plat_sandbox(void);
#define PLAT_DRIVE_HARD    0
#define PLAT_DRIVE_FLOPPY  1
#define PLAT_DRIVE_CDROM   2

int plat_list_drives(char *letters, int max);
int plat_drive_kind(int letter);
int plat_local_drive(int letter);
unsigned long plat_floppy_serial(int letter);
int plat_find_sidecar(const char *dir, char *spelling);
/* Open the CD-ROM tray (simulated on Linux), keeping the drive listed.
 * 0 on success, -1 with errno on failure. Never closes the tray. */
int plat_eject(int letter);

/* Audio CD. Finder does not read audio sectors. DOS asks MSCDEX or
 * SHSUCDX to play. Linux reads dosroot/<letter>.CDA and only updates
 * playback state. Addresses are Red Book frames at 75 per second,
 * counted from 00:00:00. A data track has control high bits 01xx. */
#define PLAT_CD_MAX 99

typedef struct PlatCdTrack {
    int number;
    int data;
    unsigned long start_frame;
} PlatCdTrack;

typedef struct PlatCdToc {
    int err;
    int n;
    unsigned long lead_frame;
    int has_data;
    int audio_n;
    PlatCdTrack track[PLAT_CD_MAX];
} PlatCdToc;

/* 0, or an errno. Logs once around the read. Does not log each track.
 * A letter that is not a CD-ROM is ENODEV and does not touch media.
 * No .CDA on Linux is a data-only disc: 0 tracks and err 0. */
int plat_cd_toc(int letter, PlatCdToc *out);
/* Play nframes starting at start_frame. Returns at once. */
int plat_cd_play(int letter, unsigned long start_frame, unsigned long nframes);
/* One stop. While audio is playing this pauses. A second stop clears it. */
int plat_cd_stop(int letter);
int plat_cd_resume(int letter);
/* No log. On a failed poll the last frame and the play/pause flags stay. */
int plat_cd_position(int letter, unsigned long *frame, int *playing, int *paused);
/* 1 from the first play until the second stop, including a pause. */
int plat_cd_busy(int letter);
/* Put the play flag back after an idle poll cleared it. No device
 * command. The next position poll asks the drive again. */
void plat_cd_keep_playing(int letter);
/* On DOS, A:, B:, and CD-ROM return empty without touching the disc.
 * Hard disks are read. Linux reads every letter. */
int plat_disk_space(int letter, unsigned long *total_k, unsigned long *free_k);
int plat_volume_label(int letter, char *out, int n);
/* Set a validated uppercase FAT label. Returns 0 or an errno value. */
int plat_set_volume_label(int letter, const char *label);
/* Always read the disc. On DOS this can hang or raise Abort/Retry when
 * the drive is empty. Call only after a listing of that drive succeeded. */
int plat_media_space(int letter, unsigned long *total_k, unsigned long *free_k);
int plat_media_label(int letter, char *out, int n);

/* DOS attribute byte. Read only is the write permission on Linux.
 * Hidden, System, and Archive are the DOS bits (user.DOSATTRIB there). */
#define PLAT_ATTR_RDONLY   0x01
#define PLAT_ATTR_HIDDEN   0x02
#define PLAT_ATTR_SYSTEM   0x04
#define PLAT_ATTR_ARCH     0x20
#define PLAT_ATTR_MASK     (PLAT_ATTR_RDONLY | PLAT_ATTR_HIDDEN \
                            | PLAT_ATTR_SYSTEM | PLAT_ATTR_ARCH)

/* 0 on success. *attrs receives PLAT_ATTR_* bits only. */
int plat_get_attrs(const char *host, int *attrs);
/* Writes the PLAT_ATTR_* bits in attrs and leaves every other DOS
 * attribute as it was. Directory, volume, and reserved bits are not
 * written: MS-DOS and DOSLFN reject the call when they are set, and
 * the filesystem keeps the directory bit on a folder. 0 on success. */
int plat_set_attrs(const char *host, int attrs);
/* 1 when the item is read-only, 0 when it is writable, -1 on error. */
int plat_readonly(const char *host);
/* on is 1 to set the read-only attribute, 0 to clear it. Other
 * attributes stay as they are. 0 on success. */
int plat_set_readonly(const char *host, int on);
/* 1 and writes a unix time when the filesystem has a creation time. */
int plat_creation_time(const char *host, unsigned long *out);

/* Local civil time. hund is hundredths of a second, 0..99.
 * Returns 0 on success. */
int plat_local_now(int *year, int *mon, int *day, int *hour, int *min, int *sec,
                   int *hund);

/* PCM playback. The window does not know the device.
 * DOS is a Sound Blaster 16. Linux is ALSA.
 * open: 0, or PLAT_AUDIO_NOCARD, or PLAT_AUDIO_NOMEM.
 * *got_frames is the period the device will take.
 * write: 0 consumed, 1 try again, -1 failed. */
#define PLAT_AUDIO_OK      0
#define PLAT_AUDIO_NOCARD  1
#define PLAT_AUDIO_NOMEM   2

/* Mixer paths are Master, PCM, MIDI, CD, in that order.
 * muted retains the supplied level: Linux scales to zero; DOS writes
 * zero except CD, whose output switches are disconnected instead.
 * set returns 1 written, 0 unavailable/skipped, -1 failed.
 * scale changes unsigned 8-bit or signed 16-bit samples on Linux;
 * DOS uses the card and leaves the samples alone. */
int plat_mixer_set(int path, int level, int muted);
void plat_mixer_scale(void *pcm, int bytes, int bits, int midi);

int plat_audio_open(int rate, int channels, int bits, int frames, int *got_frames);
void plat_audio_close(void);
int plat_audio_ready(void);
int plat_audio_write(const void *pcm, int bytes);
/* Poll the end of a PCM stream. 1 is pending, 0 is done, -1 is failure. */
int plat_audio_drain(void);
/* Elapsed PCM stream time, excluding queued frames. Negative if unavailable. */
long plat_audio_position_ms(void);
void plat_audio_silence(void);
/* Freeze the open device without rewinding. Resume continues it.
 * A pause while the device is closed, and a second pause, do nothing.
 * close clears a pause. */
void plat_audio_pause(void);
void plat_audio_resume(void);

/* OPL3 FM. DOS writes the AdLib ports. Linux renders PCM. */
int plat_opl_present(void);
void plat_opl_write(unsigned reg, unsigned char val);
void plat_opl_reset(void);
/* 1 and fills interleaved stereo s16 when this build mixes OPL. */
int plat_opl_render(short *dst, int frames);
void plat_opl_notes_off(void);
int plat_opl_renders_pcm(void);

#endif
