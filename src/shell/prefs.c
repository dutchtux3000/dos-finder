#include "res/resources.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mgrx.h>

#include "shell/prefs.h"
#include "shell/types.h"
#include "apps/editor/wrapset.h"
#include "apps/sound/soundset.h"
#include "apps/sound/audioset.h"
#include "fs/fs.h"
#include "fs/ini.h"
#include "platform/plat.h"
#include "ui/finderui.h"

/* Index 4 is GrMouseSetSpeed(1, 1), the speed GrEventInit installs. */
static const int k_speed_mult[PREFS_SPEED_N] = {1, 1, 1, 1, 1, 2, 3, 4, 6};
static const int k_speed_div[PREFS_SPEED_N] = {6, 4, 3, 2, 1, 1, 1, 1, 1};

const int prefs_key_delays[PREFS_KEY_DELAY_N] = {1000, 750, 500, 250, 0};
const int prefs_key_rates[PREFS_KEY_RATE_N] = {2, 6, 10, 15, 20, 30, 0};
const int prefs_blink_rates[5] = {0, 800, 500, 300, 200};

static void sanitize_assoc(FinderPrefs *p);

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
/* 1 until the editor store has committed its migration marker. */
static int g_wrap_legacy = 1;
static int g_wrap_in_file;
static int g_soundbg_legacy = 1;
static int g_soundbg_in_file;
static int g_levels_legacy = 1;
static int g_levels_in_file;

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
    p->swapbuttons = 0;
    p->dblclick_ms = 500;
    p->color = 15;
    p->pattern = 0;
    p->hour12 = 0;
    p->dateformat = 0;
    p->seconds = 0;
    p->timezone = PLAT_ZONE_SYSTEM;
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
    p->showhidden = FINDER_FALSE;
    p->showcomments = FINDER_FALSE;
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
    p->menutitle = 0;
    memset(p->app_pins, 0, sizeof(p->app_pins));
    p->app_pin_count = 3;
    strcpy(p->app_pins[0], "CALC.APP");
    strcpy(p->app_pins[1], "CDPLAYER.APP");
    strcpy(p->app_pins[2], "MIXER.APP");
    p->assoc_count = 0;
    memset(p->assoc_ext, 0, sizeof(p->assoc_ext));
    memset(p->assoc_app, 0, sizeof(p->assoc_app));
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
    p->swapbuttons = p->swapbuttons ? 1 : 0;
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
    p->keydelay = prefs_key_delays[prefs_step_index(p->keydelay, prefs_key_delays,
                                                    PREFS_KEY_DELAY_N)];
    p->keyrate = prefs_key_rates[prefs_step_index(p->keyrate, prefs_key_rates,
                                                  PREFS_KEY_RATE_N)];
    p->blink = prefs_blink_rates[prefs_step_index(p->blink, prefs_blink_rates, 5)];
    p->app_pin_count = plat_clamp_int(p->app_pin_count, 0, APP_PIN_MAX);
    if (p->menublink < 0) {
        p->menublink = 0;
    }
    if (p->menublink > 3) {
        p->menublink = 3;
    }
    p->showhidden = p->showhidden != 0;
    p->showcomments = p->showcomments != 0;
    if (p->folderview < 0 || p->folderview >= PREFS_FOLDER_VIEW_N) {
        p->folderview = PREFS_FOLDER_VIEW_ICON;
    }
    p->saver = p->saver ? 1 : 0;
    p->savermin = plat_clamp_int(p->savermin, 1, 60);
    if (p->saverstyle < 0 || p->saverstyle >= PREFS_SAVER_N) {
        p->saverstyle = PREFS_SAVER_BLANK;
    }
    p->hour12 = p->hour12 ? 1 : 0;
    if (p->dateformat < 0 || p->dateformat >= UI_DATE_FORMAT_N) {
        p->dateformat = 0;
    }
    p->seconds = p->seconds ? 1 : 0;
    if (p->timezone < 0 || p->timezone >= plat_timezone_count()) {
        p->timezone = PLAT_ZONE_SYSTEM;
    }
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
    p->menutitle = p->menutitle ? 1 : 0;
    sanitize_assoc(p);
}

int
prefs_show_hidden(void)
{
    return g_prefs.showhidden;
}

int
prefs_show_comments(void)
{
    return g_prefs.showcomments;
}

int
prefs_menu_title_enabled(void)
{
    return g_prefs.menutitle;
}

void
prefs_get(FinderPrefs *out)
{
    if (out == NULL) {
        return;
    }
    *out = g_prefs;
}

PlatTimeZone
prefs_get_timezone(void)
{
    return g_prefs.timezone;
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
    while (n > 0
           && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r'
               || s[n - 1] == '\n')) {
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

    if (key_eq(key, "timezone")) {
        p->timezone = plat_timezone_find(val);
        return;
    }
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
    } else if (key_eq(key, "showhidden")) {
        p->showhidden = n;
    } else if (key_eq(key, "showcomments")) {
        p->showcomments = n;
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
    } else if (key_eq(key, "swapbuttons")) {
        p->swapbuttons = n;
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
        g_wrap_in_file = 1;
    } else if (key_eq(key, "livedrag")) {
        p->livedrag = n;
    } else if (key_eq(key, "livescroll")) {
        p->livescroll = n;
    } else if (key_eq(key, "mutemaster")) {
        p->mutemaster = n;
        g_levels_in_file = 1;
    } else if (key_eq(key, "mutepcm")) {
        p->mutepcm = n;
        g_levels_in_file = 1;
    } else if (key_eq(key, "mutemidi")) {
        p->mutemidi = n;
        g_levels_in_file = 1;
    } else if (key_eq(key, "mutecd")) {
        p->mutecd = n;
        g_levels_in_file = 1;
    } else if (key_eq(key, "volmaster")) {
        p->volmaster = n;
        g_levels_in_file = 1;
    } else if (key_eq(key, "volpcm")) {
        p->volpcm = n;
        g_levels_in_file = 1;
    } else if (key_eq(key, "volmidi")) {
        p->volmidi = n;
        g_levels_in_file = 1;
    } else if (key_eq(key, "volcd")) {
        p->volcd = n;
        g_levels_in_file = 1;
    } else if (key_eq(key, "soundbg")) {
        p->soundbg = n;
        g_soundbg_in_file = 1;
    } else if (key_eq(key, "wheel")) {
        p->wheel = n;
    } else if (key_eq(key, "dark")) {
        p->dark = n;
    } else if (key_eq(key, "menutitle")) {
        p->menutitle = n;
    }
}

static int
ini_host(const char *name, char *host, int n)
{
    char dir[PLAT_PATH_N];
    char logical[PLAT_PATH_N];

    if (plat_install_dir(dir, sizeof(dir)) != 0
        || fs_join(logical, sizeof(logical), dir, name) != 0) {
        return EINVAL;
    }
    return plat_host_path(logical, host, n) == 0 ? 0 : EINVAL;
}

static void
upper_text(char *s)
{
    if (s == NULL) {
        return;
    }
    for (; *s != '\0'; s++) {
        if (*s >= 'a' && *s <= 'z') {
            *s = (char)(*s - 'a' + 'A');
        }
    }
}

static int
assoc_ext_ok(const char *ext)
{
    int i, n;

    if (ext == NULL) {
        return 0;
    }
    n = (int)strlen(ext);
    if (n < 1 || n > 12) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (!((ext[i] >= 'A' && ext[i] <= 'Z') || (ext[i] >= '0' && ext[i] <= '9'))) {
            return 0;
        }
    }
    return 1;
}

/* Same 8.3 bundle id as the catalog, stored in uppercase. */
static int
assoc_id_ok(const char *id)
{
    const char *dot, *p;

    if (id == NULL) {
        return 0;
    }
    dot = strchr(id, '.');
    if (dot == NULL || dot == id || dot - id > 8 || strcmp(dot, ".APP") != 0) {
        return 0;
    }
    for (p = id; p < dot; p++) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9')
              || strchr("_-$~!#%&'()@^`{}", *p) != NULL)) {
            return 0;
        }
    }
    return 1;
}

/* Drop invalid rows. A repeated extension keeps the later row. */
static void
sanitize_assoc(FinderPrefs *p)
{
    int i, j, n;

    if (p->assoc_count < 0) {
        p->assoc_count = 0;
    }
    if (p->assoc_count > APP_ASSOC_MAX) {
        p->assoc_count = APP_ASSOC_MAX;
    }
    n = 0;
    for (i = 0; i < p->assoc_count; i++) {
        upper_text(p->assoc_ext[i]);
        upper_text(p->assoc_app[i]);
        if (!assoc_ext_ok(p->assoc_ext[i]) || !assoc_id_ok(p->assoc_app[i])) {
            continue;
        }
        for (j = 0; j < n; j++) {
            if (strcmp(p->assoc_ext[j], p->assoc_ext[i]) == 0) {
                memcpy(p->assoc_app[j], p->assoc_app[i], APP_ID_N);
                break;
            }
        }
        if (j < n) {
            continue;
        }
        if (i != n) {
            memcpy(p->assoc_ext[n], p->assoc_ext[i], APP_EXT_N);
            memcpy(p->assoc_app[n], p->assoc_app[i], APP_ID_N);
        }
        n++;
    }
    p->assoc_count = n;
    for (i = n; i < APP_ASSOC_MAX; i++) {
        p->assoc_ext[i][0] = '\0';
        p->assoc_app[i][0] = '\0';
    }
}

/* Read numbered pins independently so records can appear in any order. */
static int
read_pin(FinderPrefs *prefs, const char *key, const char *value)
{
    char *end;
    long i;

    if (key_eq(key, "app_pin_count")) {
        i = strtol(value, &end, 10);
        if (end != value && *end == '\0' && i >= 0 && i <= APP_PIN_MAX) {
            prefs->app_pin_count = (int)i;
        }
        return 1;
    }
    if (strncmp(key, "app_pin", 7) != 0) return 0;
    i = strtol(key + 7, &end, 10);
    if (end != key + 7 && *end == '\0' && i >= 0 && i < APP_PIN_MAX
        && strlen(value) < APP_ID_N && strpbrk(value, "/\\:=,") == NULL) {
        strcpy(prefs->app_pins[i], value);
    }
    return 1;
}

static void
copy_field(char *dst, int n, const char *start, const char *end)
{
    while (start < end && (*start == ' ' || *start == '\t')) {
        start++;
    }
    while (end > start && (end[-1] == ' ' || end[-1] == '\t')) {
        end--;
    }
    if (n <= 0) {
        return;
    }
    if (end <= start || (int)(end - start) >= n) {
        dst[0] = '\0';
        return;
    }
    memcpy(dst, start, (size_t)(end - start));
    dst[end - start] = '\0';
}

/* assocN=EXT,BUNDLE.APP. The count key is required, as it is for pins. */
static int
read_assoc(FinderPrefs *prefs, const char *key, const char *value)
{
    char *end;
    const char *comma;
    long i;

    if (key_eq(key, "assoc_count")) {
        i = strtol(value, &end, 10);
        if (end != value && *end == '\0' && i >= 0 && i <= APP_ASSOC_MAX) {
            prefs->assoc_count = (int)i;
        }
        return 1;
    }
    if (strncmp(key, "assoc", 5) != 0 || key[5] < '0' || key[5] > '9') {
        return 0;
    }
    i = strtol(key + 5, &end, 10);
    if (end == key + 5 || *end != '\0' || i < 0 || i >= APP_ASSOC_MAX) {
        return 1;
    }
    comma = strchr(value, ',');
    if (comma == NULL) {
        return 1;
    }
    copy_field(prefs->assoc_ext[i], APP_EXT_N, value, comma);
    copy_field(prefs->assoc_app[i], APP_ID_N, comma + 1, comma + 1 + strlen(comma + 1));
    return 1;
}

static void
reset_file_flags(void)
{
    g_first_help_seen = 0;
    g_wrap_in_file = 0;
    g_soundbg_in_file = 0;
    g_levels_in_file = 0;
}

static int
read_prefs(FILE *fp, FinderPrefs *p)
{
    char line[96], *key, *val;
    int result;

    while ((result = ini_read_line(fp, line, sizeof(line))) != 0) {
        if (result == -ENAMETOOLONG || result == -EINVAL) continue;
        if (result < 0) return -result;

        rtrim(line);
        key = skip_space(line);
        if (!key[0] || key[0] == ';' || key[0] == '#') continue;
        val = ini_value(key);
        if (val == NULL) continue;
        val = skip_space(val);
        rtrim(key);
        if (!read_pin(p, key, val) && !read_assoc(p, key, val)) {
            apply_key(p, key, val);
        }
    }
    return 0;
}

void
prefs_load(void)
{
    FILE *fp;
    char host[PLAT_PATH_N], backup[PLAT_PATH_N];
    FinderPrefs p;
    int error;

    reset_file_flags();
    prefs_defaults(&g_prefs);
    p = g_prefs;
    error = ini_host("FINDER.INI", host, sizeof(host));
    if (!error) {
        error = ini_host("FINDER.BAK", backup, sizeof(backup));
    }
    if (!error) {
        error = ini_open(host, backup, 0, &fp);
    }
    if (!error) {
        error = read_prefs(fp, &p);
        if (fclose(fp) != 0 && !error) {
            error = errno ? errno : EIO;
        }
        if (!error) {
            prefs_sanitize(&p);
            g_prefs = p;
            plat_log("DOS Finder: loaded %s (%dx%d, %d-bit)", host, p.width, p.height,
                     p.bpp);
        } else {
            reset_file_flags();
        }
    }
    if (error && error != ENOENT) {
        plat_log("DOS Finder: cannot load settings: %s", strerror(error));
    }
    editor_migrate_wrap();
    sound_migrate_soundbg();
    audio_levels_migrate();
}

static int
write_prefs(IniWriter *writer, void *context)
{
    const FinderPrefs *p;
    char key[24], value[APP_EXT_N + APP_ID_N];
    int i;

    p = context;
    ini_write_line(writer, "; DOS Finder settings");
    ini_write_int(writer, "firsthelp", g_first_help_seen);
    ini_write_int(writer, "width", p->width);
    ini_write_int(writer, "height", p->height);
    ini_write_int(writer, "bpp", p->bpp);
    ini_write_int(writer, "keydelay", p->keydelay);
    ini_write_int(writer, "keyrate", p->keyrate);
    ini_write_int(writer, "blink", p->blink);
    ini_write_int(writer, "menublink", p->menublink);
    ini_write_int(writer, "showhidden", p->showhidden);
    ini_write_int(writer, "showcomments", p->showcomments);
    ini_write_int(writer, "folderview", p->folderview);
    ini_write_int(writer, "mouse", p->mouse);
    ini_write_int(writer, "swapbuttons", p->swapbuttons);
    ini_write_int(writer, "dblclick", p->dblclick_ms);
    ini_write_int(writer, "color", p->color);
    ini_write_int(writer, "pattern", p->pattern);
    ini_write_int(writer, "saver", p->saver);
    ini_write_int(writer, "savermin", p->savermin);
    ini_write_int(writer, "saverstyle", p->saverstyle);
    ini_write_int(writer, "hour12", p->hour12);
    ini_write_int(writer, "dateformat", p->dateformat);
    ini_write_int(writer, "seconds", p->seconds);
    ini_write_key_value(writer, "timezone", plat_timezone_id(p->timezone));
    if (g_wrap_legacy) {
        ini_write_int(writer, "wrap", p->wrap);
    }
    ini_write_int(writer, "livedrag", p->livedrag);
    ini_write_int(writer, "livescroll", p->livescroll);
    if (g_soundbg_legacy) {
        ini_write_int(writer, "soundbg", p->soundbg);
    }
    if (g_levels_legacy) {
        ini_write_int(writer, "mutemaster", p->mutemaster);
        ini_write_int(writer, "mutepcm", p->mutepcm);
        ini_write_int(writer, "mutemidi", p->mutemidi);
        ini_write_int(writer, "mutecd", p->mutecd);
        ini_write_int(writer, "volmaster", p->volmaster);
        ini_write_int(writer, "volpcm", p->volpcm);
        ini_write_int(writer, "volmidi", p->volmidi);
        ini_write_int(writer, "volcd", p->volcd);
    }

    ini_write_int(writer, "wheel", p->wheel);
    ini_write_int(writer, "dark", p->dark);
    ini_write_int(writer, "menutitle", p->menutitle);
    ini_write_int(writer, "app_pin_count", p->app_pin_count);
    for (i = 0; i < p->app_pin_count; i++) {
        snprintf(key, sizeof(key), "app_pin%d", i);
        ini_write_key_value(writer, key, p->app_pins[i]);
    }
    ini_write_int(writer, "assoc_count", p->assoc_count);
    for (i = 0; i < p->assoc_count; i++) {
        snprintf(key, sizeof(key), "assoc%d", i);
        snprintf(value, sizeof(value), "%s,%s", p->assoc_ext[i], p->assoc_app[i]);
        ini_write_key_value(writer, key, value);
    }
    return 0;
}

int
prefs_save(void)
{
    char host[PLAT_PATH_N], backup[PLAT_PATH_N];
    int error;

    prefs_sanitize(&g_prefs);
    error = ini_host("FINDER.INI", host, sizeof(host));
    if (!error) {
        error = ini_host("FINDER.BAK", backup, sizeof(backup));
    }
    if (!error) {
        error = ini_save(host, backup, 0, write_prefs, &g_prefs);
    }
    if (error) {
        errno = error;
        return -1;
    }
    if (!g_wrap_legacy) {
        g_wrap_in_file = 0;
    }
    if (!g_soundbg_legacy) {
        g_soundbg_in_file = 0;
    }
    if (!g_levels_legacy) {
        g_levels_in_file = 0;
    }
    return 0;
}

void
prefs_set_wrap_legacy(int keep)
{
    g_wrap_legacy = keep ? 1 : 0;
}

int
prefs_wrap_in_file(void)
{
    return g_wrap_in_file;
}

void
prefs_set_soundbg_legacy(int keep)
{
    g_soundbg_legacy = keep ? 1 : 0;
}

int
prefs_soundbg_in_file(void)
{
    return g_soundbg_in_file;
}

void
prefs_set_levels_legacy(int keep)
{
    g_levels_legacy = keep ? 1 : 0;
}

int
prefs_levels_in_file(void)
{
    return g_levels_in_file;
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
    ui_set_swap_buttons(g_prefs.swapbuttons);
    ui_set_dblclick_ms(g_prefs.dblclick_ms);
    patterns_set_desktop(g_prefs.color, g_prefs.pattern);
    ui_datetime_set(g_prefs.hour12, g_prefs.dateformat);
    ui_clock_set_seconds(g_prefs.seconds);
    ui_set_live_drag(g_prefs.livedrag);
    ui_set_live_scroll(g_prefs.livescroll);
    ui_set_wheel(g_prefs.wheel);
    ui_set_dark(g_prefs.dark);
}
