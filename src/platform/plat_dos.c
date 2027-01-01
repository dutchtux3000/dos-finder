#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __DJGPP__
#include <bios.h>
#include <dir.h>
#include <dirent.h>
#include <dos.h>
#include <io.h>
#include <process.h>
#include <libc/dosio.h>
#include <go32.h>
#include <dpmi.h>
#include <crt0.h>
#include <sys/exceptn.h>
#include <sys/movedata.h>
#include <time.h>
#endif
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "platform/kbd_dos.h"
#include "platform/power_dos.h"

static char g_install[PLAT_PATH_N] = "C:/";

/* Installed RAM is sampled at startup, before allocations and paging. */
static int g_mem_snap;
static int g_have_phys;
static unsigned long g_phys_bytes;

#ifdef __DJGPP__
/* Kilobytes of installed RAM. INT 15h AX=E801h, then AH=88h.
 * 0 when both calls fail or the DPMI simulate fails. */
static unsigned long
bios_installed_kb(void)
{
    __dpmi_regs regs;
    unsigned long kb;

    memset(&regs, 0, sizeof(regs));
    regs.x.ax = 0xE801;
    if (__dpmi_int(0x15, &regs) == 0 && (regs.x.flags & 1) == 0) {
        kb = plat_e801_ram_kb(regs.x.ax, regs.x.bx, regs.x.cx, regs.x.dx);
        if (kb != 0) {
            return kb;
        }
    }
    memset(&regs, 0, sizeof(regs));
    regs.h.ah = 0x88;
    if (__dpmi_int(0x15, &regs) == 0 && (regs.x.flags & 1) == 0) {
        return plat_ah88_ram_kb(regs.x.ax);
    }
    return 0;
}
#endif

static void
plat_mem_snap(void)
{
#ifdef __DJGPP__
    _go32_dpmi_meminfo info;
    unsigned long kb;
#endif

    if (g_mem_snap) {
        return;
    }
#ifdef __DJGPP__
    kb = bios_installed_kb();
    if (kb != 0) {
        /* kb * 1024 does not fit once the machine is 4GB. */
        if (kb > (unsigned long)-1 / 1024ul) {
            g_phys_bytes = (unsigned long)-1;
        } else {
            g_phys_bytes = kb * 1024ul;
        }
        g_have_phys = 1;
    } else {
        g_phys_bytes = (unsigned long)_go32_dpmi_remaining_physical_memory();
        g_have_phys = 1;
        /* An absent available_physical_pages field is -1. The helper
         * multiplies that, so the reading is not physical memory. */
        if (_go32_dpmi_get_free_memory_information(&info) == 0
            && info.available_physical_pages == (unsigned long)-1) {
            g_have_phys = 0;
            g_phys_bytes = 0;
        }
    }
#endif
    g_mem_snap = 1;
}

int
plat_init_ex(const char *dosroot)
{
    (void)dosroot;
    plat_mem_snap();
    return 0;
}

void
plat_set_exe(const char *argv0)
{
    char full[PLAT_PATH_N];
    char *slash;
    int i, len;

    strcpy(g_install, "C:/");
    if (argv0 != NULL && argv0[0] != '\0') {
#ifdef __DJGPP__
        _fixpath(argv0, full);
#else
        strncpy(full, argv0, sizeof(full) - 1);
        full[sizeof(full) - 1] = '\0';
#endif
    } else if (getcwd(full, sizeof(full)) == NULL) {
        return;
    }
    for (i = 0; full[i]; i++) {
        if (full[i] == '\\') {
            full[i] = '/';
        }
    }
    if (argv0 != NULL && argv0[0] != '\0') {
        slash = strrchr(full, '/');
        if (slash != NULL && slash != full) {
            *slash = '\0';
        }
    }
    if (!((full[0] >= 'A' && full[0] <= 'Z') || (full[0] >= 'a' && full[0] <= 'z'))
        || full[1] != ':') {
        return;
    }
    len = (int)strlen(full);
    if (len >= PLAT_PATH_N) {
        len = PLAT_PATH_N - 1;
    }
    memcpy(g_install, full, (size_t)len);
    g_install[len] = '\0';
    g_install[0] = (char)toupper((unsigned char)g_install[0]);
    if (g_install[2] == '\0') {
        g_install[2] = '/';
        g_install[3] = '\0';
    }
}

int
plat_sibling_path(const char *name, char *out, int n)
{
    int len;

    len = snprintf(out, n, "%s%s%s", g_install,
                   strcmp(g_install + 2, "/") == 0 ? "" : "/", name);
    if (len < 0 || len >= n) {
        errno = ENAMETOOLONG;
        return -1;
    }
    return 0;
}

int
plat_install_dir(char *logical, int n)
{
    if (logical == NULL || n < 4) {
        return -1;
    }
    strncpy(logical, g_install, (size_t)n - 1);
    logical[n - 1] = '\0';
    return 0;
}

int
plat_init(void)
{
    /* Before the heap grows. The physical reading stays for the run. */
    plat_mem_snap();
#ifdef __DJGPP__
    /* Ctrl+C stays in the BIOS buffer as ASCII 3 (GrKey_Control_C).
     * DJGPP's default hook raises SIGINT and exit() runs first.
     * Ctrl-Break is unchanged and still raises SIGINT. */
    __djgpp_set_ctrl_c(0);
    /* A cleared bit makes stat() do that work. Finder does not need
     * inodes, a magic-byte execute check, or a directory's byte size.
     * Those read the file or rescan the directory. The root time stays
     * on: Get Info shows it for a drive. */
    _djstat_flags |= _STAT_INODE | _STAT_EXEC_MAGIC | _STAT_DIRSIZE | _STAT_WRITEBIT;
    /* Normalize Ctrl+0, Ctrl+1 and Ctrl+3 through Ctrl+9.
     * The hook stores them the way Ctrl+2 already arrives.
     * Ctrl+[ and Ctrl+] are stored as scans 0xD0 and 0xD1 so they
     * are not Escape and Alt+]. */
    plat_kbd_hook_install();
#endif
    return 0;
}

void
plat_shutdown(void)
{
#ifdef __DJGPP__
    plat_kbd_hook_remove();
#endif
}

#ifdef __DJGPP__
int
plat_power_flush(void)
{
    __dpmi_regs regs = {0};

    regs.h.ah = 0x0d;
    if (__dpmi_int(0x21, &regs) != 0) return -1;

    /* SMARTDrive 4.x installation check and cache commit. */
    memset(&regs, 0, sizeof(regs));
    regs.x.ax = 0x4a10;
    regs.x.cx = 0xebab;
    if (__dpmi_int(0x2f, &regs) != 0) return -1;
    if (regs.x.ax == 0xbabe) {
        memset(&regs, 0, sizeof(regs));
        regs.x.ax = 0x4a10;
        regs.x.bx = 1;
        if (__dpmi_int(0x2f, &regs) != 0) return -1;
    }
    return 0;
}
#endif

void
plat_beep(void)
{
    (void)write(1, "\a", 1);
}

int
plat_is_dos(void)
{
    return 1;
}

int
plat_dos_version(char *out, int n)
{
#ifdef __DJGPP__
    unsigned short v;

    if (out == NULL || n < 8) {
        return 0;
    }
    /* A nonzero argument asks for the true version, not SETVER.
     * The high byte is the major version. DOSBox 5.00 is 0x0500
     * and FreeDOS 7.10 is 0x070A. */
    v = _get_dos_version(1);
    plat_format_dos_version(v, out, n);
    return 1;
#else
    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    return 0;
#endif
}

unsigned long
plat_mem_remaining(void)
{
#ifdef __DJGPP__
    return (unsigned long)_go32_dpmi_remaining_physical_memory();
#else
    return 4ul * 1024ul * 1024ul;
#endif
}

/* Bytes. The startup snapshot when plat_init ran: installed RAM
 * from the BIOS, or the DPMI reading when that call failed.
 * Otherwise the free-memory info: available physical pages, then
 * total physical pages. A field of -1 is absent. 4096 bytes a page. */
static unsigned long
dos_phys_bytes(void)
{
#ifdef __DJGPP__
    _go32_dpmi_meminfo info;

    if (g_have_phys) {
        return g_phys_bytes;
    }
    if (_go32_dpmi_get_free_memory_information(&info) != 0) {
        return 0;
    }
    if (info.available_physical_pages != (unsigned long)-1) {
        return info.available_physical_pages * 4096ul;
    }
    if (info.total_physical_pages != (unsigned long)-1) {
        return info.total_physical_pages * 4096ul;
    }
#endif
    return 0;
}

/* Includes the executable/stack and every sbrk block, plus independent
 * releasable blocks. Accumulate before converting so 4 GiB does not wrap. */
static unsigned long
dos_used_kb(void)
{
    unsigned long long bytes;
#ifdef __DJGPP__
    int i;
#endif

    bytes = plat_block_direct_bytes();
#ifdef __DJGPP__
    for (i = 0; i < 256; i++) {
        if (i != 0 && __djgpp_memory_handle_list[i].address == 0) {
            break;
        }
        bytes += __djgpp_memory_handle_size[i];
    }
#endif
    return (unsigned long)(bytes / 1024ull);
}

void
plat_mem_stats(PlatMemStats *stats)
{
#ifdef __DJGPP__
    __dpmi_memory_info info;
    __dpmi_free_mem_info old;
    unsigned long page_size;
    unsigned long long total_pages, available_pages;
    char vendor[128];
    int capabilities;
#endif

    if (stats == NULL) {
        return;
    }
    memset(stats, 0, sizeof(*stats));
    stats->physical_k = dos_phys_bytes() / 1024ul;
    stats->used_k = dos_used_kb();
#ifdef __DJGPP__
    memset(&info, 0xff, sizeof(info));
    if (__dpmi_get_memory_information(&info) == 0) {
        if (info.total_allocated_bytes_of_virtual_memory_host != ~0ul) {
            stats->virtual_allocated_k =
                info.total_allocated_bytes_of_virtual_memory_host / 1024ul;
            stats->have_virtual_allocated = 1;
        }
        if (info.total_available_bytes_of_virtual_memory_host != ~0ul) {
            stats->virtual_available_k =
                info.total_available_bytes_of_virtual_memory_host / 1024ul;
            stats->have_virtual_available = 1;
        }
        if (stats->have_virtual_allocated && stats->have_virtual_available) {
            return;
        }
    }
    /* 0500h can describe allocated linear ranges when both fields exist.
     * Its free linear space is not a RAM/swap-backed allocation budget,
     * and its largest free block is not the total available memory. */
    memset(&old, 0xff, sizeof(old));
    page_size = 0;
    if (__dpmi_get_free_memory_information(&old) != 0
        || __dpmi_get_page_size(&page_size) != 0 || page_size == 0) {
        return;
    }
    memset(vendor, 0, sizeof(vendor));
    capabilities = 0;
    /* CWSDPMI r7's 0500h handler explicitly reports:
     * maximum unlocked pages = physical + paging capacity - reserved.
     * Derive reserved and remaining capacity only for this known host.
     * Source: csdpmi7s, exphdlr.c case 0500h and paging.c cant_ask_for.
     * These are backing-store totals, not free linear address space. */
    if (__dpmi_get_capabilities(&capabilities, vendor) == 0
        && (unsigned char)vendor[0] == 7 && vendor[1] == 0
        && memcmp(vendor + 2, "CWSDPMI", 8) == 0
        && old.total_number_of_physical_pages != ~0ul
        && old.size_of_paging_file_partition_in_pages != ~0ul
        && old.maximum_unlocked_page_allocation_in_pages != ~0ul) {
        total_pages = (unsigned long long)old.total_number_of_physical_pages
                      + old.size_of_paging_file_partition_in_pages;
        available_pages = old.maximum_unlocked_page_allocation_in_pages;
        if (available_pages <= total_pages
            && total_pages * page_size / 1024ull <= (unsigned long)-1) {
            if (!stats->have_virtual_allocated) {
                stats->virtual_allocated_k =
                    (unsigned long)((total_pages - available_pages) * page_size
                                    / 1024ull);
                stats->have_virtual_allocated = 1;
            }
            if (!stats->have_virtual_available) {
                stats->virtual_available_k =
                    (unsigned long)(available_pages * page_size / 1024ull);
                stats->have_virtual_available = 1;
            }
        }
    }
    if (!stats->have_virtual_allocated && old.linear_address_space_size_in_pages != ~0ul
        && old.free_linear_address_space_in_pages != ~0ul
        && old.free_linear_address_space_in_pages
               <= old.linear_address_space_size_in_pages) {
        total_pages = old.linear_address_space_size_in_pages
                      - old.free_linear_address_space_in_pages;
        if (total_pages * page_size / 1024ull <= (unsigned long)-1) {
            stats->virtual_allocated_k =
                (unsigned long)(total_pages * page_size / 1024ull);
            stats->have_virtual_allocated = 1;
        }
    }
#endif
}

void
plat_mem_info(unsigned long *phys_k, unsigned long *used_k)
{
    if (phys_k) {
        *phys_k = dos_phys_bytes() / 1024ul;
    }
    if (used_k) {
        *used_k = dos_used_kb();
    }
}

int
plat_mkdir(const char *host)
{
    /* DJGPP applies mode through the DOS read-only attribute. Mode zero
     * makes a new LFN extraction folder unwritable in DOSBox-X. */
    if (mkdir(host, 0755) == 0) {
        return 0;
    }
    return errno ? errno : -1;
}

const char *
plat_sandbox(void)
{
    return "";
}

int
plat_host_path(const char *logical, char *host, int n)
{
    return plat_dos_path(logical, host, n);
}

static int
drive_listed(const char *letters, int n, char L)
{
    int i;
    for (i = 0; i < n; i++) {
        if (letters[i] == L) {
            return 1;
        }
    }
    return 0;
}

static int
add_drive(char *letters, int *n, int max, char L)
{
    if (*n >= max || drive_listed(letters, *n, L)) {
        return 0;
    }
    letters[(*n)++] = L;
    return 1;
}

static int
drive_is_cdrom(int letter)
{
    letter = toupper((unsigned char)letter);
    if (letter < 'A' || letter > 'Z') {
        return 0;
    }
    return _is_cdrom_drive(letter - 'A' + 1);
}

static void
add_cdrom_drives(char *letters, int *n, int max)
{
    __dpmi_regs r;
    int i, ncd, first;
    char L;

    /* MSCDEX/SHSUCDX: INT 2Fh AX=1500h, no media access. */
    memset(&r, 0, sizeof(r));
    r.x.ax = 0x1500;
    r.x.bx = 0;
    __dpmi_int(0x2f, &r);
    ncd = (int)r.x.bx;
    first = (int)r.x.cx;
    if (ncd > 0 && ncd <= 26 && first >= 0 && first <= 25) {
        for (i = 0; i < ncd; i++) {
            L = (char)('A' + first + i);
            if (L >= 'C' && L <= 'Z') {
                add_drive(letters, n, max, L);
            }
        }
    }
    /* Per-drive check (AX=150Bh) catches non-contiguous letters. */
    for (L = 'C'; L <= 'Z'; L++) {
        if (drive_is_cdrom(L)) {
            add_drive(letters, n, max, L);
        }
    }
}

static void
sort_letters(char *letters, int n)
{
    int i, j;
    char t;
    for (i = 0; i < n; i++) {
        for (j = i + 1; j < n; j++) {
            if (letters[j] < letters[i]) {
                t = letters[i];
                letters[i] = letters[j];
                letters[j] = t;
            }
        }
    }
}

int
plat_drive_kind(int letter)
{
    plat_log("plat_drive_kind %c: called", letter);
    letter = toupper((unsigned char)letter);
    if (letter == 'A' || letter == 'B') {
        return PLAT_DRIVE_FLOPPY;
    }
#ifdef __DJGPP__
    if (drive_is_cdrom(letter)) {
        return PLAT_DRIVE_CDROM;
    }
#endif
    return PLAT_DRIVE_HARD;
}

#ifdef __DJGPP__
/* MSCDEX INT 2Fh AX=1510h, IOCTL output command 0 (eject). */
static int
mscdex_eject(int letter)
{
    __dpmi_regs r;
    unsigned char req[26];
    unsigned char cmd;
    unsigned short status;
    unsigned seg, off;
    int drive;

    drive = toupper((unsigned char)letter) - 'A';
    cmd = 0;
    dosmemput(&cmd, 1, __tb);
    memset(req, 0, sizeof(req));
    req[0] = 26;
    req[2] = 12; /* IOCTL output */
    off = (unsigned)(__tb & 0x0Fu);
    seg = (unsigned)(__tb >> 4);
    req[14] = (unsigned char)(off & 0xFFu);
    req[15] = (unsigned char)((off >> 8) & 0xFFu);
    req[16] = (unsigned char)(seg & 0xFFu);
    req[17] = (unsigned char)((seg >> 8) & 0xFFu);
    req[18] = 1; /* one command byte */
    dosmemput(req, sizeof(req), __tb + 16);
    memset(&r, 0, sizeof(r));
    r.x.ax = 0x1510;
    r.x.cx = (unsigned short)drive;
    r.x.es = (unsigned short)(((__tb + 16) >> 4) & 0xFFFFu);
    r.x.bx = (unsigned short)((__tb + 16) & 0x0Fu);
    if (__dpmi_int(0x2f, &r) != 0) {
        plat_log("plat_eject %c: MSCDEX transport error %d", letter, __dpmi_error);
        errno = EIO;
        return -1;
    }
    status = 0;
    dosmemget(__tb + 16 + 3, 2, &status);
    if ((status & 0x0100u) == 0 || (status & 0x8000u) != 0) {
        plat_log("plat_eject %c: MSCDEX status 0x%04x", letter, (unsigned)status);
        errno = EIO;
        return -1;
    }
    return 0;
}
#endif

int
plat_eject(int letter)
{
    unsigned long started;
    int err;

    started = plat_msec();
    plat_log("plat_eject %c: called", letter);
    err = plat_drive_kind(letter) == PLAT_DRIVE_CDROM ? 0 : ENODEV;
#ifdef __DJGPP__
    if (err == 0 && mscdex_eject(letter) != 0) {
        err = errno;
    }
#endif
    plat_log_step(started, "plat_eject %c: error %d (%s)", letter, err,
                  err == 0 ? "ok" : strerror(err));
    if (err != 0) {
        errno = err;
    }
    return err == 0 ? 0 : -1;
}

int
plat_list_drives(char *letters, int max)
{
    int n = 0;
#ifdef __DJGPP__
    __dpmi_regs r;
    char L;
    unsigned eq;
    int nflop, result;
    unsigned long started;

    started = plat_msec();
    plat_log("plat_list_drives called");
    /* INT 11h equipment word: floppy count without touching media. */
    eq = (unsigned)biosequip();
    if (eq & 1u) {
        nflop = (int)(((eq >> 6) & 3u) + 1u);
    } else {
        nflop = 0;
    }
    if (nflop >= 1) {
        add_drive(letters, &n, max, 'A');
    }
    if (nflop >= 2) {
        add_drive(letters, &n, max, 'B');
    }

    /* DOS IOCTL checks the logical drive table, including SUBST and
     * network drives, without reading a boot sector. getmntent reads
     * floppy media through INT 13h and can fault under CWSDPMI/JemmEx. */
    for (L = 'C'; L <= 'Z' && n < max; L++) {
        memset(&r, 0, sizeof(r));
        r.x.ax = 0x4409;
        r.h.bl = (unsigned char)(L - 'A' + 1);
        result = __dpmi_int(0x21, &r);
        if (result == 0 && (r.x.flags & 1) == 0) {
            add_drive(letters, &n, max, L);
        } else if (result != 0) {
            plat_log("drive %c: IOCTL transport error %d", L, __dpmi_error);
        }
    }
    add_cdrom_drives(letters, &n, max);
    sort_letters(letters, n);
    if (n == 0 && n < max) {
        letters[n++] = 'C';
    }
    plat_log_step(started, "plat_list_drives: %d drives", n);
#else
    plat_log("plat_list_drives called");
    if (max > 0) {
        letters[n++] = 'C';
    }
#endif
    return n;
}

static void
zero_space(unsigned long *total_k, unsigned long *free_k)
{
    if (total_k) {
        *total_k = 0;
    }
    if (free_k) {
        *free_k = 0;
    }
}

static int
letter_removable(int letter)
{
    int kind;

    kind = plat_drive_kind(letter);
    return kind == PLAT_DRIVE_FLOPPY || kind == PLAT_DRIVE_CDROM;
}

static int
read_disk_space(int letter, unsigned long *total_k, unsigned long *free_k)
{
#ifdef __DJGPP__
    struct diskfree_t df;
    unsigned long spc, bps, tot, fr;

    if (letter < 'A' || letter > 'Z') {
        zero_space(total_k, free_k);
        return -1;
    }
    if (_dos_getdiskfree((unsigned)(letter - 'A' + 1), &df) != 0) {
        zero_space(total_k, free_k);
        return -1;
    }
    spc = df.sectors_per_cluster;
    bps = df.bytes_per_sector;
    tot = df.total_clusters;
    fr = df.avail_clusters;
    if (total_k) {
        *total_k = plat_k_from_clusters(spc * bps, tot);
    }
    if (free_k) {
        *free_k = plat_k_from_clusters(spc * bps, fr);
    }
    return 0;
#else
    (void)letter;
    zero_space(total_k, free_k);
    return -1;
#endif
}

int
plat_disk_space(int letter, unsigned long *total_k, unsigned long *free_k)
{
    plat_log("plat_disk_space %c: called", letter);
    letter = toupper((unsigned char)letter);
    /* Floppy and CD-ROM: show the icon, do not touch media. */
    if (letter_removable(letter)) {
        zero_space(total_k, free_k);
        return 0;
    }
    return read_disk_space(letter, total_k, free_k);
}

int
plat_media_space(int letter, unsigned long *total_k, unsigned long *free_k)
{
    plat_log("plat_media_space %c: called", letter);
    letter = toupper((unsigned char)letter);
    return read_disk_space(letter, total_k, free_k);
}

#ifdef __DJGPP__
/* Some CD redirectors do not expose a label through FindFirst. Read the
 * primary ISO 9660 / High Sierra descriptor through MSCDEX in that case.
 * Call only after a successful listing, never during drive enumeration. */
static int
read_cdrom_label(int letter, char *out, int n)
{
    __dpmi_regs r;
    unsigned char vd[80];
    unsigned long started;
    const char *reason;
    int index, offset, len, err;

    started = plat_msec();
    plat_log("CD-ROM %c: reading volume descriptor", letter);
    err = -1;
    reason = "invalid or missing descriptor";
    for (index = 0; index < 32; index++) {
        memset(vd, 0, sizeof(vd));
        dosmemput(vd, sizeof(vd), __tb);
        memset(&r, 0, sizeof(r));
        r.x.ax = 0x1505;
        r.x.cx = (unsigned short)(letter - 'A');
        r.x.dx = (unsigned short)index;
        r.x.es = (unsigned short)(__tb >> 4);
        r.x.bx = (unsigned short)(__tb & 15);
        if (__dpmi_int(0x2f, &r) != 0) {
            err = -2;
            reason = "DPMI interrupt failed";
            break;
        }
        if (r.x.flags & 1) {
            err = r.h.al;
            reason = err == 21   ? "drive not ready"
                     : err == 15 ? "invalid drive"
                                 : "DOS error";
            break;
        }
        dosmemget(__tb, sizeof(vd), vd);
        if (memcmp(vd + 1, "CD001", 5) == 0 && vd[6] == 1) {
            offset = 40;
            if (vd[0] == 255) break;
            if (vd[0] != 1) continue;
        } else if (memcmp(vd + 9, "CDROM", 5) == 0 && vd[14] == 1) {
            offset = 48;
            if (vd[8] == 255) break;
            if (vd[8] != 1) continue;
        } else {
            break;
        }
        len = 32;
        while (len > 0 && (vd[offset + len - 1] == ' ' || vd[offset + len - 1] == 0)) {
            len--;
        }
        if (len == 0) break;
        if (len > 11) {
            len = 11;
        }
        if (len >= n) {
            len = n - 1;
        }
        memcpy(out, vd + offset, (size_t)len);
        out[len] = '\0';
        err = 0;
        reason = "ok";
        break;
    }
    plat_log_step(started, "CD-ROM %c: volume descriptor error %d (%s)", letter, err,
                  reason);
    return err == 0 ? 0 : -1;
}
#endif

static int
read_volume_label(int letter, char *out, int n)
{
#ifdef __DJGPP__
    struct ffblk ff;
    char spec[8], tmp[16];
    char *dot;
    int len;

    spec[0] = (char)letter;
    spec[1] = ':';
    spec[2] = '/';
    spec[3] = '*';
    spec[4] = '.';
    spec[5] = '*';
    spec[6] = '\0';
    if (findfirst(spec, &ff, FA_LABEL) != 0) {
        return -1;
    }
    strncpy(tmp, ff.ff_name, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';
    dot = strchr(tmp, '.');
    if (dot != NULL) {
        memmove(dot, dot + 1, strlen(dot));
    }
    len = (int)strlen(tmp);
    while (len > 0 && tmp[len - 1] == ' ') {
        tmp[--len] = '\0';
    }
    if (tmp[0] == '\0') {
        return -1;
    }
    strncpy(out, tmp, (size_t)n - 1);
    out[n - 1] = '\0';
    if ((int)strlen(out) > 11) {
        out[11] = '\0';
    }
    return 0;
#else
    (void)letter;
    (void)out;
    (void)n;
    return -1;
#endif
}

#ifdef __DJGPP__
static int
write_volume_label(int letter, const char *label)
{
    unsigned char fcb[44];
    char old[12];
    __dpmi_regs r;
    int exists, len, query_error, action;

    /* Query only after the user explicitly requests this media operation.
     * Rename the label entry in place: never delete it before a write. */
    errno = 0;
    exists = read_volume_label(letter, old, sizeof(old)) == 0;
    query_error = errno;
    plat_log("volume rename %c: label query found %d, errno %d (%s)", letter, exists,
             query_error, query_error ? strerror(query_error) : "ok");
    if (!exists && query_error != ENOENT && query_error != ENMFILE) {
        return query_error ? query_error : EIO;
    }
    memset(fcb, 0, sizeof(fcb));
    fcb[0] = 0xff;
    fcb[6] = 0x08;
    fcb[7] = (unsigned char)(letter - 'A' + 1);
    memset(fcb + 8, ' ', 11);
    len = (int)strlen(label);
    if (exists) {
        memset(fcb + 8, '?', 11);
        memset(fcb + 24, ' ', 11);
        memcpy(fcb + 24, label, (size_t)len);
    } else {
        memcpy(fcb + 8, label, (size_t)len);
    }
    action = exists ? 0x17 : 0x16;
    plat_log("volume rename %c: FCB %s begin", letter, exists ? "rename" : "create");
    dosmemput(fcb, sizeof(fcb), __tb);
    memset(&r, 0, sizeof(r));
    r.h.ah = (unsigned char)action;
    r.x.ds = (unsigned short)(__tb >> 4);
    r.x.dx = (unsigned short)(__tb & 15);
    if (__dpmi_int(0x21, &r) != 0) {
        plat_log("volume rename %c: FCB %02x DPMI interrupt failed", letter, action);
        return EIO;
    }
    /* Get Extended Error must precede logging or other DOS calls. */
    if (r.h.al != 0) {
        /* FCB reports only FF. Ask DOS for the extended error immediately. */
        memset(&r, 0, sizeof(r));
        r.x.ax = 0x5900;
        if (__dpmi_int(0x21, &r) != 0) return EIO;
        plat_log(
            "volume rename %c: FCB %02x failed, DOS error %u class %u action %u locus %u",
            letter, action, (unsigned)r.x.ax, (unsigned)r.h.bh, (unsigned)r.h.bl,
            (unsigned)r.h.ch);
        switch (r.x.ax) {
        case 5:
            return EACCES;
        case 15:
            return ENODEV;
        case 19:
            return EROFS;
        case 21:
            return EBUSY;
        case 39:
        case 112:
            return ENOSPC;
        default:
            return EIO;
        }
    }
    if (!exists) {
        dosmemget(__tb, sizeof(fcb), fcb);
        /* Create leaves an open FCB on a real DOS kernel. Close the
         * updated real-mode FCB before reusing the transfer buffer. */
        /* DOSBox-X's volume-only create does not open or initialize an
         * FCB. Its unchanged zero record size distinguishes that case. */
        if (fcb[21] == 0 && fcb[22] == 0) return 0;
        memset(&r, 0, sizeof(r));
        r.h.ah = 0x10;
        r.x.ds = (unsigned short)(__tb >> 4);
        r.x.dx = (unsigned short)(__tb & 15);
        if (__dpmi_int(0x21, &r) != 0 || r.h.al != 0) {
            plat_log("volume rename %c: FCB close failed", letter);
            return EIO;
        }
    }
    return 0;
}

/* AH=3Bh changes only the named drive's directory, not the default drive.
 * FCB rename builds a drive-relative destination even for a volume label. */
static int
volume_change_dir(const char *path)
{
    __dpmi_regs r;

    dosmemput(path, strlen(path) + 1, __tb);
    memset(&r, 0, sizeof(r));
    r.h.ah = 0x3b;
    r.x.ds = (unsigned short)(__tb >> 4);
    r.x.dx = (unsigned short)(__tb & 15);
    if (__dpmi_int(0x21, &r) != 0) return EIO;
    if (r.x.flags & 1) {
        plat_log("volume rename: directory %s DOS error %u", path, (unsigned)r.x.ax);
        return __doserr_to_errno(r.x.ax);
    }
    return 0;
}
#endif

int
plat_set_volume_label(int letter, const char *label)
{
#ifdef __DJGPP__
    __dpmi_regs r;
    char saved[PLAT_PATH_N], root[4];
    int err, restore_err;

    if (label == NULL || label[0] == '\0' || strlen(label) > 11) return EINVAL;
    letter = toupper((unsigned char)letter);
    if (letter < 'A' || letter > 'Z') return ENODEV;
    if (drive_is_cdrom(letter)) return EROFS;
    /* Save this drive's directory, including when another drive is current.
     * AH=47h returns a short DOS path, suitable for restoring with AH=3Bh. */
    memset(saved, 0, sizeof(saved));
    saved[0] = (char)letter;
    saved[1] = ':';
    saved[2] = '\\';
    dosmemput(saved + 3, sizeof(saved) - 3, __tb);
    memset(&r, 0, sizeof(r));
    r.h.ah = 0x47;
    r.h.dl = (unsigned char)(letter - 'A' + 1);
    r.x.ds = (unsigned short)(__tb >> 4);
    r.x.si = (unsigned short)(__tb & 15);
    if (__dpmi_int(0x21, &r) != 0) return EIO;
    if (r.x.flags & 1) {
        plat_log("volume rename %c: current directory DOS error %u", letter,
                 (unsigned)r.x.ax);
        return __doserr_to_errno(r.x.ax);
    }
    dosmemget(__tb, sizeof(saved) - 3, saved + 3);
    saved[sizeof(saved) - 1] = '\0';
    memcpy(root, saved, 3);
    root[3] = '\0';
    plat_log("volume rename %c: using root, saved directory %s", letter, saved);
    err = volume_change_dir(root);
    if (err != 0) return err;
    err = write_volume_label(letter, label);
    restore_err = volume_change_dir(saved);
    if (restore_err != 0) {
        plat_log("volume rename %c: restore directory error %d (%s)", letter,
                 restore_err, strerror(restore_err));
        if (err == 0) {
            err = restore_err;
        }
    }
    return err;
#else
    (void)letter;
    (void)label;
    return ENOSYS;
#endif
}

int
plat_volume_label(int letter, char *out, int n)
{
    plat_log("plat_volume_label %c: called", letter);
    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    if (out == NULL || n < 2) {
        return -1;
    }
    letter = toupper((unsigned char)letter);
    /* findfirst on floppy/CD with no media: hang or Abort/Retry. */
    if (letter_removable(letter)) {
        return -1;
    }
    return read_volume_label(letter, out, n);
}

int
plat_media_label(int letter, char *out, int n)
{
    plat_log("plat_media_label %c: called", letter);
    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    if (out == NULL || n < 2) {
        return -1;
    }
    letter = toupper((unsigned char)letter);
    if (letter < 'A' || letter > 'Z') {
        return -1;
    }
    if (read_volume_label(letter, out, n) == 0) {
        return 0;
    }
#ifdef __DJGPP__
    if (drive_is_cdrom(letter)) {
        return read_cdrom_label(letter, out, n);
    }
#endif
    return -1;
}

#ifdef __DJGPP__
#if (_A_RDONLY != PLAT_ATTR_RDONLY) || (_A_HIDDEN != PLAT_ATTR_HIDDEN)                 \
    || (_A_SYSTEM != PLAT_ATTR_SYSTEM) || (_A_ARCH != PLAT_ATTR_ARCH)
#error DOS attribute bits do not match PLAT_ATTR_*
#endif
#endif

int
plat_get_attrs(const char *host, int *attrs)
{
#ifdef __DJGPP__
    int a;

    if (host == NULL || attrs == NULL) {
        return -1;
    }
    a = _chmod(host, 0);
    if (a < 0) {
        return errno ? errno : -1;
    }
    *attrs = a & PLAT_ATTR_MASK;
    return 0;
#else
    (void)host;
    (void)attrs;
    return -1;
#endif
}

int
plat_set_attrs(const char *host, int attrs)
{
#ifdef __DJGPP__
    int bits, e;

    if (host == NULL) {
        return -1;
    }
    /* A folder's current attribute includes the directory bit. Passing
     * that bit back makes INT 21h AX=4301h and DOSLFN AX=7143h BL=1
     * fail with access denied. Those calls keep the directory bit when
     * the request contains only the user bits. */
    bits = attrs & PLAT_ATTR_MASK;
    if (_chmod(host, 1, bits) < 0) {
        e = errno ? errno : -1;
    } else {
        e = 0;
    }
    plat_log("set attrs %s 0x%02x: %d", host, bits, e);
    return e;
#else
    (void)host;
    (void)attrs;
    return -1;
#endif
}

int
plat_creation_time(const char *host, unsigned long *out)
{
#ifdef __DJGPP__
    struct ffblk ff;
    struct tm tm;
    time_t t;
    unsigned short d, tim;
    int year, month, day;

    if (host == NULL || out == NULL) {
        return 0;
    }
    if (findfirst(host, &ff, FA_RDONLY | FA_HIDDEN | FA_SYSTEM | FA_DIREC) != 0) {
        return 0;
    }
    if (memcmp(ff.lfn_magic, "LFN32", 5) != 0 || ff.lfn_cdate == 0) {
        return 0;
    }
    d = ff.lfn_cdate;
    tim = ff.lfn_ctime;
    year = ((d >> 9) & 127) + 1980;
    month = (d >> 5) & 15;
    day = d & 31;
    if (month < 1 || month > 12 || day < 1 || day > 31) {
        return 0;
    }
    memset(&tm, 0, sizeof(tm));
    tm.tm_year = year - 1900;
    tm.tm_mon = month - 1;
    tm.tm_mday = day;
    tm.tm_hour = (tim >> 11) & 31;
    tm.tm_min = (tim >> 5) & 63;
    tm.tm_sec = (tim & 31) * 2;
    tm.tm_isdst = -1;
    t = mktime(&tm);
    if (t == (time_t)-1) {
        return 0;
    }
    *out = (unsigned long)t;
    return 1;
#else
    (void)host;
    (void)out;
    return 0;
#endif
}

int
plat_local_now(int *year, int *mon, int *day, int *hour, int *min, int *sec, int *hund)
{
#ifdef __DJGPP__
    struct date d;
    struct time t;

    getdate(&d);
    gettime(&t);
    /* The date read may have preceded midnight. */
    if (t.ti_hour == 0 && t.ti_min == 0) {
        getdate(&d);
    }
    if (year) {
        *year = d.da_year;
    }
    if (mon) {
        *mon = (int)d.da_mon;
    }
    if (day) {
        *day = (int)d.da_day;
    }
    if (hour) {
        *hour = (int)t.ti_hour;
    }
    if (min) {
        *min = (int)t.ti_min;
    }
    if (sec) {
        *sec = (int)t.ti_sec;
    }
    if (hund) {
        *hund = (int)t.ti_hund;
        if (*hund > 99) {
            *hund = 99;
        }
    }
    return 0;
#else
    (void)year;
    (void)mon;
    (void)day;
    (void)hour;
    (void)min;
    (void)sec;
    (void)hund;
    return -1;
#endif
}

int
plat_name_limits(const char *logical, int *component, int *path)
{
    char host[PLAT_PATH_N];
    int lfn, saved, c, p, error;
    unsigned flags;
    unsigned long started;
    char filesystem[32];

    saved = errno;
    *component = 12;
    *path = PLAT_PATH_N;
    if (plat_host_path(logical, host, sizeof(host)) != 0) {
        errno = saved;
        return 0;
    }
    started = plat_msec();
    plat_log("Filename limits query: %s", logical);
    lfn = _use_lfn(host) != 0;
    error = 0;
    if (lfn) {
        c = 255;
        p = PLAT_PATH_N;
        flags = _get_volume_info(host, &c, &p, filesystem);
        if (flags & _FILESYS_UNKNOWN) {
            error = errno;
            lfn = 0;
            c = 12;
            p = PLAT_PATH_N;
        }
        *component = c > 0 && c < 255 ? c : 255;
        *path = p > 0 && p < PLAT_PATH_N ? p : PLAT_PATH_N;
    }
    plat_log_step(
        started, "Filename limits: %s, LFN %d, component %d, path %d, error %d (%s)",
        logical, lfn, *component, *path, error, error ? strerror(error) : "ok");
    errno = saved;
    return lfn;
}

/* MSCDEX/SHSUCDX audio. The drive plays. Finder does not read sectors.
 * Request header matches mscdex_eject. IOCTL data sits at __tb and the
 * request at __tb+32 so a Q-channel buffer cannot overlap the header.
 * Disc and track addresses are fr, sec, min. Q-channel absolute time is
 * min, sec, frame at bytes 8, 9, and 10. Play is command 132, Red Book
 * mode 1: dword at 0x0E is fr|(sec<<8)|(min<<16), dword at 0x12 is the
 * frame count. Stop is 133. Resume is 136. Status bit 15 is an error.
 * Bit 9 is busy and is not an error. */
static int g_cd_letter;
static int g_cd_play;
static int g_cd_pause;
static unsigned long g_cd_frame;

static int
cd_norm(int letter)
{
    if (letter >= 'a' && letter <= 'z') {
        letter = letter - 'a' + 'A';
    }
    if (letter < 'A' || letter > 'Z') {
        return 0;
    }
    return letter;
}

static unsigned long
cd_msf_frame(int fr, int sec, int minute)
{
    if (fr < 0) {
        fr = 0;
    }
    if (sec < 0) {
        sec = 0;
    }
    if (minute < 0) {
        minute = 0;
    }
    return (unsigned long)minute * 60ul * 75ul + (unsigned long)sec * 75ul
           + (unsigned long)fr;
}

#ifdef __DJGPP__
static int
mscdex_submit(int letter, unsigned char *req, int req_n, int *status_out)
{
    __dpmi_regs r;
    unsigned long addr;
    unsigned short status;
    int drive;

    if (!drive_is_cdrom(letter)) {
        return ENODEV;
    }
    drive = cd_norm(letter) - 'A';
    addr = __tb + 32;
    dosmemput(req, req_n, addr);
    memset(&r, 0, sizeof(r));
    r.x.ax = 0x1510;
    r.x.cx = (unsigned short)drive;
    r.x.es = (unsigned short)((addr >> 4) & 0xFFFFu);
    r.x.bx = (unsigned short)(addr & 0x0Fu);
    if (__dpmi_int(0x2f, &r) != 0) {
        return EIO;
    }
    status = 0;
    dosmemget(addr + 3, 2, &status);
    if (status_out != NULL) {
        *status_out = (int)status;
    }
    if (status == 0 || (status & 0x8000u) != 0) {
        return EIO;
    }
    return 0;
}

static int
mscdex_ioctl_in(int letter, unsigned char *buf, int n, int *status_out)
{
    unsigned char req[26];
    unsigned off, seg;

    if (n < 1 || n > 32) {
        return EINVAL;
    }
    dosmemput(buf, n, __tb);
    memset(req, 0, sizeof(req));
    req[0] = 26;
    req[2] = 3;
    off = (unsigned)(__tb & 0x0Fu);
    seg = (unsigned)(__tb >> 4);
    req[14] = (unsigned char)(off & 0xFFu);
    req[15] = (unsigned char)((off >> 8) & 0xFFu);
    req[16] = (unsigned char)(seg & 0xFFu);
    req[17] = (unsigned char)((seg >> 8) & 0xFFu);
    req[18] = (unsigned char)(n & 0xFFu);
    req[19] = (unsigned char)((n >> 8) & 0xFFu);
    if (mscdex_submit(letter, req, 26, status_out) != 0) {
        return EIO;
    }
    dosmemget(__tb, n, buf);
    return 0;
}

static int
mscdex_audio_cmd(int letter, int command, unsigned long start, unsigned long count,
                 int with_range)
{
    unsigned char req[26];
    int fr, sec, minute;
    unsigned long msf;
    unsigned long left;

    memset(req, 0, sizeof(req));
    req[0] = 26;
    req[2] = (unsigned char)command;
    if (with_range) {
        left = start;
        fr = (int)(left % 75ul);
        left /= 75ul;
        sec = (int)(left % 60ul);
        minute = (int)(left / 60ul);
        msf = (unsigned long)fr | ((unsigned long)sec << 8)
              | ((unsigned long)minute << 16);
        req[13] = 1;
        req[14] = (unsigned char)(msf & 0xFFu);
        req[15] = (unsigned char)((msf >> 8) & 0xFFu);
        req[16] = (unsigned char)((msf >> 16) & 0xFFu);
        req[17] = (unsigned char)((msf >> 24) & 0xFFu);
        req[18] = (unsigned char)(count & 0xFFu);
        req[19] = (unsigned char)((count >> 8) & 0xFFu);
        req[20] = (unsigned char)((count >> 16) & 0xFFu);
        req[21] = (unsigned char)((count >> 24) & 0xFFu);
    }
    return mscdex_submit(letter, req, 26, NULL);
}
#endif

static int
cd_device(int letter)
{
#ifdef __DJGPP__
    return drive_is_cdrom(letter);
#else
    (void)letter;
    return 0;
#endif
}

int
plat_cd_toc(int letter, PlatCdToc *out)
{
    unsigned long started;
    int err, first, last, number, status;
    unsigned char buf[8];

    started = plat_msec();
    plat_log("cd toc %c: called", letter);
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
    }
    letter = cd_norm(letter);
    err = 0;
    status = 0;
    first = 0;
    last = -1;
    number = 0;
    if (letter == 0 || !cd_device(letter)) {
        err = ENODEV;
    } else if (out == NULL) {
        err = EINVAL;
    }
#ifdef __DJGPP__
    if (err == 0) {
        memset(buf, 0, sizeof(buf));
        buf[0] = 10;
        err = mscdex_ioctl_in(letter, buf, 7, &status);
        if (err == 0) {
            first = buf[1];
            last = buf[2];
            out->lead_frame = cd_msf_frame(buf[3], buf[4], buf[5]);
            if (first < 1 || last < first || last > PLAT_CD_MAX) {
                err = EIO;
            }
        }
        for (number = first; err == 0 && number <= last; number++) {
            memset(buf, 0, sizeof(buf));
            buf[0] = 11;
            buf[1] = (unsigned char)number;
            err = mscdex_ioctl_in(letter, buf, 7, &status);
            if (err != 0) {
                break;
            }
            if (out->n >= PLAT_CD_MAX) {
                break;
            }
            out->track[out->n].number = number;
            out->track[out->n].start_frame = cd_msf_frame(buf[2], buf[3], buf[4]);
            out->track[out->n].data = ((buf[6] & 0xC0) == 0x40) ? 1 : 0;
            if (out->track[out->n].data) {
                out->has_data = 1;
            } else {
                out->audio_n++;
            }
            out->n++;
        }
        if (err != 0) {
            out->n = 0;
            out->audio_n = 0;
            out->has_data = 0;
        }
    }
#else
    if (err == 0) {
        err = ENODEV;
    }
    (void)status;
    (void)buf;
    (void)first;
    (void)last;
    (void)number;
#endif
    if (out != NULL) {
        out->err = err;
    }
    plat_log_step(started, "cd toc %c: %d tracks, error %d (%s)",
                  letter != 0 ? letter : '?',
                  (out != NULL && err == 0) ? out->audio_n : 0, err,
                  err != 0 ? strerror(err) : "ok");
    return err;
}

int
plat_cd_play(int letter, unsigned long start_frame, unsigned long nframes)
{
    unsigned long started;
    int err;

    started = plat_msec();
    plat_log("cd play %c: frame %lu count %lu", letter, start_frame, nframes);
    letter = cd_norm(letter);
    err = 0;
    if (letter == 0 || !cd_device(letter)) {
        err = ENODEV;
    } else if (nframes == 0) {
        err = EINVAL;
    }
#ifdef __DJGPP__
    if (err == 0) {
        err = mscdex_audio_cmd(letter, 132, start_frame, nframes, 1);
    }
#else
    if (err == 0) {
        err = ENODEV;
    }
#endif
    if (err == 0) {
        g_cd_letter = letter;
        g_cd_frame = start_frame;
        g_cd_play = 1;
        g_cd_pause = 0;
    }
    plat_log_step(started, "cd play %c: error %d (%s)", letter != 0 ? letter : '?', err,
                  err != 0 ? strerror(err) : "ok");
    return err;
}

int
plat_cd_stop(int letter)
{
    unsigned long started;
    int err;

    started = plat_msec();
    plat_log("cd stop %c:", letter);
    letter = cd_norm(letter);
    err = 0;
    if (letter == 0 || !cd_device(letter)) {
        err = ENODEV;
    }
#ifdef __DJGPP__
    if (err == 0) {
        err = mscdex_audio_cmd(letter, 133, 0, 0, 0);
    }
#else
    if (err == 0) {
        err = ENODEV;
    }
#endif
    if (err == 0) {
        if (g_cd_letter == letter && g_cd_play && !g_cd_pause) {
            g_cd_play = 0;
            g_cd_pause = 1;
        } else if (g_cd_letter == letter) {
            g_cd_play = 0;
            g_cd_pause = 0;
            g_cd_frame = 0;
        }
    }
    plat_log_step(started, "cd stop %c: error %d (%s)", letter != 0 ? letter : '?', err,
                  err != 0 ? strerror(err) : "ok");
    return err;
}

int
plat_cd_resume(int letter)
{
    unsigned long started;
    int err;

    started = plat_msec();
    plat_log("cd resume %c:", letter);
    letter = cd_norm(letter);
    err = 0;
    if (letter == 0 || !cd_device(letter)) {
        err = ENODEV;
    } else if (!g_cd_pause || g_cd_letter != letter) {
        err = EINVAL;
    }
#ifdef __DJGPP__
    if (err == 0) {
        err = mscdex_audio_cmd(letter, 136, 0, 0, 0);
    }
#else
    if (err == 0) {
        err = ENODEV;
    }
#endif
    if (err == 0) {
        g_cd_pause = 0;
        g_cd_play = 1;
    }
    plat_log_step(started, "cd resume %c: error %d (%s)", letter != 0 ? letter : '?',
                  err, err != 0 ? strerror(err) : "ok");
    return err;
}

int
plat_cd_position(int letter, unsigned long *frame, int *playing, int *paused)
{
    unsigned char buf[11];
    unsigned long got, now;
    int status, rc;
    static unsigned long idle_log_ms;
    static unsigned long idle_log_frame;

    letter = cd_norm(letter);
    if (frame != NULL) {
        *frame = 0;
    }
    if (playing != NULL) {
        *playing = 0;
    }
    if (paused != NULL) {
        *paused = 0;
    }
    if (letter == 0 || letter != g_cd_letter) {
        return 0;
    }
    if (!g_cd_play && !g_cd_pause) {
        if (frame != NULL) {
            *frame = g_cd_frame;
        }
        return 0;
    }
    status = 0;
    rc = 0;
#ifdef __DJGPP__
    memset(buf, 0, sizeof(buf));
    buf[0] = 12;
    rc = mscdex_ioctl_in(letter, buf, 11, &status);
    if (rc == 0) {
        got = cd_msf_frame(buf[10], buf[9], buf[8]);
        g_cd_frame = got;
        /* Bit 9 stays set while the drive is in play mode. It clears
         * when the track ends, and also when a directory lookup stops
         * the disc early. */
        if (g_cd_play && (status & 0x0200) == 0) {
            now = plat_msec();
            if (idle_log_ms == 0 || got != idle_log_frame
                || now - idle_log_ms >= 500ul) {
                plat_log("cd idle %c: frame %lu status 0x%04x", letter, got,
                         (unsigned)status);
                idle_log_ms = now;
                idle_log_frame = got;
            }
            g_cd_play = 0;
            g_cd_pause = 0;
        }
    }
#else
    (void)buf;
    (void)got;
    (void)now;
    (void)status;
    (void)rc;
    (void)idle_log_ms;
    (void)idle_log_frame;
#endif
    if (frame != NULL) {
        *frame = g_cd_frame;
    }
    if (playing != NULL) {
        *playing = g_cd_play;
    }
    if (paused != NULL) {
        *paused = g_cd_pause;
    }
    return 0;
}

int
plat_cd_busy(int letter)
{
    letter = cd_norm(letter);
    if (letter == 0 || letter != g_cd_letter) {
        return 0;
    }
    return g_cd_play || g_cd_pause;
}

void
plat_cd_keep_playing(int letter)
{
    letter = cd_norm(letter);
    if (letter == 0 || letter != g_cd_letter) {
        return;
    }
    g_cd_pause = 0;
    g_cd_play = 1;
}

/* 0 not looked up, 1 absent, 2 path stored. One findfirst per candidate. */
#ifdef __DJGPP__
static int g_rescan_state;
static char g_rescan_prog[32];

static void
rescan_close(struct ffblk *ff)
{
    if (memcmp(ff->lfn_magic, "LFN32", 5) == 0 && ff->lfn_handle != 0) {
        _lfn_find_close(ff->lfn_handle);
        ff->lfn_handle = 0;
    }
}

/* A named file. Not a volume label and not a free-space query. */
static int
rescan_exists(const char *path)
{
    struct ffblk ff;
    int n;

    memset(&ff, 0, sizeof(ff));
    n = findfirst(path, &ff, FA_RDONLY | FA_HIDDEN | FA_SYSTEM | FA_ARCH);
    if (n == 0) {
        rescan_close(&ff);
    }
    if (n != 0 || (ff.ff_attrib & FA_DIREC) != 0) {
        return 0;
    }
    return 1;
}

static const char *
rescan_program(void)
{
    static const char *const names[] = {"Z:\\RESCAN.COM", "Z:\\SYSTEM\\RESCAN.COM"};
    unsigned long started;
    int i;

    if (g_rescan_state != 0) {
        return g_rescan_state == 2 ? g_rescan_prog : NULL;
    }
    started = plat_msec();
    g_rescan_prog[0] = '\0';
    for (i = 0; i < 2; i++) {
        if (rescan_exists(names[i])) {
            strncpy(g_rescan_prog, names[i], sizeof(g_rescan_prog) - 1);
            g_rescan_prog[sizeof(g_rescan_prog) - 1] = '\0';
            g_rescan_state = 2;
            plat_log_step(started, "dosbox rescan lookup %s", g_rescan_prog);
            return g_rescan_prog;
        }
    }
    g_rescan_state = 1;
    plat_log_step(started, "dosbox rescan lookup none");
    return NULL;
}

/* Z:\RESCAN.COM C: with stdout on NUL. spawn leaves COMMAND.COM out
 * of the graphics session. The shell form `> NUL` is this same handle. */
static int
rescan_run(const char *prog, int letter)
{
    char drive[3];
    int saved, nul, rc, err;
    unsigned long started;

    drive[0] = (char)letter;
    drive[1] = ':';
    drive[2] = '\0';
    fflush(stdout);
    saved = dup(1);
    if (saved < 0) {
        err = errno ? errno : EIO;
        plat_log("dosbox rescan %s %s redirect failed error=%d (%s)", prog, drive, err,
                 strerror(err));
        return -1;
    }
    nul = open("NUL", O_WRONLY);
    if (nul < 0 || dup2(nul, 1) < 0) {
        err = errno ? errno : EIO;
        if (nul >= 0) {
            close(nul);
        }
        dup2(saved, 1);
        close(saved);
        plat_log("dosbox rescan %s %s redirect failed error=%d (%s)", prog, drive, err,
                 strerror(err));
        return -1;
    }
    close(nul);
    errno = 0;
    started = plat_msec();
    rc = spawnl(P_WAIT, prog, prog, drive, (char *)0);
    err = errno;
    dup2(saved, 1);
    close(saved);
    plat_log_step(started, "dosbox rescan %s %s exit=%d error=%d (%s)", prog, drive, rc,
                  rc < 0 ? err : 0, rc < 0 && err ? strerror(err) : "none");
    return rc < 0 ? -1 : 1;
}
#endif

int
plat_dosbox_rescan(int letter)
{
#ifdef __DJGPP__
    const char *prog;

    if (letter >= 'a' && letter <= 'z') {
        letter = letter - 'a' + 'A';
    }
    if (letter < 'A' || letter > 'Z') {
        return -1;
    }
    prog = rescan_program();
    if (prog == NULL) {
        return 0;
    }
    return rescan_run(prog, letter);
#else
    (void)letter;
    return 0;
#endif
}

int
plat_local_drive(int letter)
{
    __dpmi_regs regs = {0};

    if (plat_drive_kind(letter) == PLAT_DRIVE_CDROM) return 0;
    regs.x.ax = 0x4409;
    regs.h.bl = toupper((unsigned char)letter) - 'A' + 1;
    __dpmi_int(0x21, &regs);
    return !(regs.x.flags & 1) && !(regs.x.dx & 0x1000);
}

int
plat_find_sidecar(const char *dir, char *spelling)
{
    (void)dir;
    (void)spelling;
    return 0;
}

/* DOS 4+ Get Media ID. Unformatted and pre-4.0 volumes may have no ID. */
unsigned long
plat_floppy_serial(int letter)
{
    __dpmi_regs regs = {0};
    unsigned long serial = 0;
    unsigned char record[25] = {0};

    if (letter != 'A' && letter != 'B') return 0;
    dosmemput(record, sizeof(record), __tb);
    regs.x.ax = 0x6900;
    regs.h.bl = letter - 'A' + 1;
    regs.x.ds = (unsigned short)(__tb >> 4);
    regs.x.dx = (unsigned short)(__tb & 15);
    __dpmi_int(0x21, &regs);
    if (!(regs.x.flags & 1)) {
        dosmemget(__tb + 2, sizeof(serial), &serial);
    }
    return serial;
}
