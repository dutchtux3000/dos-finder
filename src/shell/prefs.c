#include "res/resources.h"
#include <stdio.h>
#include <string.h>

#include <mgrx.h>

#include "shell/prefs.h"
#include "platform/plat.h"
#include "ui/finderui.h"

/* Index 4 is GrMouseSetSpeed(1, 1), the speed GrEventInit installs. */
static const int k_speed_mult[PREFS_SPEED_N] = {
    1, 1, 1, 1, 1, 2, 3, 4, 6
};
static const int k_speed_div[PREFS_SPEED_N] = {
    6, 4, 3, 2, 1, 1, 1, 1, 1
};

const int prefs_key_delays[PREFS_KEY_DELAY_N] = { 1000, 750, 500, 250, 0 };
const int prefs_key_rates[PREFS_KEY_RATE_N] = { 2, 6, 10, 15, 20, 30, 0 };
const int prefs_blink_rates[5] = { 0, 800, 500, 300, 200 };

/* Nearest supported step, including out-of-range INI values. */
int
prefs_step_index(int value, const int *steps, int n)
{
    int i, best;
    unsigned long delta, distance;

    best = 0;
    distance = ~0UL;
    for (i = 0; i < n; i++) {
        if (value >= steps[i]) {
            delta = (unsigned long)value - (unsigned long)steps[i];
        } else {
            delta = (unsigned long)steps[i] - (unsigned long)value;
        }
        if (delta < distance) {
            distance = delta;
            best = i;
        }
    }
    return best;
}

static FinderPrefs g_prefs;
static int g_first_help_seen;

static int
bpp_ok(int bpp)
{
    return bpp == 4 || bpp == 8 || bpp == 16 || bpp == 24 || bpp == 32;
}

static int
size_ok(int w, int h)
{
    /* A detected size (for example 1280x1024) must survive. Chrome
     * does not fit below 640x480. The mode set still falls back when
     * the driver does not have this size. */
    if (w < FINDER_RES_VGA_W || h < FINDER_RES_VGA_H) {
        return 0;
    }
    if (w > 8192 || h > 8192) {
        return 0;
    }
    return 1;
}

void
prefs_defaults(FinderPrefs *p)
{
    if (p == NULL) {
        return;
    }
    p->width = FINDER_RES_VGA_W;
    p->height = FINDER_RES_VGA_H;
    p->bpp = 4;
    p->mouse = 4;
    p->dblclick_ms = 500;
    p->color = 15;
    p->pattern = 0;
    p->hour12 = 0;
    p->dateformat = 0;
    p->seconds = 0;
    p->saver = 0;
    p->savermin = 15;
    p->saverstyle = PREFS_SAVER_BLANK;
    p->wrap = 0;
    p->livedrag = 0;
    p->livescroll = 1;
    p->keydelay = PREFS_KEY_DELAY_DEFAULT;
    p->keyrate = PREFS_KEY_RATE_DEFAULT;
    p->blink = 500;
    p->menublink = 3;
    p->folderview = PREFS_FOLDER_VIEW_ICON;
    p->soundbg = 0;
    p->mutemaster = 0;
    p->mutepcm = 0;
    p->mutemidi = 0;
    p->mutecd = 0;
    p->volmaster = 31;
    p->volpcm = 31;
    p->volmidi = 31;
    p->volcd = 31;

    p->wheel = 1;
    p->dark = 0;
}

void
prefs_sanitize(FinderPrefs *p)
{
    if (p == NULL) {
        return;
    }
    if (!size_ok(p->width, p->height)) {
        p->width = FINDER_RES_VGA_W;
        p->height = FINDER_RES_VGA_H;
    }
    /* Store the label. A 15-bit mode is 16. */
    if (p->bpp == 15) {
        p->bpp = 16;
    }
    if (!bpp_ok(p->bpp)) {
        p->bpp = 4;
    }
    if (p->mouse < 0) {
        p->mouse = 0;
    }
    if (p->mouse >= PREFS_SPEED_N) {
        p->mouse = PREFS_SPEED_N - 1;
    }
    if (p->dblclick_ms < PREFS_DBL_MIN) {
        p->dblclick_ms = PREFS_DBL_MIN;
    }
    if (p->dblclick_ms > PREFS_DBL_MAX) {
        p->dblclick_ms = PREFS_DBL_MAX;
    }
    p->dblclick_ms = ((p->dblclick_ms + 50) / 100) * 100;
    if (p->dblclick_ms < PREFS_DBL_MIN) {
        p->dblclick_ms = PREFS_DBL_MIN;
    }
    if (p->dblclick_ms > PREFS_DBL_MAX) {
        p->dblclick_ms = PREFS_DBL_MAX;
    }
    if (p->color < 0) {
        p->color = 0;
    }
    if (p->color > 15) {
        p->color = 15;
    }
    if (p->pattern < 0 || p->pattern >= UI_DESK_PATTERNS) {
        p->pattern = 0;
    }
    p->keydelay = prefs_key_delays[prefs_step_index(p->keydelay, prefs_key_delays, PREFS_KEY_DELAY_N)];
    p->keyrate = prefs_key_rates[prefs_step_index(p->keyrate, prefs_key_rates, PREFS_KEY_RATE_N)];
    p->blink = prefs_blink_rates[prefs_step_index(p->blink, prefs_blink_rates, 5)];
    if (p->menublink < 0) {
        p->menublink = 0;
    }
    if (p->menublink > 3) {
        p->menublink = 3;
    }
    if (p->folderview < 0 || p->folderview >= PREFS_FOLDER_VIEW_N)
        p->folderview = PREFS_FOLDER_VIEW_ICON;
    p->saver = p->saver ? 1 : 0;
    p->savermin = plat_clamp_int(p->savermin, 1, 60);
    if (p->saverstyle < 0 || p->saverstyle >= PREFS_SAVER_N)
        p->saverstyle = PREFS_SAVER_BLANK;
    p->hour12 = p->hour12 ? 1 : 0;
    if (p->dateformat < 0 || p->dateformat >= UI_DATE_FORMAT_N) p->dateformat = 0;
    p->seconds = p->seconds ? 1 : 0;
    p->wrap = p->wrap ? 1 : 0;
    p->livedrag = p->livedrag ? 1 : 0;
    p->livescroll = p->livescroll ? 1 : 0;
    p->soundbg = p->soundbg ? 1 : 0;
    p->mutemaster = p->mutemaster ? 1 : 0;
    p->mutepcm = p->mutepcm ? 1 : 0;
    p->mutemidi = p->mutemidi ? 1 : 0;
    p->mutecd = p->mutecd ? 1 : 0;
    p->volmaster = plat_clamp_int(p->volmaster, 0, 31);
    p->volpcm = plat_clamp_int(p->volpcm, 0, 31);
    p->volmidi = plat_clamp_int(p->volmidi, 0, 31);
    p->volcd = plat_clamp_int(p->volcd, 0, 31);

    p->wheel = p->wheel ? 1 : 0;
    p->dark = p->dark ? 1 : 0;
}

void
prefs_get(FinderPrefs *out)
{
    if (out == NULL) {
        return;
    }
    *out = g_prefs;
}

void
prefs_set(const FinderPrefs *in)
{
    if (in == NULL) {
        return;
    }
    g_prefs = *in;
    prefs_sanitize(&g_prefs);
}

static int
key_eq(const char *a, const char *b)
{
    unsigned char ca, cb;

    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a || *b) {
        ca = (unsigned char)*a;
        cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') {
            ca = (unsigned char)(ca - 'A' + 'a');
        }
        if (cb >= 'A' && cb <= 'Z') {
            cb = (unsigned char)(cb - 'A' + 'a');
        }
        if (ca != cb) {
            return 0;
        }
        if (*a) {
            a++;
        }
        if (*b) {
            b++;
        }
    }
    return 1;
}

static char *
skip_space(char *s)
{
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    return s;
}

static void
rtrim(char *s)
{
    int n;

    n = (int)strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t'
                     || s[n - 1] == '\r' || s[n - 1] == '\n')) {
        n--;
        s[n] = '\0';
    }
}

static int
parse_int(const char *s, int *out)
{
    int v, any, sign;

    v = 0;
    any = 0;
    sign = 1;
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    if (*s == '-') {
        sign = -1;
        s++;
    }
    while (*s >= '0' && *s <= '9') {
        any = 1;
        v = v * 10 + (*s - '0');
        s++;
    }
    if (!any) {
        return 0;
    }
    *out = v * sign;
    return 1;
}

static void
apply_key(FinderPrefs *p, const char *key, const char *val)
{
    int n;

    if (!parse_int(val, &n)) {
        return;
    }
    if (key_eq(key, "firsthelp")) {
        g_first_help_seen = n != 0;
    } else if (key_eq(key, "keydelay")) {
        p->keydelay = n;
    } else if (key_eq(key, "keyrate")) {
        p->keyrate = n;
    } else if (key_eq(key, "menublink")) {
        p->menublink = n;
    } else if (key_eq(key, "folderview")) {
        p->folderview = n;
    } else if (key_eq(key, "blink")) {
        p->blink = n;
    } else if (key_eq(key, "width")) {
        p->width = n;
    } else if (key_eq(key, "height")) {
        p->height = n;
    } else if (key_eq(key, "bpp")) {
        p->bpp = n;
    } else if (key_eq(key, "mouse")) {
        p->mouse = n;
    } else if (key_eq(key, "dblclick")) {
        p->dblclick_ms = n;
    } else if (key_eq(key, "color")) {
        p->color = n;
    } else if (key_eq(key, "pattern")) {
        p->pattern = n;
    } else if (key_eq(key, "saver")) {
        p->saver = n;
    } else if (key_eq(key, "savermin")) {
        p->savermin = n;
    } else if (key_eq(key, "saverstyle")) {
        p->saverstyle = n;
    } else if (key_eq(key, "hour12")) {
        p->hour12 = n;
    } else if (key_eq(key, "dateformat")) {
        p->dateformat = n;
    } else if (key_eq(key, "seconds")) {
        p->seconds = n;
    } else if (key_eq(key, "wrap")) {
        p->wrap = n;
    } else if (key_eq(key, "livedrag")) {
        p->livedrag = n;
    } else if (key_eq(key, "livescroll")) {
        p->livescroll = n;
    } else if (key_eq(key, "mutemaster")) {
        p->mutemaster = n;
    } else if (key_eq(key, "mutepcm")) {
        p->mutepcm = n;
    } else if (key_eq(key, "mutemidi")) {
        p->mutemidi = n;
    } else if (key_eq(key, "mutecd")) {
        p->mutecd = n;
    } else if (key_eq(key, "volmaster")) {
        p->volmaster = n;
    } else if (key_eq(key, "volpcm")) {
        p->volpcm = n;
    } else if (key_eq(key, "volmidi")) {
        p->volmidi = n;
    } else if (key_eq(key, "volcd")) {
        p->volcd = n;
    } else if (key_eq(key, "soundbg")) {
        p->soundbg = n;
    } else if (key_eq(key, "wheel")) {
        p->wheel = n;
    } else if (key_eq(key, "dark")) {
        p->dark = n;
    }
}

static int
ini_host(char *host, int n)
{
    char dir[PLAT_PATH_N];
    char logical[PLAT_PATH_N];
    int len;

    if (host == NULL || n < 4) {
        return -1;
    }
    if (plat_install_dir(dir, (int)sizeof(dir)) != 0) {
        return -1;
    }
    len = (int)strlen(dir);
    if (len < 1 || len + 11 >= (int)sizeof(logical)) {
        return -1;
    }
    if (dir[len - 1] != '/' && dir[len - 1] != '\\') {
        if (len + 1 >= (int)sizeof(dir)) {
            return -1;
        }
        dir[len] = '/';
        dir[len + 1] = '\0';
        len++;
    }
    if (len + 11 >= (int)sizeof(logical)) {
        return -1;
    }
    memcpy(logical, dir, (size_t)len);
    memcpy(logical + len, "FINDER.INI", 11);
    return plat_host_path(logical, host, n);
}

void
prefs_load(void)
{
    FILE *fp;
    char host[PLAT_PATH_N];
    char line[96];
    char *key, *eq, *val;
    FinderPrefs p;

    g_first_help_seen = 0;
    prefs_defaults(&g_prefs);
    prefs_defaults(&p);
    if (ini_host(host, (int)sizeof(host)) != 0) {
        return;
    }
    fp = fopen(host, "r");
    if (fp == NULL) {
        return;
    }
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        rtrim(line);
        key = skip_space(line);
        if (key[0] == '\0' || key[0] == ';' || key[0] == '#') {
            continue;
        }
        eq = strchr(key, '=');
        if (eq == NULL) {
            continue;
        }
        *eq = '\0';
        val = skip_space(eq + 1);
        rtrim(key);
        apply_key(&p, key, val);
    }
    fclose(fp);
    prefs_sanitize(&p);
    g_prefs = p;
    plat_log("DOS Finder: loaded %s (%dx%d, %d-bit)",
            host, p.width, p.height, p.bpp);
}

int
prefs_save(void)
{
    FILE *fp;
    char host[PLAT_PATH_N];
    FinderPrefs p;

    p = g_prefs;
    prefs_sanitize(&p);
    g_prefs = p;
    if (ini_host(host, (int)sizeof(host)) != 0) {
        return -1;
    }
    fp = fopen(host, "w");
    if (fp == NULL) {
        return -1;
    }
    fprintf(fp, "; DOS Finder settings\n");
    fprintf(fp, "firsthelp=%d\n", g_first_help_seen);
    fprintf(fp, "width=%d\n", p.width);
    fprintf(fp, "height=%d\n", p.height);
    fprintf(fp, "bpp=%d\n", p.bpp);
    fprintf(fp, "keydelay=%d\n", p.keydelay);
    fprintf(fp, "keyrate=%d\n", p.keyrate);
    fprintf(fp, "blink=%d\n", p.blink);
    fprintf(fp, "menublink=%d\n", p.menublink);
    fprintf(fp, "folderview=%d\n", p.folderview);
    fprintf(fp, "mouse=%d\n", p.mouse);
    fprintf(fp, "dblclick=%d\n", p.dblclick_ms);
    fprintf(fp, "color=%d\n", p.color);
    fprintf(fp, "pattern=%d\n", p.pattern);
    fprintf(fp, "saver=%d\n", p.saver);
    fprintf(fp, "savermin=%d\n", p.savermin);
    fprintf(fp, "saverstyle=%d\n", p.saverstyle);
    fprintf(fp, "hour12=%d\n", p.hour12);
    fprintf(fp, "dateformat=%d\n", p.dateformat);
    fprintf(fp, "seconds=%d\n", p.seconds);
    fprintf(fp, "wrap=%d\n", p.wrap);
    fprintf(fp, "livedrag=%d\n", p.livedrag);
    fprintf(fp, "livescroll=%d\n", p.livescroll);
    fprintf(fp, "soundbg=%d\n", p.soundbg);
    fprintf(fp, "mutemaster=%d\n", p.mutemaster);
    fprintf(fp, "mutepcm=%d\n", p.mutepcm);
    fprintf(fp, "mutemidi=%d\n", p.mutemidi);
    fprintf(fp, "mutecd=%d\n", p.mutecd);
    fprintf(fp, "volmaster=%d\n", p.volmaster);
    fprintf(fp, "volpcm=%d\n", p.volpcm);
    fprintf(fp, "volmidi=%d\n", p.volmidi);
    fprintf(fp, "volcd=%d\n", p.volcd);

    fprintf(fp, "wheel=%d\n", p.wheel);
    fprintf(fp, "dark=%d\n", p.dark);
    if (fclose(fp) != 0) {
        return -1;
    }
    return 0;
}

int
prefs_first_help_seen(void)
{
    return g_first_help_seen;
}

int
prefs_mark_first_help_seen(void)
{
    g_first_help_seen = 1;
    return prefs_save();
}

void
prefs_apply(void)
{
    int i;

    ui_keyboard_set(g_prefs.keydelay, g_prefs.keyrate, g_prefs.blink);
    ui_menu_set_blink(g_prefs.menublink);
    i = g_prefs.mouse;
    if (i < 0 || i >= PREFS_SPEED_N) {
        i = 4;
    }
    /* DOS scales mickeys by mult/div. X11 motion is absolute and ignores
     * these factors; the value is still stored for a DOS session. */
    GrMouseSetSpeed(k_speed_mult[i], k_speed_div[i]);
    ui_set_dblclick_ms(g_prefs.dblclick_ms);
    patterns_set_desktop(g_prefs.color, g_prefs.pattern);
    ui_datetime_set(g_prefs.hour12, g_prefs.dateformat);
    ui_clock_set_seconds(g_prefs.seconds);
    ui_set_live_drag(g_prefs.livedrag);
    ui_set_live_scroll(g_prefs.livescroll);
    ui_set_wheel(g_prefs.wheel);
    ui_set_dark(g_prefs.dark);
}
