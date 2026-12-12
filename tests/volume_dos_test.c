#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dir.h>
#include <dirent.h>
#include <dos.h>
#include <dpmi.h>
#include <sys/movedata.h>
#include "fs/fs.h"
#include "platform/plat.h"

static FILE *out;
static int failures, ready, no_space, no_label, vtoc_mode, reads;
static int label_failure, label_writes, label_closes, label_opened;

int __wrap_plat_list_drives(char *letters, int max);
int __wrap_plat_drive_kind(int letter);
int __wrap__is_cdrom_drive(int drive);
unsigned __wrap__dos_getdiskfree(unsigned drive, struct diskfree_t *df);
int __wrap_findfirst(const char *spec, struct ffblk *ff, int attr);
int __real_findfirst(const char *spec, struct ffblk *ff, int attr);
int __wrap___dpmi_int(int vector, __dpmi_regs *r);
int __real___dpmi_int(int vector, __dpmi_regs *r);

int
__wrap_plat_list_drives(char *letters, int max)
{
    if (max < 1) return 0;
    letters[0] = 'D';
    return 1;
}
int
__wrap_plat_drive_kind(int letter)
{
    return letter == 'D' ? PLAT_DRIVE_CDROM : PLAT_DRIVE_FLOPPY;
}
int
__wrap__is_cdrom_drive(int drive)
{
    return drive == 4;
}

unsigned
__wrap__dos_getdiskfree(unsigned drive, struct diskfree_t *df)
{
    if (drive != 4) {
        failures++;
    }
    ready = 1;
    if (no_space) return 1;
    memset(df, 0, sizeof(*df));
    df->sectors_per_cluster = 1;
    df->bytes_per_sector = 2048;
    df->total_clusters = 1234;
    return 0;
}

int
__wrap_findfirst(const char *spec, struct ffblk *ff, int attr)
{
    if (spec[0] == 'C' || spec[0] == 'A') return __real_findfirst(spec, ff, attr);
    if (strcmp(spec, "D:/*.*") != 0 || attr != FA_LABEL) {
        failures++;
    }
    if (!ready || no_label) {
        errno = ENOENT;
        return -1;
    }
    memset(ff, 0, sizeof(*ff));
    ff->ff_attrib = FA_LABEL;
    strcpy(ff->ff_name, "TESTDISC.123");
    return 0;
}

/* The interrupt transport is mocked; the protected/real-mode transfer
 * uses the actual DJGPP transfer buffer in a native DPMI process. */
int
__wrap___dpmi_int(int vector, __dpmi_regs *r)
{
    unsigned char vd[2048];
    int type, offset, result;
    unsigned long fcb_address, query_address;
    unsigned char fcb_data[44], current_path[260];
    __dpmi_regs query;

    if (vector == 0x21 && r->h.ah == 0x10) {
        label_closes++;
    }
    if (vector == 0x21 && (r->h.ah == 0x17 || r->h.ah == 0x16)) {
        label_writes++;
        /* DOSBox-X accepts this operation from a subdirectory. Real
         * FreeDOS does not: assert the drive context at the boundary. */
        fcb_address = ((unsigned long)r->x.ds << 4) + r->x.dx;
        dosmemget(fcb_address, sizeof(fcb_data), fcb_data);
        query_address = fcb_address + 64;
        memset(current_path, 0, sizeof(current_path));
        dosmemput(current_path, sizeof(current_path), query_address);
        memset(&query, 0, sizeof(query));
        query.h.ah = 0x47;
        query.h.dl = fcb_data[7];
        query.x.ds = (unsigned short)(query_address >> 4);
        query.x.si = (unsigned short)(query_address & 15);
        if (__real___dpmi_int(0x21, &query) != 0 || (query.x.flags & 1)) {
            failures++;
        }
        dosmemget(query_address, sizeof(current_path), current_path);
        if (current_path[0] != '\0') {
            failures++;
        }
        if (label_failure == 1) {
            r->h.al = 0xff;
            return 0;
        }
        if (label_failure == 2) return -1;
    }
    if (vector == 0x21 && r->x.ax == 0x5900 && label_failure == 1) {
        r->x.ax = 19;
        return 0;
    }
    if (vector == 0x21 && r->h.ah == 0x16 && !label_failure) {
        fcb_address = ((unsigned long)r->x.ds << 4) + r->x.dx;
        result = __real___dpmi_int(vector, r);
        dosmemget(fcb_address, 44, vd);
        label_opened = vd[21] != 0 || vd[22] != 0;
        return result;
    }
    if (vector != 0x2f || r->x.ax != 0x1505) {
        return __real___dpmi_int(vector, r);
    }
    reads++;
    if (r->x.cx != 3) {
        failures++;
    }
    if (vtoc_mode == 0) {
        r->x.flags |= 1;
        r->x.ax = 21;
        return 0;
    }
    if (vtoc_mode == 5) return -1;
    if (vtoc_mode == 9) {
        return 0; /* unsupported call, no buffer write */
    }
    memset(vd, 0, sizeof(vd));
    type = r->x.dx == 0 && vtoc_mode == 2 ? 0 : 1;
    if (vtoc_mode == 8) {
        type = 0;
    }
    if (vtoc_mode == 4) {
        type = 255;
    }
    offset = vtoc_mode == 3 ? 48 : 40;
    vd[offset - 40] = (unsigned char)type;
    memcpy(vd + offset - 39, vtoc_mode == 3 ? "CDROM" : "CD001", 5);
    vd[offset - 34] = 1;
    memset(vd + offset, ' ', 32);
    if (vtoc_mode != 6) {
        memcpy(vd + offset, "DISC_WITH_A_LONG_LABEL", 22);
    }
    if (vtoc_mode == 7) {
        vd[1] = '?';
    }
    dosmemput(vd, sizeof(vd), ((unsigned long)r->x.es << 4) + r->x.bx);
    r->x.flags &= ~1;
    r->x.ax = (unsigned short)type;
    return 0;
}

static void
expect(int ok, const char *message)
{
    if (!ok) {
        fprintf(out, "FAIL %s\n", message);
        failures++;
    }
}

int
main(int argc, char **argv)
{
    const Volume *v;
    char label[12], small[4];
    char line[256], original_dir[260], rename_dir[260], current_dir[260];
    int original_drive;
    FILE *log;
    DIR *dir;
    int saw_query, saw_ready_error, saw_timing, saw_label_query, saw_fcb_failure;
    int mode;

    out = fopen("C:/VOLUME.OUT", "w");
    if (out == NULL) return 1;
    plat_log_open("VOLUME.LOG");
    expect(fs_refresh_volumes() == 1, "CD enumerated");
    v = fs_volume_letter('D');
    expect(v != NULL && !v->media && !ready && reads == 0,
           "enumeration does not touch media");
    expect(plat_volume_label('D', label, sizeof(label)) != 0 && reads == 0,
           "startup label query does not touch CD");
    fs_volume_read_media('D');
    expect(v->media && strcmp(v->label, "TESTDISC123") == 0 && v->total_k == 2468
               && reads == 0,
           "first open initializes media before label lookup");
    no_space = 1;
    fs_volume_read_media('D');
    expect(v->media && strcmp(v->label, "TESTDISC123") == 0 && v->total_k == 0,
           "size failure keeps a readable label");
    no_space = 0;
    no_label = 1;
    for (mode = 1; mode <= 3; mode++) {
        vtoc_mode = mode;
        reads = 0;
        fs_volume_read_media('D');
        expect(v->media && strcmp(v->label, "DISC_WITH_A") == 0 && v->total_k == 2468
                   && reads == (mode == 2 ? 2 : 1),
               "ISO, boot descriptor, and High Sierra fallback");
    }
    vtoc_mode = 1;
    expect(plat_media_label('d', small, sizeof(small)) == 0
               && strcmp(small, "DIS") == 0,
           "small buffer and lowercase drive");
    for (mode = 4; mode <= 7; mode++) {
        vtoc_mode = mode;
        expect(plat_media_label('D', label, sizeof(label)) != 0 && !label[0],
               "terminator, interrupt failure, blank, and malformed descriptor");
    }
    vtoc_mode = 8;
    reads = 0;
    expect(plat_media_label('D', label, sizeof(label)) != 0 && reads == 32,
           "descriptor search is bounded");
    vtoc_mode = 9;
    expect(plat_media_label('D', label, sizeof(label)) != 0 && !label[0],
           "unsupported call cannot reuse a previous descriptor");
    vtoc_mode = 0;
    fs_volume_read_media('D');
    expect(v->media && !v->label[0] && v->total_k == 2468,
           "failed label refresh removes previous disc label");
    no_space = 1;
    fs_volume_read_media('D');
    expect(!v->media && !v->label[0] && !v->total_k,
           "failed metadata clears stale media");
    reads = 0;
    expect(plat_media_label('?', label, sizeof(label)) != 0 && reads == 0,
           "invalid drive rejected");
    expect(plat_media_label('D', label, 1) != 0 && reads == 0,
           "invalid buffer rejected");
    label_closes = 0;
    expect(plat_set_volume_label('C', "FIRST LABEL") == 0,
           "native creation of previously absent label");
    expect(label_closes == label_opened,
           "created label FCB is closed when DOS opens it");
    expect(plat_volume_label('C', label, sizeof(label)) == 0
               && strcmp(label, "FIRST LABEL") == 0,
           "created label is readable");
    expect(getcwd(original_dir, sizeof(original_dir)) != NULL,
           "save initial directory");
    original_drive = getdisk();
    expect(mkdir("C:/LABELDIR", 0700) == 0 || errno == EEXIST,
           "create working directory");
    expect(chdir("C:/LABELDIR") == 0, "launch context inside a subdirectory");
    expect(getcwd(rename_dir, sizeof(rename_dir)) != NULL, "save rename directory");
    expect(plat_set_volume_label('C', "SECOND NAME") == 0,
           "native rename of existing label");
    expect(plat_volume_label('C', label, sizeof(label)) == 0
               && strcmp(label, "SECOND NAME") == 0,
           "renamed label is readable");
    dir = opendir("C:/");
    expect(dir != NULL, "open drive directory for label rename");
    if (dir != NULL) {
        readdir(dir);
        expect(plat_set_volume_label('C', "OPEN DRIVE") == 0,
               "label rename with an open drive directory");
        closedir(dir);
        expect(plat_set_volume_label('C', "SECOND NAME") == 0,
               "label rename after closing drive directory");
    }
    /* Opt in only with an actual test floppy; ordinary DOSBox-X runs
     * must not probe an absent A:. Both images are disposable in QEMU. */
    if (argc > 1 && strcmp(argv[1], "--floppy") == 0) {
        char old_floppy[12];
        expect(plat_media_label('A', old_floppy, sizeof(old_floppy)) == 0,
               "save floppy label");
        expect(mkdir("A:/LABELDIR", 0700) == 0 || errno == EEXIST,
               "create floppy working directory");
        expect(chdir("A:/LABELDIR") == 0 && chdir("C:/LABELDIR") == 0,
               "set different current directories on floppy and hard disk");
        expect(plat_set_volume_label('A', "FLOPPY2026") == 0 && getdisk() == 2,
               "rename floppy while another drive is current");
        expect(plat_media_label('A', label, sizeof(label)) == 0
                   && strcmp(label, "FLOPPY2026") == 0,
               "floppy rename is readable");
        expect(chdir("A:.") == 0 && getcwd(current_dir, sizeof(current_dir)) != NULL
                   && plat_pathcasecmp(current_dir, "A:/LABELDIR") == 0,
               "floppy per-drive directory is restored");
        expect(plat_set_volume_label('A', old_floppy) == 0, "restore floppy label");
        expect(chdir("A:/") == 0 && chdir("C:/LABELDIR") == 0,
               "leave floppy working directory");
        expect(rmdir("A:/LABELDIR") == 0, "remove floppy working directory");
    }
    label_failure = 1;
    label_writes = 0;
    expect(plat_set_volume_label('C', "FAILED") == EROFS && label_writes == 1,
           "write protection reports error without deleting or recreating label");
    label_failure = 2;
    expect(plat_set_volume_label('C', "FAILED") == EIO,
           "interrupt failure reports error");
    label_failure = 0;
    expect(
        getcwd(current_dir, sizeof(current_dir)) != NULL
            && strcmp(current_dir, rename_dir) == 0,
        "success, write protection, and interrupt failure restore current directory");
    expect(plat_volume_label('C', label, sizeof(label)) == 0
               && strcmp(label, "SECOND NAME") == 0,
           "failures preserve previous label");
    expect(plat_set_volume_label('C', "123456789012") == EINVAL,
           "platform rejects oversized label");
    expect(plat_set_volume_label('D', "NO WRITE") == EROFS,
           "CD label cannot be changed");
    expect(chdir(original_dir) == 0 && getdisk() == original_drive,
           "restore test launch directory and drive");
    expect(rmdir("C:/LABELDIR") == 0, "remove working directory");
    plat_log_close();
    saw_query = saw_ready_error = saw_timing = 0;
    saw_label_query = saw_fcb_failure = 0;
    log = fopen("C:/VOLUME.LOG", "r");
    expect(log != NULL, "opt-in media log opens");
    if (log != NULL) {
        while (fgets(line, sizeof(line), log) != NULL) {
            if (strstr(line, "volume rename C: label query found 1")) {
                saw_label_query = 1;
            }
            if (strstr(line, "FCB 17 failed, DOS error 19 class")) {
                saw_fcb_failure = 1;
            }
            if (strstr(line, "CD-ROM D: reading volume descriptor")) {
                saw_query = 1;
            }
            if (strstr(line, "error 21 (drive not ready)")) {
                saw_ready_error = 1;
            }
            if (strstr(line, "media D: size error") && strstr(line, " ms)")) {
                saw_timing = 1;
            }
        }
        fclose(log);
    }
    expect(saw_query && saw_ready_error && saw_timing,
           "media diagnostics include query entry, numeric error, reason, and timing");
    expect(saw_label_query && saw_fcb_failure,
           "label diagnostics distinguish query and FCB error with raw DOS details");
    fprintf(out, "RESULT %s\n", failures ? "FAIL" : "OK");
    fclose(out);
    return failures ? 1 : 0;
}
