#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gm_bank.h"
#include "apps/sound/midi.h"
#include "apps/sound/snddxe.h"

#define MIDI_TRACKS 64
#define MIDI_LOOK   64
#define MIDI_VOICES 18

static const int k_mod[MIDI_VOICES] = {0, 1, 2, 6, 7, 8, 12, 13, 14};
static const int k_car[MIDI_VOICES] = {3, 4, 5, 9, 10, 11, 15, 16, 17};
static const int k_op[18] = {0,  1,  2,  3,  4,  5,  8,  9,  10,
                             11, 12, 13, 16, 17, 18, 19, 20, 21};
static const int k_fnum[12] = {345, 365, 387, 410, 434, 460,
                               488, 517, 547, 580, 615, 651};

/* Short click for a drum note outside 35..81. */
static const unsigned char k_click[11] = {0x0F, 0x00, 0xF4, 0xF4, 0x00,        0x01,
                                          0x00, 0xF6, 0xF6, 0x00, (2 << 1) | 0};

typedef struct MidiTrack {
    long start;
    long end;
    long pos;
    unsigned char buf[MIDI_LOOK];
    int have;
    int boff;
    unsigned long tick;
    int running;
    int done;
    int queued;
    int status;
    int d0;
    int d1;
    int meta;
    unsigned long tempo_us;
} MidiTrack;

typedef struct Voice {
    int on;
    int ch;
    int note;
    int vel;
    unsigned long born;
    const unsigned char *pat;
    int block;
    int fn;
} Voice;

struct MidiSong {
    FILE *fp;
    int ntracks;
    int tpq;
    unsigned long tempo;
    unsigned long anchor_tick;
    unsigned long long anchor_us;
    unsigned long long now_us;
    unsigned long long length_us;
    unsigned long long sfrac;
    int primed;
    int finished;
    unsigned long clock;
    int prog[16];
    int vol[16];
    int pan[16];
    int bend[16];
    Voice voice[MIDI_VOICES];
    MidiTrack tr[MIDI_TRACKS];
};

static int
tr_get(MidiSong *s, MidiTrack *t, unsigned char *b)
{
    int n;
    long left;

    if (t->boff >= t->have) {
        t->boff = 0;
        t->have = 0;
        if (t->pos >= t->end) {
            return 0;
        }
        left = t->end - t->pos;
        n = MIDI_LOOK;
        if (left < n) {
            n = (int)left;
        }
        if (fseek(s->fp, t->pos, SEEK_SET) != 0) {
            return 0;
        }
        t->have = (int)fread(t->buf, 1, (size_t)n, s->fp);
        t->pos += t->have;
        if (t->have <= 0) {
            return 0;
        }
    }
    *b = t->buf[t->boff++];
    return 1;
}

static int
read_vlq(MidiSong *s, MidiTrack *t, unsigned long *out)
{
    unsigned long v;
    unsigned char b;
    int i;

    v = 0;
    for (i = 0; i < 4; i++) {
        if (!tr_get(s, t, &b)) {
            return 0;
        }
        v = (v << 7) | (unsigned long)(b & 0x7F);
        if ((b & 0x80) == 0) {
            *out = v;
            return 1;
        }
    }
    return 0;
}

static int
skip_n(MidiSong *s, MidiTrack *t, unsigned long n)
{
    unsigned char b;

    while (n > 0) {
        if (!tr_get(s, t, &b)) {
            return 0;
        }
        n--;
    }
    return 1;
}

static int
data_len(int status)
{
    switch (status & 0xF0) {
    case 0xC0:
    case 0xD0:
        return 1;
    case 0x80:
    case 0x90:
    case 0xA0:
    case 0xB0:
    case 0xE0:
        return 2;
    default:
        return -1;
    }
}

static void
mark_done(MidiTrack *t)
{
    t->done = 1;
    t->queued = 0;
}

static int
pull(MidiSong *s, MidiTrack *t)
{
    unsigned char b;
    unsigned long delta, len, tempo;
    int status, n, meta;

    if (t->done) {
        t->queued = 0;
        return 0;
    }
    if (!read_vlq(s, t, &delta)) {
        mark_done(t);
        return 0;
    }
    t->tick += delta;
    if (!tr_get(s, t, &b)) {
        mark_done(t);
        return 0;
    }
    if (b < 0x80) {
        if (t->running == 0) {
            mark_done(t);
            return 0;
        }
        status = t->running;
        t->d0 = (int)b;
        n = data_len(status);
        if (n == 2) {
            if (!tr_get(s, t, &b)) {
                mark_done(t);
                return 0;
            }
            t->d1 = (int)b;
        }
        t->status = status;
        t->meta = 0;
        t->queued = 1;
        return 1;
    }
    if (b == 0xFF) {
        if (!tr_get(s, t, &b)) {
            mark_done(t);
            return 0;
        }
        meta = (int)b;
        if (!read_vlq(s, t, &len)) {
            mark_done(t);
            return 0;
        }
        t->running = 0;
        t->meta = meta;
        t->status = 0xFF;
        if (meta == 0x51 && len == 3) {
            tempo = 0;
            for (n = 0; n < 3; n++) {
                if (!tr_get(s, t, &b)) {
                    mark_done(t);
                    return 0;
                }
                tempo = (tempo << 8) | b;
            }
            t->tempo_us = tempo;
        } else if (!skip_n(s, t, len)) {
            mark_done(t);
            return 0;
        }
        t->queued = 1;
        return 1;
    }
    if (b == 0xF0 || b == 0xF7) {
        t->running = 0;
        if (!read_vlq(s, t, &len) || !skip_n(s, t, len)) {
            mark_done(t);
            return 0;
        }
        return pull(s, t);
    }
    if (b == 0xF2) {
        t->running = 0;
        if (!tr_get(s, t, &b) || !tr_get(s, t, &b)) {
            mark_done(t);
            return 0;
        }
        return pull(s, t);
    }
    if (b == 0xF3) {
        t->running = 0;
        if (!tr_get(s, t, &b)) {
            mark_done(t);
            return 0;
        }
        return pull(s, t);
    }
    if (b >= 0xF0) {
        t->running = 0;
        return pull(s, t);
    }
    status = (int)b;
    n = data_len(status);
    if (n < 0) {
        mark_done(t);
        return 0;
    }
    t->running = status;
    t->status = status;
    t->meta = 0;
    if (!tr_get(s, t, &b)) {
        mark_done(t);
        return 0;
    }
    t->d0 = (int)b;
    if (n == 2) {
        if (!tr_get(s, t, &b)) {
            mark_done(t);
            return 0;
        }
        t->d1 = (int)b;
    }
    t->queued = 1;
    return 1;
}

static unsigned long long
us_of(const MidiSong *s, unsigned long tick)
{
    unsigned long dt;

    if (tick <= s->anchor_tick) {
        return s->anchor_us;
    }
    dt = tick - s->anchor_tick;
    return s->anchor_us
           + (unsigned long long)dt * (unsigned long long)s->tempo
                 / (unsigned long long)s->tpq;
}

static void
snap(MidiSong *s, unsigned long tick)
{
    s->anchor_us = us_of(s, tick);
    s->anchor_tick = tick;
}

static unsigned
bank_of(int voice)
{
    return voice >= 9 ? 0x100u : 0u;
}

static int
ch_of(int voice)
{
    return voice >= 9 ? voice - 9 : voice;
}

static void
freq_of(int note, int bend, int *block, int *fn)
{
    int n, oct, f;
    long diff;

    if (note < 0) {
        note = 0;
    }
    if (note > 127) {
        note = 127;
    }
    n = note % 12;
    oct = note / 12 - 1;
    f = k_fnum[n];
    diff = (long)bend - 8192L;
    f = f + (int)(((long)f * diff * 1003L) / (8192L * 8192L));
    while (oct < 0) {
        f /= 2;
        oct++;
    }
    if (oct > 7) {
        oct = 7;
    }
    while (f > 1023 && oct < 7) {
        f /= 2;
        oct++;
    }
    if (f > 1023) {
        f = 1023;
    }
    if (f < 0) {
        f = 0;
    }
    *block = oct;
    *fn = f;
}

static unsigned char
tl_add(unsigned char reg40, int atten)
{
    int tl;

    tl = (int)(reg40 & 63) + atten;
    if (tl > 63) {
        tl = 63;
    }
    return (unsigned char)((reg40 & 0xC0) | tl);
}

static int
atten_of(int vol, int vel)
{
    int level;

    if (vol < 0) {
        vol = 0;
    }
    if (vol > 127) {
        vol = 127;
    }
    if (vel < 0) {
        vel = 0;
    }
    if (vel > 127) {
        vel = 127;
    }
    level = vol * vel / 127;
    return (127 - level) * 63 / 127;
}

static void
write_freq(MidiWriteFn write, void *ud, int voice, int block, int fn, int on)
{
    unsigned bank;
    int ch;
    unsigned char b0;

    bank = bank_of(voice);
    ch = ch_of(voice);
    b0 = (unsigned char)((block << 2) | ((fn >> 8) & 3));
    if (on) {
        b0 = (unsigned char)(b0 | 0x20);
    }
    write(ud, 0xA0u + (unsigned)ch + bank, (unsigned char)(fn & 0xFF));
    write(ud, 0xB0u + (unsigned)ch + bank, b0);
}

static void
write_level(MidiSong *s, int voice, MidiWriteFn write, void *ud)
{
    Voice *v;
    unsigned bank;
    int atten, add;
    unsigned char mod_tl, car_tl;

    v = &s->voice[voice];
    if (!v->on || v->pat == NULL) {
        return;
    }
    bank = bank_of(voice);
    atten = atten_of(s->vol[v->ch], v->vel);
    add = v->pat[10] & 1;
    mod_tl = add ? tl_add(v->pat[1], atten) : v->pat[1];
    car_tl = tl_add(v->pat[6], atten);
    write(ud, 0x40u + (unsigned)k_op[k_mod[voice]] + bank, mod_tl);
    write(ud, 0x40u + (unsigned)k_op[k_car[voice]] + bank, car_tl);
}

static void
write_pan(MidiSong *s, int voice, MidiWriteFn write, void *ud)
{
    Voice *v;
    int pan, c0;

    v = &s->voice[voice];
    if (!v->on || v->pat == NULL) {
        return;
    }
    pan = s->pan[v->ch];
    c0 = v->pat[10] & 0x0F;
    if (pan <= 80) {
        c0 |= 0x10;
    }
    if (pan >= 48) {
        c0 |= 0x20;
    }
    write(ud, 0xC0u + (unsigned)ch_of(voice) + bank_of(voice), (unsigned char)c0);
}

static void
key_off_voice(MidiSong *s, int voice, MidiWriteFn write, void *ud)
{
    Voice *v;
    unsigned bank;

    v = &s->voice[voice];
    bank = bank_of(voice);
    write_freq(write, ud, voice, v->block, v->fn, 0);
    write(ud, 0x40u + (unsigned)k_op[k_car[voice]] + bank, 0x3F);
    v->on = 0;
}

static void
program_voice(MidiSong *s, int voice, MidiWriteFn write, void *ud)
{
    Voice *v;
    unsigned bank;
    int mo, co;
    const unsigned char *p;

    v = &s->voice[voice];
    p = v->pat;
    bank = bank_of(voice);
    mo = k_op[k_mod[voice]];
    co = k_op[k_car[voice]];
    freq_of(v->note, s->bend[v->ch], &v->block, &v->fn);
    write(ud, 0x20u + (unsigned)mo + bank, p[0]);
    write(ud, 0x60u + (unsigned)mo + bank, p[2]);
    write(ud, 0x80u + (unsigned)mo + bank, p[3]);
    write(ud, 0xE0u + (unsigned)mo + bank, p[4]);
    write(ud, 0x20u + (unsigned)co + bank, p[5]);
    write(ud, 0x60u + (unsigned)co + bank, p[7]);
    write(ud, 0x80u + (unsigned)co + bank, p[8]);
    write(ud, 0xE0u + (unsigned)co + bank, p[9]);
    write_level(s, voice, write, ud);
    write_pan(s, voice, write, ud);
    write_freq(write, ud, voice, v->block, v->fn, 0);
    write_freq(write, ud, voice, v->block, v->fn, 1);
    v->on = 1;
}

static int
alloc_voice(MidiSong *s, int ch, int note)
{
    int i, best, found;
    unsigned long born;

    found = -1;
    for (i = 0; i < MIDI_VOICES; i++) {
        if (s->voice[i].on && s->voice[i].ch == ch && s->voice[i].note == note) {
            return i;
        }
        if (!s->voice[i].on && found < 0) {
            found = i;
        }
    }
    if (found >= 0) {
        return found;
    }
    best = 0;
    born = s->voice[0].born;
    for (i = 1; i < MIDI_VOICES; i++) {
        if (s->voice[i].born < born) {
            born = s->voice[i].born;
            best = i;
        }
    }
    return best;
}

static void
note_off(MidiSong *s, int ch, int note, MidiWriteFn write, void *ud)
{
    int i;

    for (i = 0; i < MIDI_VOICES; i++) {
        if (s->voice[i].on && s->voice[i].ch == ch && s->voice[i].note == note) {
            key_off_voice(s, i, write, ud);
        }
    }
}

static void
note_on(MidiSong *s, int ch, int note, int vel, MidiWriteFn write, void *ud)
{
    int slot;
    const unsigned char *pat;

    if (vel == 0) {
        note_off(s, ch, note, write, ud);
        return;
    }
    if (ch == 9) {
        pat = gm_drum(note);
        if (pat == NULL) {
            pat = k_click;
        }
    } else {
        pat = gm_program(s->prog[ch]);
    }
    slot = alloc_voice(s, ch, note);
    if (s->voice[slot].on) {
        key_off_voice(s, slot, write, ud);
    }
    s->clock++;
    s->voice[slot].ch = ch;
    s->voice[slot].note = note;
    s->voice[slot].vel = vel;
    s->voice[slot].born = s->clock;
    s->voice[slot].pat = pat;
    s->voice[slot].on = 1;
    program_voice(s, slot, write, ud);
}

static void
all_off_ch(MidiSong *s, int ch, MidiWriteFn write, void *ud)
{
    int i;

    for (i = 0; i < MIDI_VOICES; i++) {
        if (s->voice[i].on && s->voice[i].ch == ch) {
            key_off_voice(s, i, write, ud);
        }
    }
}

static void
apply_event(MidiSong *s, MidiTrack *t, MidiWriteFn write, void *ud)
{
    int ch, i;

    if (t->meta == 0x51) {
        snap(s, t->tick);
        s->tempo = t->tempo_us != 0 ? t->tempo_us : 500000ul;
        return;
    }
    if (t->meta != 0 || t->status < 0x80 || t->status >= 0xF0) {
        return;
    }
    ch = t->status & 0x0F;
    switch (t->status & 0xF0) {
    case 0x90:
        note_on(s, ch, t->d0, t->d1, write, ud);
        break;
    case 0x80:
        note_off(s, ch, t->d0, write, ud);
        break;
    case 0xC0:
        if (ch != 9) {
            s->prog[ch] = t->d0 & 127;
        }
        break;
    case 0xB0:
        if (t->d0 == 7) {
            s->vol[ch] = t->d1 & 127;
            for (i = 0; i < MIDI_VOICES; i++) {
                if (s->voice[i].on && s->voice[i].ch == ch) {
                    write_level(s, i, write, ud);
                }
            }
        } else if (t->d0 == 10) {
            s->pan[ch] = t->d1 & 127;
            for (i = 0; i < MIDI_VOICES; i++) {
                if (s->voice[i].on && s->voice[i].ch == ch) {
                    write_pan(s, i, write, ud);
                }
            }
        } else if (t->d0 >= 120 && t->d0 <= 127) {
            all_off_ch(s, ch, write, ud);
        }
        break;
    case 0xE0:
        s->bend[ch] = (t->d0 & 127) | ((t->d1 & 127) << 7);
        for (i = 0; i < MIDI_VOICES; i++) {
            if (s->voice[i].on && s->voice[i].ch == ch) {
                freq_of(s->voice[i].note, s->bend[ch], &s->voice[i].block,
                        &s->voice[i].fn);
                write_freq(write, ud, i, s->voice[i].block, s->voice[i].fn, 1);
            }
        }
        break;
    default:
        break;
    }
}

static MidiTrack *
next_due(MidiSong *s)
{
    MidiTrack *best;
    int i;

    best = NULL;
    for (i = 0; i < s->ntracks; i++) {
        if (!s->tr[i].queued || s->tr[i].done) {
            continue;
        }
        if (best == NULL || s->tr[i].tick < best->tick) {
            best = &s->tr[i];
        }
    }
    return best;
}

/* Channel state only. Note-ons are left for a later render so a
 * seek does not sound notes that started before the new time. */
static void
apply_silent(MidiSong *s, MidiTrack *t)
{
    int ch;

    if (t->meta == 0x51) {
        snap(s, t->tick);
        s->tempo = t->tempo_us != 0 ? t->tempo_us : 500000ul;
        return;
    }
    if (t->meta != 0 || t->status < 0x80 || t->status >= 0xF0) {
        return;
    }
    ch = t->status & 0x0F;
    switch (t->status & 0xF0) {
    case 0xC0:
        if (ch != 9) {
            s->prog[ch] = t->d0 & 127;
        }
        break;
    case 0xB0:
        if (t->d0 == 7) {
            s->vol[ch] = t->d1 & 127;
        } else if (t->d0 == 10) {
            s->pan[ch] = t->d1 & 127;
        }
        break;
    case 0xE0:
        s->bend[ch] = (t->d0 & 127) | ((t->d1 & 127) << 7);
        break;
    default:
        break;
    }
}

static unsigned long long
measure_us(MidiSong *s)
{
    MidiTrack *t;
    unsigned long long last;

    last = 0;
    for (;;) {
        t = next_due(s);
        if (t == NULL) {
            break;
        }
        last = us_of(s, t->tick);
        apply_silent(s, t);
        if (t->meta == 0x2F) {
            mark_done(t);
        } else {
            t->queued = 0;
            pull(s, t);
        }
    }
    return last;
}

static void
fire_due(MidiSong *s, MidiWriteFn write, void *ud)
{
    MidiTrack *t;

    for (;;) {
        t = next_due(s);
        if (t == NULL || us_of(s, t->tick) > s->now_us) {
            return;
        }
        apply_event(s, t, write, ud);
        if (t->meta == 0x2F) {
            mark_done(t);
        } else {
            t->queued = 0;
            pull(s, t);
        }
    }
}

static void
opl_init(MidiWriteFn write, void *ud)
{
    int v;

    write(ud, 0x01, 0x20);
    write(ud, 0x105, 0x01);
    write(ud, 0x104, 0x00);
    for (v = 0; v < MIDI_VOICES; v++) {
        write(ud, 0xB0u + (unsigned)ch_of(v) + bank_of(v), 0);
        write(ud, 0x40u + (unsigned)k_op[k_car[v]] + bank_of(v), 0x3F);
    }
}

static void
reset_channels(MidiSong *s)
{
    int i;

    for (i = 0; i < 16; i++) {
        s->prog[i] = 0;
        s->vol[i] = 127;
        s->pan[i] = 64;
        s->bend[i] = 8192;
    }
    for (i = 0; i < MIDI_VOICES; i++) {
        s->voice[i].on = 0;
        s->voice[i].pat = NULL;
    }
}

static int
be32(FILE *fp, unsigned long *out)
{
    unsigned char b[4];

    if (fread(b, 1, 4, fp) != 4) {
        return 0;
    }
    *out = ((unsigned long)b[0] << 24) | ((unsigned long)b[1] << 16)
           | ((unsigned long)b[2] << 8) | (unsigned long)b[3];
    return 1;
}

static int
be16(FILE *fp, unsigned *out)
{
    unsigned char b[2];

    if (fread(b, 1, 2, fp) != 2) {
        return 0;
    }
    *out = ((unsigned)b[0] << 8) | (unsigned)b[1];
    return 1;
}

static const char *g_why = "";

static int
open_fail(const char *why)
{
    g_why = why;
    return 1;
}

const char *
midi_fail_text(void)
{
    return g_why != NULL ? g_why : "";
}

int
midi_open(FILE *fp, MidiSong **out)
{
    unsigned char id[4];
    unsigned long hdr, len;
    unsigned format, ntrks, div;
    MidiSong *s;
    int i;

    g_why = "";
    if (out != NULL) {
        *out = NULL;
    }
    if (fp == NULL || out == NULL) {
        return open_fail("It does not start with a MIDI header.");
    }
    if (fread(id, 1, 4, fp) != 4) {
        return open_fail("The MIDI header is incomplete.");
    }
    if (memcmp(id, "MThd", 4) != 0) {
        return open_fail("It does not start with a MIDI header.");
    }
    if (!be32(fp, &hdr) || hdr < 6) {
        return open_fail("The MIDI header is incomplete.");
    }
    if (!be16(fp, &format) || !be16(fp, &ntrks) || !be16(fp, &div)) {
        return open_fail("The MIDI header is incomplete.");
    }
    if (hdr > 6 && fseek(fp, (long)(hdr - 6), SEEK_CUR) != 0) {
        return open_fail("The MIDI header is incomplete.");
    }
    if (format != 0 && format != 1) {
        return open_fail("Only format 0 and format 1 are supported.");
    }
    if (div & 0x8000) {
        return open_fail("SMPTE time is not supported.");
    }
    if (div == 0) {
        return open_fail("The time division is missing.");
    }
    if (ntrks > MIDI_TRACKS) {
        return open_fail("It has more than 64 tracks.");
    }
    if (format == 0 && ntrks != 1) {
        return open_fail("A format 0 file must have one track.");
    }
    if (ntrks < 1) {
        return open_fail("It has no tracks.");
    }
    s = (MidiSong *)malloc(sizeof(*s));
    if (s == NULL) {
        return 2;
    }
    memset(s, 0, sizeof(*s));
    s->fp = fp;
    s->ntracks = (int)ntrks;
    s->tpq = (int)div;
    s->tempo = 500000ul;
    reset_channels(s);
    for (i = 0; i < s->ntracks; i++) {
        if (fread(id, 1, 4, fp) != 4 || memcmp(id, "MTrk", 4) != 0 || !be32(fp, &len)) {
            free(s);
            return open_fail("A track is missing or damaged.");
        }
        s->tr[i].start = ftell(fp);
        if (s->tr[i].start < 0) {
            free(s);
            return open_fail("The MIDI data is incomplete.");
        }
        s->tr[i].end = s->tr[i].start + (long)len;
        s->tr[i].pos = s->tr[i].start;
        if (fseek(fp, s->tr[i].end, SEEK_SET) != 0) {
            free(s);
            return open_fail("The MIDI data is incomplete.");
        }
    }
    for (i = 0; i < s->ntracks; i++) {
        s->tr[i].pos = s->tr[i].start;
        pull(s, &s->tr[i]);
    }
    s->length_us = measure_us(s);
    midi_rewind(s);
    *out = s;
    g_why = "";
    return 0;
}

void
midi_rewind(MidiSong *s)
{
    int i;

    if (s == NULL) {
        return;
    }
    s->tempo = 500000ul;
    s->anchor_tick = 0;
    s->anchor_us = 0;
    s->now_us = 0;
    s->sfrac = 0;
    s->primed = 0;
    s->finished = 0;
    s->clock = 0;
    reset_channels(s);
    for (i = 0; i < s->ntracks; i++) {
        s->tr[i].pos = s->tr[i].start;
        s->tr[i].have = 0;
        s->tr[i].boff = 0;
        s->tr[i].tick = 0;
        s->tr[i].running = 0;
        s->tr[i].done = 0;
        s->tr[i].queued = 0;
        pull(s, &s->tr[i]);
    }
}

static unsigned long
us_to_ms(unsigned long long us)
{
    unsigned long long ms;

    ms = us / 1000ull;
    if (ms > 0xffffffffull) {
        return 0xfffffffful;
    }
    return (unsigned long)ms;
}

unsigned long
midi_ms(const MidiSong *s)
{
    if (s == NULL) {
        return 0;
    }
    return us_to_ms(s->now_us);
}

unsigned long
midi_ms_total(const MidiSong *s)
{
    if (s == NULL) {
        return 0;
    }
    return us_to_ms(s->length_us);
}

void
midi_seek_ms(MidiSong *s, unsigned long ms)
{
    unsigned long long target;
    int primed;
    MidiTrack *t;

    if (s == NULL) {
        return;
    }
    primed = s->primed;
    target = (unsigned long long)ms * 1000ull;
    if (s->length_us > 0 && target > s->length_us) {
        target = s->length_us;
    }
    midi_rewind(s);
    s->primed = primed;
    if (target == 0) {
        return;
    }
    for (;;) {
        t = next_due(s);
        if (t == NULL) {
            break;
        }
        if (us_of(s, t->tick) >= target) {
            break;
        }
        apply_silent(s, t);
        if (t->meta == 0x2F) {
            mark_done(t);
        } else {
            t->queued = 0;
            pull(s, t);
        }
    }
    s->now_us = target;
    s->sfrac = 0;
    if (next_due(s) == NULL) {
        s->finished = 1;
    }
}

int
midi_render(MidiSong *s, int rate, int frames, MidiWriteFn write, void *ud)
{
    unsigned long long num, add;

    if (s == NULL || write == NULL || rate <= 0) {
        return 0;
    }
    if (s->finished) {
        return 0;
    }
    if (!s->primed) {
        opl_init(write, ud);
        s->primed = 1;
    }
    fire_due(s, write, ud);
    if (frames < 0) {
        frames = 0;
    }
    num = s->sfrac + (unsigned long long)frames * 1000000ull;
    add = num / (unsigned long long)rate;
    s->sfrac = num % (unsigned long long)rate;
    s->now_us += add;
    fire_due(s, write, ud);
    if (next_due(s) == NULL) {
        s->finished = 1;
        return 0;
    }
    return 1;
}

void
midi_notes_off(MidiSong *s, MidiWriteFn write, void *ud)
{
    int i;

    if (s == NULL || write == NULL) {
        return;
    }
    for (i = 0; i < MIDI_VOICES; i++) {
        if (s->voice[i].on) {
            key_off_voice(s, i, write, ud);
        } else {
            write(ud, 0xB0u + (unsigned)ch_of(i) + bank_of(i), 0);
            write(ud, 0x40u + (unsigned)k_op[k_car[i]] + bank_of(i), 0x3F);
        }
    }
}

void
midi_close(MidiSong *s)
{
    if (s == NULL) {
        return;
    }
    s->fp = NULL;
    free(s);
}

static int
midi_codec_open(FILE *fp, void **song)
{
    MidiSong *s;
    int rc;

    if (song == NULL) {
        return 1;
    }
    *song = NULL;
    s = NULL;
    rc = midi_open(fp, &s);
    if (rc != 0) {
        return rc;
    }
    *song = s;
    return 0;
}

static void
midi_codec_close(void *song)
{
    midi_close((MidiSong *)song);
}

static void
midi_codec_rewind(void *song)
{
    midi_rewind((MidiSong *)song);
}

static unsigned long
midi_codec_ms(const void *song)
{
    return midi_ms((const MidiSong *)song);
}

static unsigned long
midi_codec_ms_total(const void *song)
{
    return midi_ms_total((const MidiSong *)song);
}

static void
midi_codec_seek(void *song, unsigned long ms)
{
    midi_seek_ms((MidiSong *)song, ms);
}

static int
midi_codec_rate(const void *song)
{
    return song != NULL ? 44100 : 0;
}

static int
midi_codec_channels(const void *song)
{
    return song != NULL ? 2 : 0;
}

static int
midi_codec_bits(const void *song)
{
    return song != NULL ? 16 : 0;
}

static int
midi_codec_render(void *song, int rate, int frames, SndOplWrite write, void *ud)
{
    return midi_render((MidiSong *)song, rate, frames, write, ud);
}

static void
midi_codec_notes_off(void *song, SndOplWrite write, void *ud)
{
    midi_notes_off((MidiSong *)song, write, ud);
}

const SndCodec midi_api = {.open = midi_codec_open,
                           .fail_text = midi_fail_text,
                           .close = midi_codec_close,
                           .rewind = midi_codec_rewind,
                           .ms = midi_codec_ms,
                           .ms_total = midi_codec_ms_total,
                           .seek_ms = midi_codec_seek,
                           .rate = midi_codec_rate,
                           .channels = midi_codec_channels,
                           .bits = midi_codec_bits,
                           .render = midi_codec_render,
                           .notes_off = midi_codec_notes_off};
