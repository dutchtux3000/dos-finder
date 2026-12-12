#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <dos.h>
#include <dpmi.h>
#include <go32.h>
#include <sys/movedata.h>
#include "platform/plat.h"

static FILE *out;
static int failures;
static int ints, stops, resumes, device_busy, force_idle, fail, bad_req;
static int play_mode, ejects;
static unsigned long play_start, play_len, q_frame;

int __wrap__is_cdrom_drive(int drive);
int __wrap___dpmi_int(int vector, __dpmi_regs *r);
int __real___dpmi_int(int vector, __dpmi_regs *r);

int
__wrap__is_cdrom_drive(int drive)
{
    return drive == 4;
}

static void
put_status(unsigned long addr, unsigned short status)
{
    dosmemput(&status, 2, addr + 3);
}

static unsigned long
dword_at(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8)
           | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

int
__wrap___dpmi_int(int vector, __dpmi_regs *r)
{
    unsigned char req[26];
    unsigned char buf[16];
    unsigned long addr, bufaddr, left;
    unsigned short status;
    unsigned off, seg;
    int cmd, track, minute, sec, fr;

    if (vector != 0x2f || r->x.ax != 0x1510) {
        return __real___dpmi_int(vector, r);
    }
    ints++;
    addr = ((unsigned long)r->x.es << 4) + r->x.bx;
    if (r->x.cx != 3 || (addr != __tb + 32 && addr != __tb + 16)) {
        bad_req++;
    }
    if (fail == 2) {
        fail = 0;
        return -1;
    }
    dosmemget(addr, sizeof(req), req);
    cmd = req[2];
    status = 0x0100;
    if (fail == 1) {
        fail = 0;
        put_status(addr, 0x8000);
        return 0;
    }
    if (cmd == 12) {
        off = (unsigned)req[14] | ((unsigned)req[15] << 8);
        seg = (unsigned)req[16] | ((unsigned)req[17] << 8);
        bufaddr = ((unsigned long)seg << 4) + off;
        dosmemget(bufaddr, 1, buf);
        if (addr != __tb + 16 || req[0] != 26 || bufaddr != __tb || buf[0] != 0
            || req[18] != 1 || req[19] != 0) {
            bad_req++;
        }
        ejects++;
    } else if (cmd == 3) {
        off = (unsigned)req[14] | ((unsigned)req[15] << 8);
        seg = (unsigned)req[16] | ((unsigned)req[17] << 8);
        bufaddr = ((unsigned long)seg << 4) + off;
        if (bufaddr != __tb) {
            bad_req++;
        }
        dosmemget(__tb, sizeof(buf), buf);
        if (buf[0] == 10) {
            buf[1] = 1;
            buf[2] = 3;
            buf[3] = 0;
            buf[4] = 0;
            buf[5] = 10;
            dosmemput(buf, 7, __tb);
        } else if (buf[0] == 11) {
            track = buf[1];
            fr = 0;
            sec = 0;
            minute = 0;
            buf[6] = 0;
            if (track == 1) {
                minute = 2;
            } else if (track == 2) {
                minute = 5;
                buf[6] = 0x40;
            } else if (track == 3) {
                minute = 7;
                buf[6] = 0x80;
            }
            buf[2] = (unsigned char)fr;
            buf[3] = (unsigned char)sec;
            buf[4] = (unsigned char)minute;
            dosmemput(buf, 7, __tb);
        } else if (buf[0] == 12) {
            left = q_frame;
            fr = (int)(left % 75ul);
            left /= 75ul;
            sec = (int)(left % 60ul);
            minute = (int)(left / 60ul);
            buf[8] = (unsigned char)minute;
            buf[9] = (unsigned char)sec;
            buf[10] = (unsigned char)fr;
            dosmemput(buf, 11, __tb);
            if (device_busy && !force_idle) {
                status = 0x0300;
            }
            force_idle = 0;
        }
    } else if (cmd == 132) {
        play_mode = req[13];
        play_start = dword_at(req + 14);
        play_len = dword_at(req + 18);
        device_busy = 1;
    } else if (cmd == 133) {
        stops++;
        device_busy = 0;
    } else if (cmd == 136) {
        resumes++;
        device_busy = 1;
    }
    put_status(addr, status);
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
main(void)
{
    PlatCdToc toc;
    char line[256], eject_error[64];
    FILE *log;
    unsigned long frame;
    int playing, paused, before, saw_toc, saw_pos, saw_eject, saw_eject_error;

    out = fopen("C:/CD.OUT", "w");
    if (out == NULL) {
        return 1;
    }
    plat_set_exe("C:/CDTEST.EXE");
    plat_log_open("CD.LOG");
    memset(&toc, 0, sizeof(toc));
    expect(plat_cd_toc('D', &toc) == 0, "disc info");
    expect(toc.n == 3 && toc.audio_n == 2 && toc.has_data && toc.lead_frame == 45000ul,
           "lead-out and track count");
    expect(toc.track[0].number == 1 && !toc.track[0].data
               && toc.track[0].start_frame == 9000ul,
           "track 1 audio at 00:02:00");
    expect(toc.track[1].number == 2 && toc.track[1].data
               && toc.track[1].start_frame == 22500ul,
           "track 2 data is kept in the TOC");
    expect(toc.track[2].number == 3 && !toc.track[2].data
               && toc.track[2].start_frame == 31500ul,
           "track 3 four-channel audio");
    expect(plat_cd_play('D', 9000ul, 13500ul) == 0, "play track 1");
    expect(play_mode == 1 && play_start == 0x00020000ul && play_len == 13500ul,
           "play uses Red Book mode, start, and frame count");
    expect(plat_cd_busy('D'), "busy after play");
    q_frame = 13500ul;
    frame = 0;
    playing = 0;
    paused = 0;
    expect(plat_cd_position('D', &frame, &playing, &paused) == 0 && frame == 13500ul
               && playing && !paused,
           "position comes from the Q absolute MSF");
    expect(plat_cd_stop('D') == 0 && stops == 1 && plat_cd_busy('D'),
           "one stop pauses and stays busy");
    expect(plat_cd_resume('D') == 0 && resumes == 1 && plat_cd_busy('D'),
           "resume continues");
    expect(plat_cd_stop('D') == 0 && plat_cd_stop('D') == 0 && !plat_cd_busy('D'),
           "a second stop clears the resume point");
    before = ints;
    expect(plat_cd_toc('C', &toc) == ENODEV && ints == before,
           "a hard disk does not call MSCDEX");
    expect(plat_cd_play('D', 9000ul, 13500ul) == 0, "play before idle");
    force_idle = 1;
    frame = 1;
    expect(plat_cd_position('D', &frame, &playing, &paused) == 0 && !plat_cd_busy('D')
               && !playing && !paused,
           "an idle Q channel ends the track");
    fail = 1;
    expect(plat_cd_play('D', 9000ul, 100ul) != 0 && !plat_cd_busy('D'),
           "device error status does not start playback");
    fail = 2;
    expect(plat_cd_stop('D') != 0, "interrupt failure is an error");
    before = ints;
    expect(plat_eject('C') != 0 && ints == before,
           "hard disk eject does not call MSCDEX");
    expect(plat_eject('D') == 0 && ejects == 1,
           "eject sends only the tray-open output command");
    expect(plat_eject('D') == 0 && ejects == 2, "eject can open the same drive again");
    fail = 1;
    expect(plat_eject('D') != 0, "eject reports device error");
    fail = 2;
    expect(plat_eject('D') != 0, "eject reports interrupt failure");
    expect(bad_req == 0, "requests use drive D and the transfer buffer");
    plat_log_close();
    saw_toc = 0;
    saw_pos = 0;
    saw_eject = saw_eject_error = 0;
    sprintf(eject_error, "plat_eject D: error %d (", EIO);
    log = fopen("C:/CD.LOG", "r");
    expect(log != NULL, "opt-in CD log opens");
    if (log != NULL) {
        while (fgets(line, (int)sizeof(line), log) != NULL) {
            if (strstr(line, "cd toc D: called") != NULL) {
                saw_toc = 1;
            }
            if (strstr(line, "plat_eject D: error 0 (ok)") != NULL
                && strstr(line, "ms") != NULL) {
                saw_eject = 1;
            }
            if (strstr(line, eject_error) != NULL) {
                saw_eject_error = 1;
            }
            if (strstr(line, "position") != NULL) {
                saw_pos = 1;
            }
        }
        fclose(log);
    }
    expect(saw_eject && saw_eject_error, "eject results and timing are logged");
    expect(saw_toc && !saw_pos, "TOC is logged and position is not");
    fprintf(out, "RESULT %s\n", failures ? "FAIL" : "OK");
    fclose(out);
    return failures ? 1 : 0;
}
