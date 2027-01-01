#include "res/resources.h"
#include <mgrxcolr.h>
#include <mgrxkeys.h>
#include "fileui/fileui.h"
#include "shell/window.h"
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>

/* Exercise page geometry and focus order without starting graphics. */
int ui_close_window(int idx);

static int catalog_rows;
static char catalog_id[8][13];
static char catalog_name[8][64];

/* Include the Settings sources to inspect private layout and interaction state. */
#include "../src/apps/settings/settings.c"
#include "../src/apps/settings/general.c"
#include "../src/apps/settings/applications.c"
#include "../src/apps/settings/screen.c"
#include "../src/apps/settings/mouse.c"
#include "../src/apps/settings/keyboard.c"
#include "../src/apps/settings/datetime.c"
#include "../src/apps/settings/network.c"
#include "ui/input_backend.h"

static int
raw_settings_event(UiWindow *w, const GrEvent *raw)
{
    UiInputEvent event = ui_input_from_event(raw);

    return settings_event(w, &event);
}

static void
raw_settings_key(UiWindow *w, const GrEvent *raw)
{
    UiInputEvent event = ui_input_from_event(raw);

    settings_key(w, &event);
}

static int
raw_settings_capture_key(UiWindow *w, const GrEvent *raw)
{
    UiInputEvent event = ui_input_from_event(raw);

    return settings_capture_key(w, &event);
}

int __wrap_app_catalog_read(FinderAppEntry *entries, int capacity);

int
__wrap_app_catalog_read(FinderAppEntry *entries, int capacity)
{
    int i, n;

    n = catalog_rows;
    if (n > capacity) {
        n = capacity;
    }
    if (n > 8) {
        n = 8;
    }
    if (n < 0) {
        n = 0;
    }
    for (i = 0; i < n; i++) {
        snprintf(entries[i].id, sizeof(entries[i].id), "%s", catalog_id[i]);
        snprintf(entries[i].name, sizeof(entries[i].name), "%s", catalog_name[i]);
    }
    return n;
}

static int catalog_opens;
static int choose_result = -1;
static int choose_count = -1;
static char choose_title[64];
static int edit_ext_calls;
static char edit_ext[16];

void
app_open_catalog(void)
{
    catalog_opens++;
}

void
ui_alert(const char *msg)
{
    (void)msg;
}
int
ui_confirm4(const char *msg, const char *a, const char *b, const char *c, const char *d)
{
    (void)msg;
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    return 1;
}

#include "platform/plat_clip.h"
#include "saver/dvd.h"
#include "saver/saver.h"
#include "shell/first_use.h"
#include "apps/help/window.h"
#include "apps/sound/audioset.h"
#include "apps/sound/soundset.h"

static int clip_hidden;

int
ui_clip_hits(int x1, int y1, int x2, int y2)
{
    (void)x1;
    (void)y1;
    (void)x2;
    (void)y2;
    return !clip_hidden;
}

static UiState test_ui;
static long test_now;
static int invalidations;
static int full_invalidations, damage_x, damage_y, damage_w, damage_h;
static const UiWindow *damage_owner;
static int preview_seconds, preview_drag, preview_scroll;
static char test_root[] = "/tmp/finder-settings-XXXXXX";
GrFont GrFont_PC8x8;
GrFont GrFont_PC6x8;
static struct _GR_driverInfo test_driver;
static struct _GR_videoMode test_mode;
static struct _GR_colorInfo test_colors = {.black = 0, .white = 15};
const struct _GR_driverInfo *const GrDriverInfo = &test_driver;
const struct _GR_colorInfo *const GrColorInfo = &test_colors;
static int settings_errors;
static int test_bpp = 32;
static int offer_24_bpp;
static int clear_view_choice, clear_view_scope, clear_view_calls, clear_view_error;

int
ui_confirm3(const char *message, const char *left, const char *mid, const char *right)
{
    assert(strstr(message, "FTP") && strstr(message, "floppies")
           && strstr(message, "CDs"));
    assert(!strcmp(left, "All") && !strcmp(mid, "Cancel")
           && !strcmp(right, "Remote / Media"));
    return clear_view_choice;
}

int
app_clear_folder_views(int remote_removable_only)
{
    clear_view_calls++;
    clear_view_scope = remote_removable_only;
    return clear_view_error;
}
static int wait_cursor_depth;
static int network_reads;
static const char *network_text[9 + NETWORK_DNS_MAX];
static int network_text_count;
static int network_group_bottom;
static int network_group_right;
static int network_button_y;
static int network_icon_right;

static int first_help_calls, first_help_result, first_help_topic;
int
help_show(int topic, int section)
{
    assert(section == -1);
    first_help_calls++;
    first_help_topic = topic;
    return first_help_result;
}

int
finder_screen_bpp(void)
{
    return test_bpp;
}
int
finder_bpp_label(int bpp)
{
    return bpp;
}
int
finder_modes_scan(void)
{
    return 1;
}
int
finder_mode_count(void)
{
    return 1;
}
void
finder_mode_size(int row, int *w, int *h)
{
    assert(row == 0);
    *w = 640;
    *h = 480;
}
int
ui_dblclick_ms(void)
{
    return 500;
}
int
app_set_video(int width, int height, int bpp)
{
    assert(offer_24_bpp && width == 640 && height == 480 && bpp == 24);
    test_bpp = bpp;
    return 1;
}
void
ui_error(const char *text)
{
    (void)text;
    settings_errors++;
}
void
GrMouseSetSpeed(int a, int b)
{
    (void)a;
    (void)b;
}
void
ui_menu_set_blink(int count)
{
    (void)count;
}
void
ui_choice_blink(void (*paint)(int inverted, void *ctx), void *ctx)
{
    (void)paint;
    (void)ctx;
}
void
ui_set_dblclick_ms(int ms)
{
    (void)ms;
}
static int applied_swap_buttons;

void
ui_set_swap_buttons(int on)
{
    applied_swap_buttons = on;
}

void
patterns_set_desktop(int color, int pattern)
{
    (void)color;
    (void)pattern;
}
void
patterns_rebind(void)
{
}
GrColor
GrAllocColor(int r, int g, int b)
{
    return ((GrColor)r << 16) | ((GrColor)g << 8) | (GrColor)b;
}
void
ui_invalidate_window(const UiWindow *w)
{
    if (w && w->in_use) {
        ui_invalidate(w->x, w->y, w->w + UI_SHADOW, w->h + UI_SHADOW);
    }
}
void
ui_cursor_update(int x, int y)
{
    (void)x;
    (void)y;
}
void
ui_cursor_begin_wait(void)
{
    wait_cursor_depth++;
    network_reads++;
}
void
ui_cursor_end_wait(void)
{
    assert(wait_cursor_depth == 1);
    wait_cursor_depth--;
}
GrColor(GrBlack)(void)
{
    return 0;
}
GrColor(GrWhite)(void)
{
    return 15;
}
void
ui_draw_button(int x, int y, int w, int h, const char *label, int pressed,
               int is_default)
{
    (void)x;
    (void)w;
    (void)h;
    (void)pressed;
    (void)is_default;
    assert(strcmp(label, "Refresh") == 0);
    network_button_y = y;
}
void
ui_draw_group(int x, int y, int w, int h, const char *title)
{
    assert(strcmp(title, "Network") == 0);
    network_group_bottom = y + h;
    network_group_right = x + w;
}
void
ui_icon_blit(int x, int y, const UiIcon *icon, int invert)
{
    assert(icon && strcmp(icon->name, "network") == 0 && icon->px && !invert);
    assert(y + ICON_SIZE < network_group_bottom);
    network_icon_right = x + ICON_SIZE;
}
void
ui_text_font(GrFont *font, int x, int y, const char *text, GrColor fg, GrColor bg)
{
    int cell;

    (void)fg;
    (void)bg;
    cell = font == &GrFont_PC6x8 ? 6 : 8;
    assert(x > network_icon_right
           && x + (int)strlen(text) * cell < network_group_right);
    assert(y + 8 < network_group_bottom);
    assert(network_text_count < (int)(sizeof(network_text) / sizeof(network_text[0])));
    network_text[network_text_count++] = text;
}

void
ui_text_face(UiFontFace face, int x, int y, const char *text, UiColor fg, UiColor bg)
{
    ui_text_font(face == UI_FONT_PC6X8 ? &GrFont_PC6x8 : &GrFont_PC8x8, x, y, text, fg,
                 bg);
}

UiState *
ui_get(void)
{
    return &test_ui;
}
int
ui_close_window(int idx)
{
    UiWindow *w;

    if (idx < 0 || idx >= UI_MAX_WINDOWS) {
        return 0;
    }
    w = &test_ui.windows[idx];
    if (!w->in_use) {
        return 0;
    }
    /* Fabricated windows leave close_query unset. The real one
     * stores settings_close there, and that cleanup must still run. */
    if (w->close_query != NULL) {
        if (!w->close_query(w)) {
            return 0;
        }
    } else if (!settings_close(w)) {
        return 0;
    }
    ui_window_destroy(idx);
    return 1;
}
long
GrMsecTime(void)
{
    return test_now;
}
long
ui_now_ms(void)
{
    return test_now;
}
void
ui_mark_dirty(void)
{
    invalidations++;
    full_invalidations++;
}
int
assoc_edit_overrides(FinderPrefs *draft)
{
    (void)draft;
    return 0;
}
int
assoc_extension_rows(const FinderPrefs *draft, char exts[][APP_EXT_N],
                     char labels[][ASSOC_LABEL_N], int cap)
{
    (void)draft;
    (void)exts;
    (void)labels;
    (void)cap;
    return 0;
}
int
assoc_edit_extension(FinderPrefs *draft, const char *ext)
{
    (void)draft;
    edit_ext_calls++;
    snprintf(edit_ext, sizeof(edit_ext), "%s", ext ? ext : "");
    return 0;
}
int
assoc_choose(AssocChoose *choice)
{
    choose_count = choice->count;
    snprintf(choose_title, sizeof(choose_title), "%s",
             choice->title ? choice->title : "");
    return choose_result;
}
void
app_refresh_folders(void)
{
}
void
ui_invalidate(int x, int y, int w, int h)
{
    invalidations++;
    if (damage_owner) {
        assert(x >= damage_owner->x && y >= damage_owner->y);
        assert(x + w <= damage_owner->x + damage_owner->w + UI_SHADOW);
        assert(y + h <= damage_owner->y + damage_owner->h + UI_SHADOW);
    }
    damage_x = x;
    damage_y = y;
    damage_w = w;
    damage_h = h;
}
void
ui_drop_shadow(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}

void
ui_clip_push(int x, int y, int x2, int y2)
{
    (void)x;
    (void)y;
    (void)x2;
    (void)y2;
}

void
ui_clip_pop(void)
{
}

void
GrBox(int x, int y, int x2, int y2, GrColor color)
{
    (void)x;
    (void)y;
    (void)x2;
    (void)y2;
    (void)color;
}

void
GrPlot(int x, int y, GrColor color)
{
    GrBox(x, y, x, y, color);
}

void
GrLine(int x, int y, int x2, int y2, GrColor color)
{
    GrBox(x, y, x2, y2, color);
}

void
ui_line(int x, int y, int x2, int y2, GrColor color)
{
    GrLine(x, y, x2, y2, color);
}

void
ui_rect(int x, int y, int x2, int y2, GrColor color)
{
    GrBox(x, y, x2, y2, color);
}

void
ui_fill_rect(int x, int y, int x2, int y2, GrColor color)
{
    GrBox(x, y, x2, y2, color);
}

void
ui_fill_black(int x, int y, int x2, int y2)
{
    GrBox(x, y, x2, y2, GrBlack());
}

void
ui_fill_white(int x, int y, int x2, int y2)
{
    GrBox(x, y, x2, y2, GrWhite());
}

int
ui_text_height(void)
{
    return 14;
}

static int popup_text_rows;

void
ui_text(int x, int y, const char *text, GrColor fg, GrColor bg)
{
    (void)x;
    (void)y;
    (void)text;
    (void)fg;
    (void)bg;
    popup_text_rows++;
}

int
ui_check_glyph_w(void)
{
    return 10;
}

int
ui_check_glyph_h(void)
{
    return 10;
}

void
ui_draw_check_glyph(int x, int y, int inverted)
{
    (void)x;
    (void)y;
    (void)inverted;
}

int
ui_text_width(const char *s)
{
    return (int)strlen(s) * 8;
}
int
ui_screen_width(void)
{
    return test_mode.width;
}
int
ui_screen_height(void)
{
    return test_mode.height;
}
int
ui_text_measure(UiFontFace face, const char *s, int len)
{
    (void)s;
    return len * (face == UI_FONT_PC6X8 ? 6 : 8);
}
int
ui_in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}
int
plat_install_dir(char *out, int n)
{
    snprintf(out, (size_t)n, "C:/");
    return 0;
}
int
plat_host_path(const char *path, char *out, int n)
{
    const char *rel;
    char *slash;
    int len;

    /* Keep the directories under the drive letter. Editor and Sound
     * settings are both named SETTINGS.INI. */
    if (path == NULL || path[0] == '\0') {
        snprintf(out, (size_t)n, "%s/FINDER.INI", test_root);
        return 0;
    }
    rel = path;
    if (((rel[0] >= 'A' && rel[0] <= 'Z') || (rel[0] >= 'a' && rel[0] <= 'z'))
        && rel[1] == ':') {
        rel += 2;
    }
    while (*rel == '/' || *rel == '\\') {
        rel++;
    }
    if (rel[0] == '\0') {
        snprintf(out, (size_t)n, "%s/FINDER.INI", test_root);
        return 0;
    }
    len = snprintf(out, (size_t)n, "%s/%s", test_root, rel);
    if (len < 0 || len >= n) {
        return -1;
    }
    slash = out;
    while (*slash != '\0') {
        if (*slash == '\\') {
            *slash = '/';
        }
        slash++;
    }
    return 0;
}
#include "fs/fs.h"
static int fail_mkdir;
int
fs_mkdir(const char *dir, const char *name)
{
    char logical[PLAT_PATH_N], host[PLAT_PATH_N];

    if (fail_mkdir) {
        return EACCES;
    }
    if (fs_join(logical, (int)sizeof(logical), dir, name) != 0) {
        return ENAMETOOLONG;
    }
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return EINVAL;
    }
    if (mkdir(host, 0755) != 0 && errno != EEXIST) {
        return errno ? errno : EIO;
    }
    return 0;
}
static int field_lfn = 1;
int
plat_name_limits(const char *dir, int *component, int *path)
{
    (void)dir;
    *component = field_lfn ? 255 : 12;
    *path = 260;
    return field_lfn;
}
void
plat_beep(void)
{
}
static char clipboard[UI_FIELD_N];
static int clipboard_n;
int
plat_clip_get(char *out, int n)
{
    if (n > clipboard_n) {
        n = clipboard_n;
    }
    memcpy(out, clipboard, (size_t)n);
    return n;
}
int
plat_clip_put(const char *text, int n)
{
    assert(n >= 0 && n <= (int)sizeof(clipboard));
    memcpy(clipboard, text, (size_t)n);
    clipboard_n = n;
    return n;
}

void
ui_clock_set_seconds(int on)
{
    preview_seconds = on;
}
void
ui_set_live_drag(int on)
{
    preview_drag = on;
}
void
ui_set_live_scroll(int on)
{
    preview_scroll = on;
}
int
ui_live_scroll(void)
{
    return preview_scroll;
}
int
finder_mode_has(int w, int h, int bpp)
{
    return w == 640 && h == 480 && (bpp == 32 || (offer_24_bpp && bpp == 24));
}
int
finder_mode_depth_count(int w, int h)
{
    return w == 640 && h == 480 ? 1 + offer_24_bpp : 0;
}
int
finder_mode_depth_at(int w, int h, int index)
{
    if (index < 0 || index >= finder_mode_depth_count(w, h)) {
        return 0;
    }
    return index < offer_24_bpp ? 24 : 32;
}

static int
press(long key, long time)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = key;
    ev.time = time;
    return ui_keyboard_accept(&ev);
}

static void remove_logical(const char *logical);

static void
test_preferences(void)
{
    FinderPrefs p;
    int count;
    FILE *fp;
    char path[PLAT_PATH_N];

    assert(mkdtemp(test_root) != NULL);
    prefs_load();
    prefs_get(&p);
    assert(p.keydelay == 250 && p.keyrate == 20 && p.blink == 500);
    assert(p.menublink == 3);
    assert(p.saver == 0 && p.savermin == 15);
    assert(p.wheel == 1);
    assert(p.volmaster == 31 && p.volpcm == 31 && p.volmidi == 31 && p.volcd == 31);
    assert(!p.mutemaster && !p.mutepcm && !p.mutemidi && !p.mutecd);
    plat_host_path("", path, sizeof(path));
    {
        char backup[PLAT_PATH_N];
        int i;

        assert(plat_host_path("C:/FINDER.BAK", backup, sizeof(backup)) == 0);
        fp = fopen(backup, "wb");
        assert(fp != NULL);
        fputs("mouse=3\r\n", fp);
        for (i = 0; i < 95; i++) {
            fputc('x', fp);
        }
        fputs("mouse=7\r\n", fp);
        assert(fclose(fp) == 0);
        prefs_load();
        prefs_get(&p);
        assert(p.mouse == 3);
        assert(prefs_save() == 0 && access(backup, F_OK) != 0);
        prefs_load();
        prefs_get(&p);
        assert(p.mouse == 3);
    }
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("mouse=6\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.mouse == 6 && p.keydelay == 250 && p.keyrate == 20 && p.blink == 500);
    assert(p.menublink == 3); /* Missing INI key. */
    assert(p.showhidden == 0);
    assert(p.showcomments == 0);
    assert(p.soundbg == 0);
    assert(p.menutitle == 0 && !prefs_menu_title_enabled());
    assert(p.volmaster == 31 && p.volpcm == 31 && p.volmidi == 31 && p.volcd == 31);
    assert(!p.mutemaster && !p.mutepcm && !p.mutemidi && !p.mutecd);
    assert(p.wheel == 1); /* Missing wheel key stays on. */
    assert(p.hour12 == 0 && p.dateformat == 0);
    assert(p.saver == 0 && p.savermin == 15);
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("saver=1\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.saver == 1 && p.savermin == 15 && p.saverstyle == PREFS_SAVER_BLANK);
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("savermin=8\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.saver == 0 && p.savermin == 8);
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("saver=1\nsavermin=-9\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.saver == 1 && p.savermin == 1);
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("saver=0\nsavermin=90\nsaverstyle=99\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.saver == 0 && p.savermin == 60 && p.saverstyle == PREFS_SAVER_BLANK);
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("saver=1\nsaverstyle=2\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.saver == 1 && p.savermin == 15 && p.saverstyle == PREFS_SAVER_DVD);
    p.saver = 7;
    p.savermin = -1;
    prefs_sanitize(&p);
    assert(p.saver == 1 && p.savermin == 1);
    p.savermin = 99;
    prefs_sanitize(&p);
    assert(p.savermin == 60);
    p.menublink = -1;
    prefs_sanitize(&p);
    assert(p.menublink == 0);
    p.menublink = 99;
    prefs_sanitize(&p);
    assert(p.menublink == 3);
    audio_levels_reset();
    remove_logical("C:/APPDATA/AUDIO.INI");
    remove_logical("C:/APPDATA/AUDIO.BAK");
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs(
        "volmaster=-1\nvolpcm=99\nvolmidi=16\nvolcd=0\nmutemaster=1\nmutepcm=-9\nmutemidi=0\nmutecd=99\n",
        fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.volmaster == 0 && p.volpcm == 31 && p.volmidi == 16 && p.volcd == 0);
    assert(p.mutemaster == 1 && p.mutepcm == 1 && p.mutemidi == 0 && p.mutecd == 1);
    p.mutemaster = -1;
    p.mutepcm = 0;
    p.mutemidi = 40;
    p.mutecd = 0;
    p.volmaster = INT_MAX;
    p.volpcm = INT_MIN;
    p.volmidi = -4;
    p.volcd = 50;
    prefs_sanitize(&p);
    assert(p.volmaster == 31 && p.volpcm == 0 && p.volmidi == 0 && p.volcd == 31);
    assert(p.mutemaster == 1 && p.mutepcm == 0 && p.mutemidi == 1 && p.mutecd == 0);
    p.volmaster = 7;
    p.volpcm = 18;
    p.volmidi = 0;
    p.volcd = 31;
    p.saver = 1;
    p.savermin = 60;
    p.menublink = 2;
    p.soundbg = 4;
    prefs_sanitize(&p);
    assert(p.soundbg == 1);
    p.soundbg = 0;
    prefs_sanitize(&p);
    assert(p.soundbg == 0);
    p.wheel = 5;
    prefs_sanitize(&p);
    assert(p.wheel == 1);
    p.wheel = 0;
    prefs_sanitize(&p);
    assert(p.wheel == 0);
    p.wheel = -1;
    prefs_sanitize(&p);
    assert(p.wheel == 1);
    p.showhidden = 1;
    p.showcomments = 4;
    p.soundbg = 1;
    p.menutitle = 1;
    p.keydelay = 690;
    p.keyrate = 18;
    p.blink = 275;
    prefs_sanitize(&p);
    assert(p.keydelay == 750 && p.keyrate == 20 && p.blink == 300);
    assert(p.showcomments == 1);
    p.keydelay = INT_MIN;
    p.keyrate = INT_MAX;
    p.blink = INT_MIN;
    prefs_sanitize(&p);
    assert(p.keydelay == 0 && p.keyrate == 30 && p.blink == 0);
    p.keydelay = 1000;
    p.keyrate = 6;
    p.blink = 800;
    prefs_set(&p);
    assert(sound_soundbg_commit(1) == 0);
    assert(audio_levels_commit() == 0);
    assert(prefs_save() == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.keydelay == 1000 && p.keyrate == 6 && p.blink == 800);
    assert(p.menublink == 2);
    assert(p.showhidden && prefs_show_hidden());
    assert(p.showcomments == 1 && prefs_show_comments());
    assert(p.soundbg == 1);
    assert(p.menutitle == 1 && prefs_menu_title_enabled());
    assert(p.volmaster == 7 && p.volpcm == 18 && p.volmidi == 0 && p.volcd == 31);
    assert(p.mutemaster == 1 && p.mutepcm == 0 && p.mutemidi == 1 && p.mutecd == 0);
    assert(p.saver == 1 && p.savermin == 60);
    p.keydelay = 125;
    p.keyrate = 60;
    prefs_set(&p);
    assert(prefs_save() == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.keydelay == 250 && p.keyrate == 30);
    p.keydelay = 0;
    p.keyrate = 0;
    prefs_set(&p);
    assert(prefs_save() == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.keydelay == 0 && p.keyrate == 0);
    for (count = 0; count <= 3; count++) {
        p.menublink = count;
        prefs_set(&p);
        assert(prefs_save() == 0);
        prefs_load();
        prefs_get(&p);
        assert(p.menublink == count);
    }
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("wheel=0\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.wheel == 0);
    assert(p.dark == 0);
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("wheel=5\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.wheel == 1);
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("wheel=-4\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.wheel == 1);
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("dark=2\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.dark == 1);
    p.dark = 1;
    prefs_set(&p);
    assert(prefs_save() == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.dark == 1);
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("dark=0\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.dark == 0);
    assert(unlink(path) == 0);
}

static void
test_first_use(void)
{
    FinderPrefs before, after, defaults;
    FILE *fp;
    char path[PLAT_PATH_N], log_path[PLAT_PATH_N], logs[4096];
    size_t bytes;
    int calls, i;

    plat_log_open("FIRSTUSE.LOG");
    plat_host_path("C:/FIRSTUSE.LOG", log_path, sizeof(log_path));
    plat_host_path("", path, sizeof(path));
    prefs_load();
    assert(!prefs_first_help_seen());
    first_help_calls = 0;
    first_help_result = 3;
    memset(&test_ui, 0, sizeof(test_ui));
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        test_ui.windows[i].in_use = 1;
    }
    first_use_show();
    assert(first_help_calls == 0 && !prefs_first_help_seen());
    memset(&test_ui, 0, sizeof(test_ui));
    first_use_show();
    assert(first_help_calls == 1 && first_help_topic == HELP_FIRST_USE);
    assert(prefs_first_help_seen());
    prefs_load();
    assert(prefs_first_help_seen());
    first_use_show();
    assert(first_help_calls == 1);

    /* Existing settings without the marker get the guide once too.
     * A failed window open must not mark it as shown or rewrite the INI. */
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("mouse=6\nwidth=800\nheight=600\nbpp=8\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    assert(!prefs_first_help_seen());
    prefs_get(&before);
    first_help_result = -1;
    first_use_show();
    assert(first_help_calls == 2 && !prefs_first_help_seen());
    prefs_load();
    assert(!prefs_first_help_seen());
    prefs_get(&after);
    assert(memcmp(&before, &after, sizeof(before)) == 0);
    first_help_result = 4;
    first_use_show();
    prefs_load();
    prefs_get(&after);
    assert(first_help_calls == 3 && prefs_first_help_seen());
    assert(memcmp(&before, &after, sizeof(before)) == 0);

    /* Settings defaults, Cancel, and future saves cannot roll back
     * this startup metadata, because it is not in the settings draft. */
    prefs_defaults(&defaults);
    prefs_set(&defaults);
    assert(prefs_first_help_seen() && prefs_save() == 0);
    prefs_load();
    first_use_show();
    assert(prefs_first_help_seen() && first_help_calls == 3);
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("firsthelp=0\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    assert(!prefs_first_help_seen());
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("FIRSTHELP=1\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    assert(prefs_first_help_seen());
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("firsthelp=invalid\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    assert(!prefs_first_help_seen());
    assert(unlink(path) == 0);

    /* Saving can fail on read-only/unwritable installations. Do not
     * reopen within this process; a later load can retry the guide. */
    assert(mkdir(path, 0700) == 0);
    prefs_load();
    calls = first_help_calls;
    first_use_show();
    assert(prefs_first_help_seen() && first_help_calls == calls + 1);
    first_use_show();
    assert(first_help_calls == calls + 1);
    assert(rmdir(path) == 0);
    prefs_load();
    assert(!prefs_first_help_seen());
    plat_log_close();
    fp = fopen(log_path, "r");
    assert(fp != NULL);
    bytes = fread(logs, 1, sizeof(logs) - 1, fp);
    assert(!ferror(fp) && feof(fp));
    assert(fclose(fp) == 0);
    logs[bytes] = '\0';
    assert(strstr(logs, "first use help: window=-1, no free window slot") != NULL);
    assert(strstr(logs, "first use help: window=-1, not marked as shown") != NULL);
    assert(strstr(logs, "window=3 save FINDER.INI=0 error=0") != NULL);
    assert(strstr(logs, "save FINDER.INI=-1 error=") != NULL);
    assert(strstr(logs, "save FINDER.INI=-1 error=0") == NULL);
    assert(unlink(log_path) == 0);
}

static void
test_remember(void)
{
    UiWindow *w;
    FinderPrefs p;
    SetLay L;
    char host[PLAT_PATH_N], contents[1024];
    FILE *fp;
    size_t n;
    GrEvent ev;

    test_driver.curmode = &test_mode;
    test_mode.width = 640;
    test_mode.height = 480;
    prefs_defaults(&p);
    p.bpp = 32;
    prefs_set(&p);
    session_load();
    assert(!session_enabled());
    memset(&test_ui, 0, sizeof(test_ui));
    test_ui.active_win = 0;
    w = &test_ui.windows[0];
    w->in_use = 1;
    w->kind = UI_WK_DIALOG;
    w->w = UI_SETTINGS_W;
    w->h = UI_SETTINGS_H;
    load_draft_from_live();
    assert(!settings_remember);
    g_focus = HIT_FOLDERVIEW;
    focus_move(1);
    assert(g_focus == HIT_CLEAR_VIEWS);
    focus_move(1);
    assert(g_focus == HIT_REMEMBER);
    focus_activate(w);
    assert(settings_remember && !session_enabled());
    assert(settings_close(w));
    assert(!settings_remember && !session_enabled());
    load_draft_from_live();
    g_focus = HIT_REMEMBER;
    focus_activate(w);
    g_focus = HIT_APPLY;
    focus_activate(w);
    assert(settings_remember && session_enabled() && settings_errors == 0);
    session_load();
    assert(session_enabled());
    g_focus = HIT_REMEMBER;
    reveal_focus(w);
    settings_layout(w, &L);
    on_press(w, L.drag_x + 3, L.remember_y + 4, 100, 0);
    on_release(w, L.drag_x + 3, L.remember_y + 4);
    assert(!settings_remember && session_enabled());
    g_focus = HIT_CANCEL;
    focus_activate(w);
    assert(settings_remember && session_enabled() && !w->in_use);
    w->in_use = 1;
    load_draft_from_live();
    settings_remember = 0;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Escape;
    raw_settings_event(w, &ev);
    assert(settings_remember && session_enabled() && !w->in_use);
    w->in_use = 1;
    load_draft_from_live();
    g_focus = HIT_REMEMBER;
    focus_activate(w);
    g_focus = HIT_OK;
    focus_activate(w);
    assert(!session_enabled() && !w->in_use);
    session_load();
    assert(!session_enabled());
    plat_host_path("C:/FINDER.INI", host, sizeof(host));
    fp = fopen(host, "r");
    assert(fp);
    n = fread(contents, 1, sizeof(contents) - 1, fp);
    contents[n] = '\0';
    fclose(fp);
    assert(strstr(contents, "remember") == NULL);
    assert(unlink(host) == 0);
    plat_host_path("C:/FINDER.WIN", host, sizeof(host));
    assert(unlink(host) == 0);
}

static void
test_folder_view_settings(void)
{
    UiWindow *w;
    SetLay L;
    FinderPrefs prefs;
    char host[PLAT_PATH_N];
    int errors, idx;

    prefs_defaults(&prefs);
    prefs.bpp = 32;
    prefs_set(&prefs);
    memset(&test_ui, 0, sizeof(test_ui));
    w = &test_ui.windows[0];
    w->in_use = 1;
    w->kind = UI_WK_DIALOG;
    w->w = UI_SETTINGS_W;
    w->h = UI_SETTINGS_H;
    load_draft_from_live();
    settings_layout(w, &L);
    on_press(w, L.pop_x + 3, L.folderview_y + 3, 100, 0);
    on_release(w, L.pop_x + 3, L.folderview_y + 3);
    assert(g_focus == HIT_FOLDERVIEW && settings_popup == POP_FOLDERVIEW);
    assert(pop_count() == PREFS_FOLDER_VIEW_N
           && pop_selected() == PREFS_FOLDER_VIEW_ICON);
    pop_key(w, GrKey_End);
    pop_key(w, GrKey_Return);
    assert(settings_popup == POP_NONE
           && settings_draft.folderview == PREFS_FOLDER_VIEW_DATE);
    prefs_get(&prefs);
    assert(prefs.folderview == PREFS_FOLDER_VIEW_ICON);
    assert(commit_draft());
    prefs_load();
    prefs_get(&prefs);
    assert(prefs.folderview == PREFS_FOLDER_VIEW_DATE);
    g_focus = HIT_FOLDERVIEW;
    focus_activate(w);
    pop_key(w, GrKey_Home);
    pop_key(w, GrKey_Return);
    assert(settings_draft.folderview == PREFS_FOLDER_VIEW_ICON);

    clear_view_choice = 3;
    assert(hit_test(w, L.drag_x + 3, L.clear_views_y + 3, &idx) == HIT_NONE);
    on_press(w, L.clear_views_x + 3, L.clear_views_y + 3, 200, 0);
    on_release(w, L.clear_views_x + 3, L.clear_views_y + 3);
    assert(g_focus == HIT_CLEAR_VIEWS && clear_view_calls == 0);
    clear_view_choice = 2;
    focus_activate(w);
    assert(clear_view_calls == 1 && clear_view_scope == 1);
    clear_view_choice = 1;
    focus_activate(w);
    assert(clear_view_calls == 2 && clear_view_scope == 0);
    errors = settings_errors;
    clear_view_error = EACCES;
    focus_activate(w);
    assert(settings_errors == errors + 1);
    settings_errors = errors;
    clear_view_error = 0;
    assert(settings_close(w));
    load_draft_from_live();
    assert(settings_draft.folderview == PREFS_FOLDER_VIEW_DATE);
    assert(plat_host_path("C:/FINDER.INI", host, sizeof(host)) == 0);
    assert(unlink(host) == 0);
}

static void
test_scrolling(void)
{
    UiWindow *w;
    SetLay L, after;
    GrEvent ev;
    int idx, value, maxs, thumb, bar_y;

    memset(&test_ui, 0, sizeof(test_ui));
    test_ui.active_win = 0;
    w = &test_ui.windows[0];
    w->kind = UI_WK_DIALOG;
    w->in_use = 1;
    w->w = UI_SETTINGS_W;
    w->h = UI_SETTINGS_H;
    load_draft_from_live();
    settings_layout(w, &L);
    maxs = page_height() - L.vh;
    assert(maxs > 0 && L.menu_y > L.separator_y);
    /* Hidden components never receive clicks through the fixed footer. */
    scroll_to(w, L.menu_y - L.separator_y - 4);
    settings_layout(w, &after);
    assert(after.menu_y > L.separator_y && after.menu_y < L.footer_y);
    assert(hit_test(w, after.key_x + 3, after.menu_y + 1, &idx) == HIT_NONE);
    scroll_to(w, 0);
    test_now = 1000;
    on_press(w, L.bar_x + 4, L.vy + L.vh - 4, 1000, 0);
    assert(settings_hit == HIT_BAR && g_scroll[g_page] == 16);
    test_now = 1249;
    app_settings_tick();
    assert(g_scroll[g_page] == 16);
    test_now = 1250;
    app_settings_tick();
    assert(g_scroll[g_page] == 32);
    on_move(w, L.gx, L.vy);
    test_now = 1300;
    app_settings_tick();
    assert(g_scroll[g_page] == 32);
    on_move(w, L.bar_x + 4, L.vy + L.vh - 4);
    app_settings_tick();
    assert(g_scroll[g_page] == 48);
    on_release(w, L.bar_x + 4, L.vy + L.vh - 4);
    assert(settings_hit == HIT_NONE);
    /* Live and deferred thumb drags follow Show contents while scrolling. */
    scroll_to(w, 0);
    thumb = ui_thumb_len(L.vh - 2 * UI_ARROW, L.vh, page_height());
    bar_y = L.vy + UI_ARROW + thumb / 2;
    preview_scroll = 1;
    on_press(w, L.bar_x + 4, bar_y, 2000, 0);
    assert(g_scroll_part == 3);
    on_move(w, L.bar_x + 4, L.vy + L.vh + 200);
    assert(g_scroll[g_page] == maxs);
    on_release(w, L.bar_x + 4, L.vy + L.vh + 200);
    scroll_to(w, 0);
    preview_scroll = 0;
    on_press(w, L.bar_x + 4, bar_y, 2000, 0);
    on_move(w, L.bar_x + 4, L.vy + L.vh + 200);
    assert(g_scroll[g_page] == 0 && g_scroll_pending == maxs);
    on_release(w, L.bar_x + 4, L.vy + L.vh + 200);
    assert(g_scroll[g_page] == maxs);
    settings_layout(w, &after);
    assert(after.footer_y == L.footer_y && after.icon_y == L.icon_y);
    assert(after.separator_y == L.separator_y && after.remember_y < L.separator_y);
    /* Page keys scroll without undoing the movement to reveal old focus. */
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_PageUp;
    raw_settings_event(w, &ev);
    assert(g_scroll[g_page] == 0);
    ev.p1 = GrKey_PageDown;
    raw_settings_event(w, &ev);
    assert(g_scroll[g_page] == maxs);
    scroll_to(w, 0);
    g_focus = HIT_REMEMBER;
    ev.p1 = GrKey_Tab;
    raw_settings_event(w, &ev);
    assert(g_focus == HIT_MENUBLINK && g_scroll[g_page] > 0);
    settings_layout(w, &after);
    assert(after.menu_y >= L.vy && after.menu_y + 20 < L.vy + L.vh);
    assert(hit_test(w, after.key_x + 5, after.menu_y + 5, &idx) == HIT_MENUBLINK);
    ev.p1 = GrKey_Tab;
    raw_settings_event(w, &ev);
    assert(g_focus == HIT_DEFAULTS);
    g_page = PAGE_APPLICATIONS;
    g_scroll[g_page] = 0;
    g_focus = HIT_PIN_LIST;
    scroll_to(w, 0);
    settings_layout(w, &after);
    assert(hit_test(w, after.pin_x + 4, after.pin_y + 4, &idx) == HIT_PIN_LIST);
    ev.p1 = GrKey_Tab;
    raw_settings_event(w, &ev);
    assert(g_focus == HIT_PIN_UP);
    raw_settings_event(w, &ev);
    assert(g_focus == HIT_PIN_DOWN);
    raw_settings_event(w, &ev);
    assert(g_focus == HIT_PIN_ADD);
    raw_settings_event(w, &ev);
    assert(g_focus == HIT_PIN_REMOVE);
    raw_settings_event(w, &ev);
    assert(g_focus == HIT_OPEN_APPS);
    settings_layout(w, &after);
    assert(hit_test(w, after.open_x + 4, after.open_y + 3, &idx) == HIT_OPEN_APPS);
    assert(ui_text_width(SET_OPEN_APPS_LBL) + 16 <= SET_OPEN_APPS_W);
    assert(after.open_x + SET_OPEN_APPS_W + UI_DEFAULT_RING <= after.gx + after.gw + 1);
    assert(after.open_x - UI_DEFAULT_RING >= after.gx - 2);
    assert(after.up_x + UI_BTN_H == after.gx + after.gw - SET_IN);
    catalog_opens = 0;
    focus_activate(w);
    assert(catalog_opens == 1);
    raw_settings_event(w, &ev);
    assert(g_focus == HIT_ASSOC);
    settings_layout(w, &after);
    assert(hit_test(w, after.assoc_x + 4, after.assoc_y + SET_ASSOC_LIST_DY + 4, &idx)
           == HIT_ASSOC);
    raw_settings_event(w, &ev);
    assert(g_focus == HIT_DEFAULTS);
    g_page = PAGE_GENERAL;
    scroll_to(w, 0);
    assert(settings_wheel(w, L.gx + 4, L.vy + 4, 0, 1) == 1);
    assert(g_scroll[g_page] == 48);
    value = g_scroll[g_page];
    assert(settings_wheel(w, L.icon_x, L.vy + 4, 0, 1) == 1);
    assert(g_scroll[g_page] == value && g_page_scroll > 0);
    /* The window event no longer scrolls, so one notch is one step. */
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_B5_PRESSED;
    ev.p2 = L.gx + 4;
    ev.p3 = L.vy + 4;
    raw_settings_event(w, &ev);
    assert(g_scroll[g_page] == value);
    /* Each page retains its own offset, and the keyboard field yields page keys. */
    g_page = PAGE_KEYBOARD;
    g_focus = HIT_KEYTEST;
    ev.type = GREV_KEY;
    ev.p1 = GrKey_PageDown;
    assert(!raw_settings_capture_key(w, &ev));
    raw_settings_event(w, &ev);
    g_page = PAGE_GENERAL;
    assert(g_scroll[g_page] == value);
    memset(g_scroll, 0, sizeof(g_scroll));
    settings_hit = HIT_NONE;
    test_ui.tracking = UI_TRACK_NONE;
    ui_keyboard_preview(NULL, NULL, 0, 0, 0);
    test_now = 0;
}

static void
test_repeat_and_blink(void)
{
    UiWindow *owner;
    UiTextField field;

    memset(&test_ui, 0, sizeof(test_ui));
    test_ui.active_win = 0;
    test_ui.menu_open = -1;
    owner = &test_ui.windows[0];
    owner->in_use = 1;
    memset(&field, 0, sizeof(field));
    field.focused = 1;
    test_now = 0;
    ui_keyboard_set(500, 10, 500);
    assert(press('a', 0));
    assert(!press('a', 250));
    assert(!press('a', 499));
    assert(press('a', 500));
    assert(!press('a', 550));
    assert(press('a', 600));
    assert(press('b', 610));
    assert(press('b', 1200)); /* A quiet gap starts a fresh press. */
    ui_keyboard_preview(owner, &field, 250, 30, 200);
    assert(press('x', 2000));
    assert(!press('x', 2200));
    assert(press('x', 2250));
    assert(!press('x', 2283));
    assert(press('x', 2284));
    test_ui.active_win = -1;
    assert(press('y', 3000));
    assert(!press('y', 3250)); /* Other windows retain saved timing. */
    test_ui.active_win = 0;
    ui_keyboard_activity();
    ui_keyboard_begin_region(0, 0, 640, 480);
    assert(ui_caret_visible(&field, 100, 120, 13));
    assert(ui_keyboard_wake_ms(60000) == 200);
    /* A visible fragment elsewhere in the window must not register a
     * covered caret, even when the overall damage contains that caret. */
    clip_hidden = 1;
    ui_keyboard_begin_region(0, 0, 640, 480);
    assert(ui_caret_visible(&field, 100, 120, 13));
    assert(ui_keyboard_wake_ms(60000) == 60000);
    clip_hidden = 0;
    assert(ui_caret_visible(&field, 100, 120, 13));
    assert(ui_keyboard_wake_ms(60000) == 200);
    test_now = 200;
    invalidations = full_invalidations = 0;
    /* Drawing another part of the same window must not consume the blink. */
    ui_keyboard_begin_region(200, 120, 20, 20);
    assert(!ui_caret_visible(&field, 100, 120, 13));
    ui_keyboard_tick();
    assert(invalidations == 1 && full_invalidations == 0);
    assert(damage_x == 100 && damage_y == 120);
    assert(damage_w == 1 && damage_h == 13);
    /* A clip through the caret retains its full height for the next blink. */
    ui_keyboard_begin_region(100, 125, 1, 2);
    invalidations = 0;
    assert(!ui_caret_visible(&field, 100, 120, 13));
    assert(invalidations == 1 && full_invalidations == 0);
    assert(damage_x == 100 && damage_y == 120);
    assert(damage_w == 1 && damage_h == 13);
    test_now = 400;
    invalidations = 0;
    ui_keyboard_tick();
    assert(invalidations == 1 && full_invalidations == 0);
    assert(damage_x == 100 && damage_y == 120);
    assert(damage_w == 1 && damage_h == 13);
    assert(ui_caret_visible(&field, 100, 120, 13));
    test_now = 500;
    assert(!ui_caret_visible(NULL, 100, 120, 13)); /* Editor uses saved blink. */
    ui_keyboard_preview(owner, &field, 250, 30, 0);
    assert(ui_caret_visible(&field, 100, 120, 13));
    assert(ui_keyboard_wake_ms(60000) == 60000);
    ui_keyboard_preview(NULL, NULL, 0, 0, 0);
    ui_keyboard_set(250, 20, 500);
    assert(press('z', 5000));
    assert(!press('z', 5100));
    assert(!press('z', 5200));
    assert(!press('z', 5249));
    assert(press('z', 5250));
    assert(!press('z', 5299));
    assert(press('z', 5300));
    assert(press('z', 5600)); /* Quiet gap starts another press. */
    ui_keyboard_set(0, 20, 500);
    assert(press('z', 6000));
    assert(!press('z', 6001));
    assert(!press('z', 6049));
    assert(press('z', 6050)); /* Delay Off still respects the chosen rate. */
    ui_keyboard_set(250, 0, 500);
    assert(press('z', 7000));
    assert(!press('z', 7100));
    assert(!press('z', 7249));
    assert(press('z', 7250));
    assert(press('z', 7251)); /* Rate Off still respects the chosen delay. */
    assert(press('z', 7252));
    ui_keyboard_set(0, 0, 500);
    assert(press('z', 8000));
    assert(press('z', 8001));
    assert(press('z', 8002));
    assert(press('x', 8003));
    /* Editor carets use the same narrow damage and saved blink period. */
    ui_keyboard_begin_region(0, 0, 640, 480);
    assert(ui_caret_visible(NULL, 250, 200, 7));
    invalidations = 0;
    test_now += 500;
    ui_keyboard_tick();
    assert(invalidations == 1 && full_invalidations == 0);
    assert(damage_x == 250 && damage_y == 200);
    assert(damage_w == 1 && damage_h == 7);
    /* Repaint the caret with a selection: no further blink wakes or damage. */
    ui_keyboard_begin_region(250, 200, 1, 7);
    invalidations = 0;
    test_now += 500;
    ui_keyboard_tick();
    assert(invalidations == 0);
    ui_keyboard_preview(NULL, NULL, 0, 0, 0);
    assert(ui_keyboard_wake_ms(60000) == 60000);
}

static void
test_settings_popup_alignment(void)
{
    static const struct {
        int page, control, popup;
        const char *label;
    } rows[] = {{PAGE_GENERAL, HIT_FOLDERVIEW, POP_FOLDERVIEW, "Default view"},
                {PAGE_SCREEN, HIT_RES, POP_RES, "Resolution"},
                {PAGE_SCREEN, HIT_BPP, POP_BPP, "Colors"},
                {PAGE_DATETIME, HIT_TIMEFORMAT, POP_TIMEFORMAT, "Time format"},
                {PAGE_DATETIME, HIT_DATEFORMAT, POP_DATEFORMAT, "Date format"}};
    UiWindow w = {0};
    SetLay L;
    UiBox box;
    int i, idx, row_y;

    w.w = UI_SETTINGS_W;
    w.h = UI_SETTINGS_H;
    prefs_defaults(&settings_draft);
    memset(g_scroll, 0, sizeof(g_scroll));
    for (i = 0; i < (int)(sizeof(rows) / sizeof(rows[0])); i++) {
        g_page = rows[i].page;
        settings_layout(&w, &L);
        row_y = pop_anchor_y(&L, rows[i].popup);
        assert(L.pop_x + SET_POP_W == L.gx + L.gw - SET_IN);
        assert(L.pop_x - (L.gx + SET_IN + ui_text_width(rows[i].label)) >= SET_IN);
        assert(hit_test(&w, L.pop_x - 1, row_y + 3, &idx) != rows[i].control);
        assert(hit_test(&w, L.pop_x + SET_POP_W - 1, row_y + 3, &idx)
               == rows[i].control);
        settings_popup = rows[i].popup;
        assert(pop_rect(&w, &box) > 0);
        assert(box.x == L.pop_x && box.y == row_y && box.w == SET_POP_W);
    }
    settings_popup = POP_NONE;
}

static void
test_24_bpp(void)
{
    UiWindow *w;
    FinderPrefs p;
    GrEvent ev = {0};
    char path[PLAT_PATH_N];
    int errors;

    memset(&test_ui, 0, sizeof(test_ui));
    w = &test_ui.windows[0];
    w->in_use = 1;
    w->kind = UI_WK_DIALOG;
    w->w = UI_SETTINGS_W;
    w->h = UI_SETTINGS_H;
    prefs_defaults(&p);
    p.bpp = 32;
    prefs_set(&p);
    load_draft_from_live();
    g_page = PAGE_SCREEN;
    g_focus = HIT_BPP;
    focus_activate(w);
    assert(pop_count() == 1 && !strcmp(pop_label(0), "32-bit"));
    pop_close(w);

    offer_24_bpp = 1;
    focus_activate(w);
    assert(pop_count() == 2 && !strcmp(pop_label(0), "24-bit")
           && !strcmp(pop_label(1), "32-bit"));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Down;
    raw_settings_event(w, &ev);
    ev.p1 = GrKey_Return;
    raw_settings_event(w, &ev);
    assert(settings_popup == POP_NONE && !strcmp(bpp_caption(), "24-bit"));
    g_focus = HIT_APPLY;
    focus_activate(w);
    assert(test_bpp == 24);
    prefs_load();
    prefs_get(&p);
    assert(p.width == 640 && p.height == 480 && p.bpp == 24);
    load_draft_from_live();
    assert(!strcmp(bpp_caption(), "24-bit"));

    settings_draft.width = 800;
    settings_draft.height = 600;
    errors = settings_errors;
    assert(!commit_draft());
    assert(settings_errors == errors + 1);
    assert(settings_draft.width == 640 && settings_draft.height == 480);
    prefs_get(&p);
    assert(p.width == 640 && p.height == 480 && p.bpp == 24);
    settings_errors = errors;

    offer_24_bpp = 0;
    test_bpp = 32;
    close_settings(w);
    plat_host_path("", path, sizeof(path));
    assert(unlink(path) == 0);
}

static void
test_app_pins(void)
{
    UiWindow w;
    SetLay L;
    GrEvent ev;
    FinderPrefs saved, live;
    int idx, i, guard, ay;

    memset(&w, 0, sizeof(w));
    w.kind = UI_WK_DIALOG;
    w.w = UI_SETTINGS_W;
    w.h = UI_SETTINGS_H;
    g_page = PAGE_APPLICATIONS;
    memset(g_scroll, 0, sizeof(g_scroll));
    memset(&settings_draft, 0, sizeof(settings_draft));
    settings_draft.app_pin_count = 2;
    snprintf(settings_draft.app_pins[0], APP_ID_N, "AAA.APP");
    snprintf(settings_draft.app_pins[1], APP_ID_N, "BBB.APP");
    g_pin_sel = 0;
    g_pin_top = 0;
    g_pin_names_ok = 0;
    g_focus = HIT_PIN_DOWN;
    focus_activate(&w);
    assert(strcmp(settings_draft.app_pins[0], "BBB.APP") == 0);
    assert(strcmp(settings_draft.app_pins[1], "AAA.APP") == 0);
    assert(g_pin_sel == 1);
    g_focus = HIT_PIN_DOWN;
    focus_activate(&w);
    assert(g_pin_sel == 1);
    assert(strcmp(settings_draft.app_pins[0], "BBB.APP") == 0);
    g_focus = HIT_PIN_UP;
    focus_activate(&w);
    assert(strcmp(settings_draft.app_pins[0], "AAA.APP") == 0);
    assert(g_pin_sel == 0);
    g_focus = HIT_PIN_REMOVE;
    focus_activate(&w);
    assert(settings_draft.app_pin_count == 1);
    assert(strcmp(settings_draft.app_pins[0], "BBB.APP") == 0);
    assert(g_pin_sel == 0);

    catalog_rows = 2;
    snprintf(catalog_id[0], sizeof(catalog_id[0]), "BBB.APP");
    snprintf(catalog_name[0], sizeof(catalog_name[0]), "Bee");
    snprintf(catalog_id[1], sizeof(catalog_id[1]), "CCC.APP");
    snprintf(catalog_name[1], sizeof(catalog_name[1]), "Cee");
    choose_result = 0;
    choose_count = -1;
    g_focus = HIT_PIN_ADD;
    focus_activate(&w);
    assert(choose_count == 1);
    assert(strcmp(choose_title, "Add") == 0);
    assert(settings_draft.app_pin_count == 2);
    assert(strcmp(settings_draft.app_pins[1], "CCC.APP") == 0);
    assert(g_pin_sel == 1);

    settings_draft.app_pin_count = APP_PIN_MAX;
    choose_count = -1;
    g_focus = HIT_PIN_ADD;
    focus_activate(&w);
    assert(choose_count == -1);
    assert(settings_draft.app_pin_count == APP_PIN_MAX);
    settings_draft.app_pin_count = 2;

    catalog_rows = 0;
    choose_count = -1;
    g_focus = HIT_PIN_ADD;
    focus_activate(&w);
    assert(choose_count == -1);

    g_focus = HIT_OPEN_APPS;
    catalog_opens = 0;
    focus_activate(&w);
    assert(catalog_opens == 1);

    catalog_rows = 2;
    g_pin_names_ok = 0;
    settings_layout(&w, &L);
    assert(hit_test(&w, L.add_x + 2, L.add_y + 2, &idx) == HIT_PIN_ADD);
    assert(hit_test(&w, L.remove_x + 2, L.add_y + 2, &idx) == HIT_PIN_REMOVE);
    assert(hit_test(&w, L.up_x + 2, L.up_y + 2, &idx) == HIT_PIN_UP);
    assert(hit_test(&w, L.up_x + 2, L.down_y + 2, &idx) == HIT_PIN_DOWN);
    assert(hit_test(&w, L.open_x + 2, L.open_y + 2, &idx) == HIT_OPEN_APPS);
    assert(hit_test(&w, L.pin_x + 4, L.pin_y + 4, &idx) == HIT_PIN_LIST);
    assert(idx == 0);
    assert(hit_test(&w, L.pin_x + L.pin_w - 4, L.pin_y + 4, &idx) == HIT_PIN_LIST);
    assert(idx == -1);

    g_focus = HIT_PIN_LIST;
    g_pin_sel = 0;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Down;
    raw_settings_key(&w, &ev);
    assert(g_pin_sel == 1 && g_focus == HIT_PIN_LIST);
    ev.p1 = GrKey_Return;
    raw_settings_key(&w, &ev);
    assert(settings_draft.app_pin_count == 2 && g_focus == HIT_PIN_LIST);

    g_assoc_ready = 1;
    g_assoc_n = 1;
    g_assoc_sel = 0;
    snprintf(g_assoc_ext[0], APP_EXT_N, "TXT");
    g_focus = HIT_ASSOC;
    edit_ext_calls = 0;
    ev.p1 = GrKey_Return;
    raw_settings_key(&w, &ev);
    assert(edit_ext_calls == 1);
    assert(strcmp(edit_ext, "TXT") == 0);

    /* A scrollbar step must survive the paint clamp. The selection stays. */
    g_page = PAGE_APPLICATIONS;
    g_scroll[g_page] = 0;
    settings_popup = POP_NONE;
    g_list_which = LIST_NONE;
    settings_draft.app_pin_count = 10;
    for (i = 0; i < 10; i++) {
        snprintf(settings_draft.app_pins[i], APP_ID_N, "P%d.APP", i);
    }
    g_pin_sel = 0;
    g_pin_top = 0;
    settings_layout(&w, &L);
    on_press(&w, L.pin_x + L.pin_w - 4, L.pin_y + SET_LIST_H - 4, 5000, 0);
    assert(g_list_which == LIST_PIN && g_pin_top == 1 && g_pin_sel == 0);
    sync_list_tops();
    assert(g_pin_top == 1 && g_pin_sel == 0);
    on_release(&w, L.pin_x + L.pin_w - 4, L.pin_y + SET_LIST_H - 4);
    assert(g_list_which == LIST_NONE);
    g_focus = HIT_PIN_LIST;
    g_pin_top = 4;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Down;
    raw_settings_key(&w, &ev);
    assert(g_pin_sel == 1 && g_pin_top == 1);

    g_assoc_ready = 1;
    g_assoc_n = 12;
    g_assoc_sel = 0;
    g_assoc_top = 0;
    guard = 0;
    for (;;) {
        settings_layout(&w, &L);
        ay = L.assoc_y + SET_ASSOC_LIST_DY + SET_LIST_H - 4;
        if (ay >= L.vy && ay < L.vy + L.vh) {
            break;
        }
        assert(guard < 40);
        guard++;
        if (ay < L.vy) {
            scroll_to(&w, g_scroll[g_page] - 16);
        } else {
            scroll_to(&w, g_scroll[g_page] + 16);
        }
    }
    on_press(&w, L.assoc_x + L.assoc_w - 4, ay, 6000, 0);
    assert(g_list_which == LIST_ASSOC && g_assoc_top == 1 && g_assoc_sel == 0);
    sync_list_tops();
    assert(g_assoc_top == 1 && g_assoc_sel == 0);
    on_release(&w, L.assoc_x + L.assoc_w - 4, ay);
    assert(g_list_which == LIST_NONE);
    g_scroll[g_page] = 0;
    g_assoc_n = 0;
    g_assoc_ready = 0;
    g_assoc_top = 0;
    g_pin_top = 0;
    settings_hit = HIT_NONE;
    test_ui.tracking = UI_TRACK_NONE;

    prefs_get(&saved);
    live = saved;
    live.soundbg = 1;
    prefs_set(&live);
    settings_draft = saved;
    settings_draft.soundbg = 0;
    settings_draft.width = GrScreenX();
    settings_draft.height = GrScreenY();
    settings_draft.bpp = finder_bpp_label(finder_screen_bpp());
    settings_remember = session_enabled();
    g_page = PAGE_GENERAL;
    assert(commit_draft());
    prefs_get(&live);
    assert(live.soundbg == 1);
    prefs_set(&saved);
    prefs_save();

    catalog_rows = 0;
    choose_result = -1;
    g_pin_names_ok = 0;
    g_assoc_ready = 0;
    g_page = PAGE_GENERAL;
}

static void
test_pages(void)
{
    UiWindow w;
    SetLay L;
    FinderPrefs p;
    int page, idx, x, y, i, sx, sy, dx, dy;

    memset(g_scroll, 0, sizeof(g_scroll));
    memset(&w, 0, sizeof(w));
    w.kind = UI_WK_DIALOG;
    w.w = UI_SETTINGS_W;
    w.h = UI_SETTINGS_H;
    w.x = (640 - w.w) / 2;
    w.y = (480 - w.h) / 2;
    settings_layout(&w, &L);
    assert(w.x >= 0 && w.y >= UI_MENUBAR_H);
    assert(w.x + w.w <= 640 && w.y + w.h <= 480);
    assert(w.w == 448 && w.h == 380);
    assert(ICON_SIZE == 32);
    g_page_scroll = 0;
    assert(PAGE_COUNT == 7 && PAGE_APPLICATIONS == PAGE_GENERAL + 1);
    assert(PAGE_NETWORK == PAGE_DATETIME + 1);
    assert(PAGE_COUNT * SET_PAGE_ROW > L.icon_h);
    for (i = 0; i < PAGE_COUNT; i++) {
        g_page = i;
        page_reveal(&w);
        settings_layout(&w, &L);
        assert(page_row_y(&L, i) >= L.icon_y + 1);
        assert(page_row_y(&L, i + 1) <= L.icon_y + L.icon_h - 1);
        assert(hit_test(&w, L.icon_x + 4, page_row_y(&L, i), &idx) == HIT_PAGES);
        assert(idx == i);
    }
    page_scroll_to(&w, 0);
    for (i = 0; i < 16; i++) {
        g_page = PAGE_GENERAL;
        swatch_xy(&L, 0, i, &sx, &sy);
        assert(sx > L.prev_x + SET_PREV);
        assert(sx + SET_SW < L.gx + L.gw);
        assert(hit_test(&w, sx + 2, sy + 2, &idx) == HIT_COLOR);
        assert(idx == i);
    }
    for (i = 0; i < UI_DESK_PATTERNS; i++) {
        swatch_xy(&L, 1, i, &sx, &sy);
        assert(sx > L.prev_x + SET_PREV);
        assert(sx + SET_PW < L.gx + L.gw);
        assert(sy + SET_PH < L.dark_y);
        assert(sy + SET_PH < L.remember_y);
        assert(hit_test(&w, sx + 2, sy + 2, &idx) == HIT_PAT);
        assert(idx == i);
    }
    assert(L.bpp_y > L.res_y + UI_BTN_H);
    assert(L.test_y > L.dbl_y + 20);
    assert(L.ms_x + 8 * 7 < L.gx + L.gw);
    assert(L.prev_y + SET_PREV < L.remember_y);
    btn_rect(&w, 0, &x, &y);
    assert(y == L.footer_y);
    assert(abs((y - L.separator_y - 1) - (L.cy + L.ch - y - UI_BTN_H)) <= 1);
    assert(L.icon_y - L.cy == L.separator_y - (L.icon_y + L.icon_h));
    assert(L.desk_y + 176 < L.files_y);
    assert(L.dark_y == L.py + 160);
    assert(L.dark_y + SET_BOX < L.desk_y + 176);
    assert(L.files_y == L.py + 208);
    assert(L.menu_y == L.py + 352);
    assert(L.files_y + 112 < L.menu_y - 16);
    assert(L.folderview_y + UI_BTN_H + SET_IN <= L.clear_views_y);
    assert(L.clear_views_y + UI_BTN_H < L.remember_y);
    assert(L.remember_y + 16 < L.files_y + 112);
    assert(ui_text_width(SET_CLEAR_VIEWS_LBL) + 16 <= SET_CLEAR_VIEWS_W);
    assert(L.clear_views_x + SET_CLEAR_VIEWS_W == L.pop_x + SET_POP_W);
    assert(L.clear_views_x + SET_CLEAR_VIEWS_W + UI_DEFAULT_RING < L.gx + L.gw);
    assert(L.time_y > L.datetime_y && L.time_y + UI_BTN_H < L.date_y);
    assert(L.date_y + UI_BTN_H < L.sec_y && L.sec_y + 16 < L.zone_y);
    assert(L.zone_y + UI_BTN_H < L.datetime_y + 140);
    assert(L.drag_y + 16 < L.live_y);
    assert(L.live_y + 16 < L.perf_y + SET_PERF_H);
    assert(L.perf_y + SET_PERF_H + 8 == L.py + SET_SCREEN_H);
    assert(L.ms_x + 24 < L.gx + L.gw);
    g_page = PAGE_GENERAL;
    assert(page_height() == SET_GENERAL_H);
    assert(L.menu_y - 16 + 48 <= L.py + page_height());
    g_page = PAGE_APPLICATIONS;
    settings_layout(&w, &L);
    assert(page_height() == SET_APPS_H);
    assert(L.df_y == L.py + SET_APPS_TOP);
    assert(L.pin_y == L.df_y + SET_DF_LIST_DY);
    assert(L.add_x == L.pin_x);
    assert(L.remove_x == L.add_x + SET_ADD_W + 8);
    assert(L.up_x + UI_BTN_H == L.gx + L.gw - SET_IN);
    assert(L.open_x + SET_OPEN_APPS_W == L.gx + L.gw - SET_IN);
    assert(L.open_y == L.df_y + SET_DF_H + SET_OPEN_GAP);
    assert(L.assoc_y == L.open_y + UI_BTN_H + SET_ASSOC_GAP);
    assert(L.assoc_y + SET_ASSOC_H + 16 == L.py + SET_APPS_H);
    assert(L.assoc_w == L.gw - 2 * SET_IN);
    g_page = PAGE_GENERAL;
    settings_layout(&w, &L);
    settings_layout(&w, &L);
    assert(hit_test(&w, L.drag_x + 4, L.dark_y + 4, &idx) == HIT_DARK);
    assert(hit_test(&w, L.drag_x + SET_BOX + 8, L.dark_y + 4, &idx) == HIT_DARK);
    assert(L.drag_x + SET_BOX + 8 + ui_text_width(SET_DARK_LBL) < L.gx + L.gw);
    g_focus = HIT_REMEMBER;
    reveal_focus(&w);
    settings_layout(&w, &L);
    assert(L.remember_y + 20 < L.vy + L.vh);
    assert(hit_test(&w, L.drag_x + 5, L.remember_y + 5, &idx) == HIT_REMEMBER);
    g_focus = HIT_MENUBLINK;
    focus_move(-1);
    assert(g_focus == HIT_REMEMBER);
    focus_move(-1);
    assert(g_focus == HIT_CLEAR_VIEWS);
    focus_move(-1);
    assert(g_focus == HIT_FOLDERVIEW);
    focus_move(-1);
    assert(g_focus == HIT_DARK);
    focus_move(-1);
    assert(g_focus == HIT_PAT);
    g_page = PAGE_DATETIME;
    g_focus = HIT_PAGES;
    focus_move(1);
    assert(g_focus == HIT_TIMEFORMAT);
    focus_move(1);
    assert(g_focus == HIT_DATEFORMAT);
    focus_move(1);
    assert(g_focus == HIT_SECONDS);
    focus_move(1);
    assert(g_focus == HIT_TIMEZONE);
    focus_move(1);
    assert(g_focus == HIT_DEFAULTS);
    focus_move(-1);
    focus_move(-1);
    assert(g_focus == HIT_SECONDS);
    reveal_focus(&w);
    settings_layout(&w, &L);
    assert(hit_test(&w, L.sec_x + 4, L.sec_y + 4, &idx) == HIT_SECONDS);
    g_page = PAGE_GENERAL;
    g_focus = HIT_MENUBLINK;
    reveal_focus(&w);
    settings_layout(&w, &L);
    assert(hit_test(&w, L.key_x + 5, L.menu_y + 5, &idx) == HIT_MENUBLINK);
    key_slider_mouse(&L, HIT_MENUBLINK, L.key_x + 5);
    assert(settings_draft.menublink == 0);
    key_slider_mouse(&L, HIT_MENUBLINK, L.key_x + SET_TRACK_W - 6);
    assert(settings_draft.menublink == 3);
    key_slider(HIT_MENUBLINK, 2);
    assert(settings_draft.menublink == 2);
    key_slider(HIT_MENUBLINK, -1);
    assert(settings_draft.menublink == 0);
    key_slider(HIT_MENUBLINK, 5);
    assert(settings_draft.menublink == 3);
    g_page = PAGE_SCREEN;
    g_focus = HIT_SAVERMIN;
    focus_move(1);
    assert(g_focus == HIT_SAVERSTYLE);
    focus_move(1);
    assert(g_focus == HIT_DRAG);
    focus_move(1);
    assert(g_focus == HIT_SCROLL);
    focus_move(1);
    assert(g_focus == HIT_DEFAULTS);
    prefs_defaults(&p);
    prefs_set(&p);
    settings_draft.soundbg = 1;
    assert(settings_draft.soundbg == 1);
    prefs_get(&p);
    assert(p.soundbg == 0);
    scroll_to(&w, 0);
    settings_layout(&w, &L);
    assert(L.field_y + 24 < y - 8);
    for (page = 0; page < PAGE_COUNT; page++) {
        g_page = page;
        page_reveal(&w);
        settings_layout(&w, &L);
        assert(hit_test(&w, L.icon_x + 4, page_row_y(&L, page) + 10, &idx)
               == HIT_PAGES);
        assert(idx == page);
        assert(hit_test(&w, x + 4, y + 4, &idx) == HIT_OK);
        btn_rect(&w, 3, &dx, &dy);
        assert(dy == y && dx + SET_DEFAULT_W + 2 * UI_DEFAULT_RING < x);
        assert(hit_test(&w, dx + 4, dy + 4, &idx)
               == (page == PAGE_NETWORK ? HIT_NONE : HIT_DEFAULTS));
        assert(hit_test(&w, dx + SET_DEFAULT_W - 1, dy + UI_BTN_H - 1, &idx)
               == (page == PAGE_NETWORK ? HIT_NONE : HIT_DEFAULTS));
        g_focus = HIT_OK;
        focus_move(-1);
        assert(g_focus == (page == PAGE_NETWORK ? HIT_REFRESH : HIT_DEFAULTS));
        focus_move(1);
        assert(g_focus == HIT_OK);
        g_focus = HIT_APPLY;
        focus_move(1);
        assert(g_focus == HIT_PAGES);
        focus_move(1);
        assert(g_focus
               == (page == PAGE_GENERAL        ? HIT_COLOR
                   : page == PAGE_APPLICATIONS ? HIT_PIN_LIST
                   : page == PAGE_SCREEN       ? HIT_RES
                   : page == PAGE_MOUSE        ? HIT_SWAP_BUTTONS
                   : page == PAGE_NETWORK      ? HIT_REFRESH
                   : page == PAGE_DATETIME     ? HIT_TIMEFORMAT
                                               : HIT_DELAY));
        for (i = 0; i < 12 && g_focus != HIT_OK; i++) {
            focus_move(1);
        }
        assert(g_focus == HIT_OK);
        focus_move(1);
        assert(g_focus == HIT_CANCEL);
        focus_move(1);
        assert(g_focus == HIT_APPLY);
        focus_move(-1);
        assert(g_focus == HIT_CANCEL);
    }
    g_page = PAGE_GENERAL;
    assert(hit_test(&w, L.pop_x + 3, L.res_y + 3, &idx) != HIT_RES);
    g_page = PAGE_SCREEN;
    assert(hit_test(&w, L.pop_x + 3, L.res_y + 3, &idx) == HIT_RES);
    g_page = PAGE_MOUSE;
    assert(hit_test(&w, L.test_x + 3, L.test_y + 3, &idx) == HIT_SAMPLE);
    assert(L.test_y + SET_TEST < y - 8);
    g_page = PAGE_KEYBOARD;
    for (i = 0; i < 3; i++) {
        assert(hit_test(&w, L.key_x + 3, key_slider_y(&L, i) + 3, &idx)
               == HIT_DELAY + i);
        assert(key_slider_y(&L, i) + 20 < L.field_y);
    }
    assert(hit_test(&w, L.key_x + 3, L.key_y + 3, &idx) == HIT_DELAY);
    assert(hit_test(&w, L.gx + SET_IN + 3, L.field_y + 3, &idx) == HIT_KEYTEST);
}

static void
test_page_defaults(void)
{
    FinderPrefs before, expected, defaults, saved;
    int page;

    prefs_defaults(&defaults);
    before = defaults;
    before.width = 1024;
    before.height = 768;
    before.bpp = 8;
    before.mouse = 8;
    before.swapbuttons = 1;
    before.dblclick_ms = 900;
    before.color = 1;
    before.pattern = 2;
    before.hour12 = 1;
    before.dateformat = 3;
    before.timezone = plat_timezone_find("+01:00");
    before.seconds = 1;
    before.wrap = 1;
    before.livedrag = 1;
    before.livescroll = 0;
    before.keydelay = 1000;
    before.keyrate = 30;
    before.blink = 0;
    before.menublink = 1;
    before.folderview = PREFS_FOLDER_VIEW_KIND;
    before.soundbg = 1;
    before.app_pin_count = 1;
    memcpy(before.app_pins[0], "ZZZ.APP", 8);
    before.assoc_count = 1;
    memcpy(before.assoc_ext[0], "ZZZ", 4);
    memcpy(before.assoc_app[0], "ZZZ.APP", 8);
    before.wheel = 0;
    before.dark = 1;
    before.saver = 1;
    before.savermin = 2;
    before.saverstyle = PREFS_SAVER_ICONS;
    prefs_set(&before);
    for (page = 0; page < PAGE_COUNT; page++) {
        g_page = page;
        settings_draft = before;
        expected = before;
        preview_seconds = preview_drag = preview_scroll = -1;
        ui_set_wheel(0);
        if (page == PAGE_GENERAL) {
            expected.color = defaults.color;
            expected.pattern = defaults.pattern;
            expected.folderview = defaults.folderview;
            expected.menublink = defaults.menublink;
            expected.dark = defaults.dark;
        } else if (page == PAGE_APPLICATIONS) {
            expected.app_pin_count = defaults.app_pin_count;
            memcpy(expected.app_pins, defaults.app_pins, sizeof(expected.app_pins));
            expected.assoc_count = defaults.assoc_count;
            memcpy(expected.assoc_ext, defaults.assoc_ext, sizeof(expected.assoc_ext));
            memcpy(expected.assoc_app, defaults.assoc_app, sizeof(expected.assoc_app));
        } else if (page == PAGE_DATETIME) {
            expected.hour12 = defaults.hour12;
            expected.dateformat = defaults.dateformat;
            expected.timezone = defaults.timezone;
            expected.seconds = defaults.seconds;
        } else if (page == PAGE_SCREEN) {
            expected.livedrag = defaults.livedrag;
            expected.livescroll = defaults.livescroll;
            expected.width = defaults.width;
            expected.height = defaults.height;
            expected.bpp = 32; /* This test driver supports only 32-bit VGA. */
            expected.saver = 0;
            expected.savermin = 15;
            expected.saverstyle = PREFS_SAVER_BLANK;
        } else if (page == PAGE_MOUSE) {
            expected.mouse = defaults.mouse;
            expected.swapbuttons = defaults.swapbuttons;
            expected.dblclick_ms = defaults.dblclick_ms;
            expected.wheel = defaults.wheel;
            g_sample = 2;
            g_sample_t = 1234;
        } else if (page == PAGE_KEYBOARD) {
            expected.keydelay = defaults.keydelay;
            expected.keyrate = defaults.keyrate;
            expected.blink = defaults.blink;
        }
        defaults_for_page();
        assert(memcmp(&settings_draft, &expected, sizeof(expected)) == 0);
        prefs_get(&saved);
        assert(memcmp(&saved, &before, sizeof(before)) == 0);
        if (page == PAGE_SCREEN) {
            assert(preview_seconds == -1);
            assert(preview_drag == defaults.livedrag);
            assert(preview_scroll == defaults.livescroll);
        } else if (page == PAGE_DATETIME) {
            assert(preview_seconds == defaults.seconds && preview_drag == -1
                   && preview_scroll == -1);
        } else {
            assert(preview_seconds == -1 && preview_drag == -1 && preview_scroll == -1);
        }
        if (page == PAGE_MOUSE) {
            assert(g_sample == 0 && g_sample_t == 0);
            assert(ui_wheel_on() == 1);
        } else {
            assert(ui_wheel_on() == 0);
        }
    }
}

static void
test_keyboard_field_cursor(void)
{
    UiWindow *w;
    SetLay L;
    int page;

    memset(&test_ui, 0, sizeof(test_ui));
    w = &test_ui.windows[0];
    w->w = UI_SETTINGS_W;
    w->h = UI_SETTINGS_H;
    w->kind = UI_WK_DIALOG;
    settings_layout(w, &L);
    settings_popup = POP_NONE;
    settings_hit = HIT_NONE;
    for (page = 0; page < PAGE_COUNT; page++) {
        g_page = page;
        assert(settings_ibeam(w, L.gx + SET_IN + 4, L.field_y + 4)
               == (page == PAGE_KEYBOARD));
    }
    g_page = PAGE_KEYBOARD;
    assert(!settings_ibeam(w, L.gx + SET_IN - 1, L.field_y + 4));
    assert(!settings_ibeam(w, L.gx + L.gw - SET_IN, L.field_y + 4));
    assert(!settings_ibeam(w, L.gx + SET_IN + 4, L.field_y - 1));
    assert(!settings_ibeam(w, L.gx + SET_IN + 4, L.field_y + 24));
    assert(!settings_ibeam(w, L.key_x, L.key_y));
    assert(!settings_ibeam(w, L.gx + SET_IN + 4, L.footer_y + 4));
    settings_popup = POP_RES;
    assert(!settings_ibeam(w, L.gx + SET_IN + 4, L.field_y + 4));
    settings_popup = POP_NONE;
    settings_hit = HIT_KEYTEST;
    test_ui.tracking = UI_TRACK_BTN;
    test_ui.track_win = 0;
    assert(settings_ibeam(w, L.gx, L.field_y + 30));
    settings_hit = HIT_NONE;
    test_ui.tracking = UI_TRACK_NONE;
}

static void
test_keyboard_field_shortcuts(void)
{
    GrEvent ev;
    UiWindow *w;

    memset(&test_ui, 0, sizeof(test_ui));
    test_ui.active_win = 0;
    test_ui.menu_open = -1;
    w = &test_ui.windows[0];
    w->in_use = 1;
    ui_window_set_key_input(w, settings_capture_key);
    g_page = PAGE_KEYBOARD;
    g_focus = HIT_KEYTEST;
    settings_popup = POP_NONE;
    ui_field_set(g_keytext, &g_keyfield, "Repeat test", 0, sizeof(g_keytext));
    g_keyfield.maxlen = 36;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Control_A;
    ev.kbstat = GRKBS_CTRL;
    assert(ui_window_capture_key(&ev));
    assert(g_keyfield.sel_a == 0);
    assert(g_keyfield.sel_b == (int)strlen(g_keytext));
    ev.p1 = 'x';
    ev.kbstat = 0;
    assert(ui_window_capture_key(&ev));
    assert(strcmp(g_keytext, "x") == 0);
    assert(g_keyfield.sel_a == g_keyfield.sel_b);
    ev.p1 = GrKey_Tab;
    assert(!ui_window_capture_key(&ev));
    ev.p1 = GrKey_Escape;
    assert(!ui_window_capture_key(&ev));
    ev.p1 = GrKey_Control_A;
    ev.kbstat = GRKBS_CTRL;
    g_focus = HIT_RATE;
    assert(!ui_window_capture_key(&ev));
    g_focus = HIT_KEYTEST;
    test_ui.menu_open = 0;
    assert(!ui_window_capture_key(&ev));
    test_ui.menu_open = -1;
    test_ui.dialog_open = 1;
    assert(!ui_window_capture_key(&ev));
    test_ui.dialog_open = 0;
    test_ui.active_win = -1;
    assert(!ui_window_capture_key(&ev));
}

static void
test_long_field(void)
{
    UiTextField f = {0};
    UiLongHistory history;
    char text[480];
    int i;

    memset(text, 'x', sizeof(text) - 1);
    text[479] = 0;
    ui_field_set_long(text, &f, text, 0, sizeof(text), &history);
    assert(f.caret == 479);
    ui_field_key(text, &f, 'y', 0);
    assert(strlen(text) == 479);
    ui_field_key(text, &f, GrKey_Left, 1);
    ui_field_key(text, &f, 'z', 0);
    assert(text[478] == 'z');
    ui_field_key(text, &f, GrKey_Control_Z, 0);
    assert(text[478] == 'x' && f.sel_a == 479 && f.sel_b == 478);
    ui_field_key(text, &f, GrKey_Control_Y, 0);
    assert(text[478] == 'z');
    for (i = 0; i < UI_FIELD_HISTORY + 1; i++) {
        ui_field_key(text, &f, GrKey_BackSpace, 0);
        ui_field_key(text, &f, 'a' + i, 0);
    }
    ui_field_key(text, &f, GrKey_Control_Z, 0);
    ui_field_key(text, &f, GrKey_Control_Z, 0);
    assert(text[478] == 'a' + UI_FIELD_HISTORY - 1);
}

static void
test_plain_field(void)
{
    UiTextField f;
    char text[64];
    int i;

    memset(&f, 0, sizeof(f));
    ui_field_set(text, &f, "", 0, 6);
    assert(ui_field_key(text, &f, ' ', 0));
    assert(strcmp(text, " ") == 0); /* Short plain fields accept ordinary text. */
    assert(ui_field_key(text, &f, '/', 0));
    assert(strcmp(text, " /") == 0);
    fileui_field_volume_set(text, &f, "", 0);
    for (i = 0; i < 11; i++) {
        ui_field_key(text, &f, i == 5 ? ' ' : 'A', 0);
    }
    assert(strcmp(text, "AAAAA AAAAA") == 0);
    ui_field_key(text, &f, 'B', 0);
    assert(strlen(text) == 11);
    ui_field_set(text, &f, "", 0, sizeof(text));
    fileui_field_volume_set(text, &f, "", 0);
    ui_field_key(text, &f, '.', 0);
    assert(!text[0]);
    ui_field_set(text, &f, "", 0, sizeof(text));
    f.maxlen = 50;
    for (i = 0; i < 20; i++) {
        assert(ui_field_key(text, &f, 'a', 0));
    }
    assert(strlen(text) == 20);
    assert(ui_field_key(text, &f, ' ', 0));
    assert(strlen(text) == 21);
}

static void
test_field_history_and_word_navigation(void)
{
    UiTextField f, other;
    GrEvent ev;
    char text[UI_FIELD_N], value[16];
    const char *typed;
    int i;

    memset(&f, 0, sizeof(f));
    memset(&other, 0, sizeof(other));
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p2 = GRKEY_KEYCODE;
    ev.kbstat = GRKBS_CTRL;
    ui_field_set(text, &f, "one, two_2 three", 0, sizeof(text));
    ui_field_set(value, &other, "separate", 0, sizeof(value));
    ev.p1 = GrKey_Control_Left;
    assert(ui_field_event(text, &f, &ev) && f.caret == 11);
    ev.p1 = GrKey_Left;
    ev.kbstat |= GRKBS_SHIFT;
    assert(ui_field_event(text, &f, &ev) && f.caret == 5);
    assert(f.sel_a == 11 && f.sel_b == 5);
    ev.p1 = GrKey_Control_X;
    ev.kbstat = GRKBS_CTRL;
    assert(ui_field_event(text, &f, &ev) && strcmp(text, "one, three") == 0);
    assert(clipboard_n == 6 && memcmp(clipboard, "two_2 ", 6) == 0);
    ev.p1 = GrKey_Control_Z;
    assert(ui_field_event(value, &other, &ev) && strcmp(value, "separate") == 0);
    assert(ui_field_event(text, &f, &ev) && strcmp(text, "one, two_2 three") == 0);
    assert(f.sel_a == 11 && f.sel_b == 5);
    ev.kbstat |= GRKBS_SHIFT;
    assert(ui_field_event(text, &f, &ev) && strcmp(text, "one, three") == 0);
    ev.kbstat = GRKBS_CTRL;
    ev.p1 = GrKey_Control_V;
    assert(ui_field_event(text, &f, &ev) && strcmp(text, "one, two_2 three") == 0);
    assert(ui_field_key(text, &f, GrKey_Control_Z, 0)
           && strcmp(text, "one, three") == 0);
    assert(ui_field_key(text, &f, 'x', 0));
    assert(ui_field_key(text, &f, GrKey_Control_Y, 0)
           && strcmp(text, "one, xthree") == 0);
    ev.p1 = GrKey_Right;
    assert(ui_field_event(text, &f, &ev) && f.caret == (int)strlen(text));

    ui_field_set(text, &f, "", 0, sizeof(text));
    for (typed = "abc def"; *typed; typed++) {
        assert(ui_field_key(text, &f, *typed, 0));
    }
    assert(ui_field_key(text, &f, GrKey_Control_Z, 0) && strcmp(text, "abc ") == 0);
    assert(ui_field_key(text, &f, GrKey_Control_Z, 0) && !text[0]);
    assert(ui_field_key(text, &f, GrKey_Control_Y, 0) && strcmp(text, "abc ") == 0);
    assert(ui_field_key(text, &f, GrKey_BackSpace, 0));
    assert(ui_field_key(text, &f, GrKey_BackSpace, 0) && strcmp(text, "ab") == 0);
    assert(ui_field_key(text, &f, GrKey_Control_Z, 0) && strcmp(text, "abc ") == 0);
    assert(ui_field_key(text, &f, GrKey_Home, 0));
    assert(ui_field_key(text, &f, GrKey_Delete, 0));
    assert(ui_field_key(text, &f, GrKey_Delete, 0) && strcmp(text, "c ") == 0);
    assert(ui_field_key(text, &f, GrKey_Control_Z, 0) && strcmp(text, "abc ") == 0);
    assert(f.caret == 0 && f.sel_a == f.sel_b);
    for (i = 0; i < UI_FIELD_HISTORY + 2; i++) {
        assert(ui_field_key(text, &f, GrKey_End, 0));
        assert(ui_field_key(text, &f, 'x', 0));
    }
    for (i = 0; i < UI_FIELD_HISTORY + 1; i++) {
        assert(ui_field_key(text, &f, GrKey_Control_Z, 0));
    }
    assert(strcmp(text, "abc xx") == 0);
    ui_field_set(text, &f, "fresh", 0, sizeof(text));
    assert(ui_field_key(text, &f, GrKey_Control_Z, 0) && strcmp(text, "fresh") == 0);
    assert(f.history[0].text[0] == '\0' && f.undo_count == 0);

    ui_field_set(text, &f, "secret", 1, sizeof(text));
    f.masked = 1;
    assert(ui_field_key(text, &f, GrKey_Control_X, 0) && !text[0]);
    assert(clipboard_n == 6 && memcmp(clipboard, "two_2 ", 6) == 0);
    assert(ui_field_key(text, &f, GrKey_Control_Z, 0) && strcmp(text, "secret") == 0);
    ui_field_clear_history(&f);
    assert(f.undo_count == 0 && f.history[0].text[0] == '\0');
}

static void
test_lfn_field(void)
{
    UiTextField f;
    char text[UI_FIELD_N], longname[UI_FIELD_N];
    int i;

    memset(&f, 0, sizeof(f));
    memset(longname, 'x', 255);
    longname[255] = '\0';
    fileui_field_name_set(text, &f, longname, 0, "C:/");
    assert(strlen(text) == 255 && f.caret == 255 && f.maxlen == 255);
    assert(ui_field_scroll(&f, 165) == 235);
    ui_field_key(text, &f, GrKey_Home, 0);
    assert(ui_field_scroll(&f, 165) == 0);
    ui_field_key(text, &f, GrKey_End, 0);
    assert(ui_field_scroll(&f, 165) == 235);
    ui_field_press(text, &f, 10, 10, 10, 1000, 0);
    assert(f.caret == 235);
    ui_field_drag(text, &f, 90, 10);
    assert(f.caret == 245 && f.sel_a == 235 && f.sel_b == 245);
    fileui_field_name_set(text, &f, "A long filename.txt", 1, "C:/");
    assert(strcmp(text, "A long filename.txt") == 0 && f.sel_b == 19);
    ui_field_key(text, &f, 'b', 0);
    ui_field_key(text, &f, ' ', 0);
    ui_field_key(text, &f, 'c', 0);
    assert(strcmp(text, "b c") == 0);
    ui_field_key(text, &f, '?', 0);
    assert(strcmp(text, "b c") == 0);
    fileui_field_name_set(text, &f, text, 0, "C:/");
    assert(strcmp(text, "b c") == 0); /* Directory switch can reconfigure in place. */
    fileui_field_name_set(text, &f, "", 0, "C:/");
    for (i = 0; i < 256; i++) {
        ui_field_key(text, &f, 'x', 0);
    }
    assert(strlen(text) == 255);
    field_lfn = 0;
    fileui_field_name_set(text, &f, "SHORT.TXT", 0, "C:/");
    assert(f.maxlen == 12 && f.accept != NULL);
    ui_field_key(text, &f, ' ', 0);
    assert(strcmp(text, "SHORT.TXT") == 0);
    field_lfn = 1;

    fileui_field_remote_set(text, &f, "NEWFOLDR", 1);
    assert(f.maxlen == 255 && strcmp(text, "NEWFOLDR") == 0);
    ui_field_key(text, &f, ':', 0);
    assert(strcmp(text, ":") == 0);
    ui_field_key(text, &f, '/', 0);
    assert(strcmp(text, ":") == 0);
    ui_field_key(text, &f, '\\', 0);
    assert(strcmp(text, ":") == 0);
    ui_field_key(text, &f, ' ', 0);
    assert(strcmp(text, ": ") == 0);
    assert(fileui_remote_name_ok("My Folder"));
    assert(fileui_remote_name_ok("probe #.bin"));
    assert(!fileui_remote_name_ok("") && !fileui_remote_name_ok("."));
    assert(!fileui_remote_name_ok("..") && !fileui_remote_name_ok("a/b"));
    assert(!fileui_remote_name_ok("a\\b") && !fileui_remote_name_ok("bad\nname"));
    assert(!fileui_remote_name_ok("bad\x7fname"));
    {
        char too_long[FS_NAME_N + 1];

        memset(too_long, 'n', 255);
        too_long[255] = '\0';
        assert(fileui_remote_name_ok(too_long));
        memset(too_long, 'n', FS_NAME_N);
        too_long[FS_NAME_N] = '\0';
        assert(!fileui_remote_name_ok(too_long));
    }
}

static void
test_saver(void)
{
    FinderSaver s;
    FinderPrefs p;
    unsigned long start;
    int i;

    prefs_defaults(&p);
    saver_init(&s, 0);
    assert(saver_remaining(&s, &p, 900000UL) == -1);
    assert(saver_wake_ms(&s, &p, 900000UL, 905000L) == 905000L);
    assert(saver_step(&s, &p, 900000UL, 0, 0) == 0 && !s.active);
    p.saver = 1;
    saver_init(&s, 0);
    assert(saver_step(&s, &p, 899000UL, 0, 0) == 0 && !s.active);
    assert(saver_remaining(&s, &p, 899000UL) == 1000);
    assert(saver_wake_ms(&s, &p, 899000UL, 905000L) == 900000L);
    assert(saver_step(&s, &p, 900000UL, 0, 0) == 1 && s.active);
    assert(saver_remaining(&s, &p, 900001UL) == -1);
    assert(saver_step(&s, &p, 901000UL, 0, 0) == 0 && s.active);
    assert(saver_step(&s, &p, 901001UL, 1, 0) == -1 && !s.active);
    assert(s.activity == 901001UL);
    /* Input and held interactions restart the full timeout. */
    for (i = 0; i < 2; i++) {
        saver_init(&s, 0);
        assert(saver_step(&s, &p, 900000UL, i == 0, i == 1) == 0);
        assert(saver_step(&s, &p, 1799999UL, 0, 0) == 0);
        assert(saver_step(&s, &p, 1800000UL, 0, 0) == 1);
    }
    p.saver = 0;
    assert(saver_step(&s, &p, 1800001UL, 0, 0) == -1);
    /* The unsigned elapsed comparison survives clock rollover. */
    p.saver = 1;
    start = ULONG_MAX - 450000UL;
    saver_init(&s, start);
    assert(saver_step(&s, &p, start + 899999UL, 0, 0) == 0);
    assert(saver_step(&s, &p, start + 900000UL, 0, 0) == 1);

    p.saverstyle = PREFS_SAVER_ICONS;
    start = ULONG_MAX - 901000UL;
    saver_init(&s, start);
    assert(saver_step(&s, &p, start + 900000UL, 0, 0) == SAVER_START);
    assert(saver_remaining(&s, &p, start + 900000UL) == 2000);
    assert(saver_wake_ms(&s, &p, start + 900000UL, (long)(start + 901000UL))
           == (long)(start + 901000UL));
    assert(saver_wake_ms(&s, &p, start + 900000UL, (long)(start + 905000UL))
           == (long)(start + 902000UL));
    assert(saver_step(&s, &p, start + 901999UL, 0, 0) == SAVER_UNCHANGED);
    assert(saver_remaining(&s, &p, start + 901999UL) == 1);
    assert(saver_step(&s, &p, start + 902000UL, 0, 0) == SAVER_NEXT_ICON);
    assert(saver_remaining(&s, &p, start + 902000UL) == 2000);
    assert(saver_step(&s, &p, start + 904000UL, 1, 0) == SAVER_WAKE);
    assert(!s.active && saver_remaining(&s, &p, start + 904000UL) == 900000);

    p.saverstyle = PREFS_SAVER_DVD;
    start = 1000;
    saver_init(&s, start);
    assert(saver_step(&s, &p, start + 900000UL, 0, 0) == SAVER_START);
    assert(saver_remaining(&s, &p, start + 900000UL) == SAVER_DVD_FRAME_MS);
    assert(saver_wake_ms(&s, &p, start + 900000UL, (long)(start + 905000UL))
           == (long)(start + 900000UL + (unsigned long)SAVER_DVD_FRAME_MS));
    assert(saver_step(&s, &p,
                      start + 900000UL + (unsigned long)SAVER_DVD_FRAME_MS - 1UL, 0, 0)
           == SAVER_UNCHANGED);
    assert(
        saver_step(&s, &p, start + 900000UL + (unsigned long)SAVER_DVD_FRAME_MS, 0, 0)
        == SAVER_FRAME);
    assert(saver_remaining(&s, &p, start + 900000UL + (unsigned long)SAVER_DVD_FRAME_MS)
           == SAVER_DVD_FRAME_MS);
    assert(saver_step(&s, &p, start + 901000UL, 1, 0) == SAVER_WAKE);
}

static void
test_dvd(void)
{
    SaverDvd d;
    unsigned char px[9];
    int i;

    memset(px, 0, sizeof(px));
    px[4] = 1; /* Icon pixel (1, 1). With a 2 px outline its tile cell is (3, 3). */
    assert(!saver_dvd_border_pixel(NULL, 3, 2, 2, 2));
    assert(!saver_dvd_border_pixel(px, 3, 0, 2, 2));
    assert(!saver_dvd_border_pixel(px, 3, 2, -1, 0));
    assert(!saver_dvd_border_pixel(px, 3, 2, 3, 3));
    assert(saver_dvd_border_pixel(px, 3, 2, 2, 3));
    assert(saver_dvd_border_pixel(px, 3, 2, 1, 3));
    assert(!saver_dvd_border_pixel(px, 3, 2, 0, 3));
    assert(saver_dvd_border_pixel(px, 3, 2, 1, 1));
    assert(!saver_dvd_border_pixel(px, 3, 2, 0, 0));
    for (i = 0; i < 9; i++) {
        px[i] = 0;
    }
    assert(!saver_dvd_border_pixel(px, 3, 2, 4, 4));

    saver_dvd_place(&d, 10, 10, 1, 1, 0, 4);
    assert(!saver_dvd_advance(&d, 100, 80, 10, 0));
    assert(d.x == 10 && d.y == 10 && d.icon == 0);
    assert(!saver_dvd_advance(&d, 100, 80, 10, 40)); /* 4 px at 100 px/s. */
    assert(d.x == 14 && d.y == 14 && d.vx == 1 && d.vy == 1 && d.icon == 0);
    assert(!saver_dvd_advance(&d, 100, 80, 10, 10)); /* 1 px, remainder 0. */
    assert(d.x == 15 && d.y == 15 && d.x_rem == 0 && d.y_rem == 0);

    saver_dvd_place(&d, 86, 10, 1, 1, 2, 4);
    assert(saver_dvd_advance(&d, 100, 80, 10, 60)); /* 6 px, hits the right edge. */
    assert(d.x == 88 && d.vx == -1 && d.y == 16 && d.vy == 1 && d.icon == 3);

    saver_dvd_place(&d, 20, 2, 1, -1, 0, 4);
    assert(saver_dvd_advance(&d, 100, 80, 10, 60)); /* Hits the top. */
    assert(d.x == 26 && d.vx == 1 && d.y == 4 && d.vy == 1 && d.icon == 1);

    saver_dvd_place(&d, 2, 66, -1, 1, 1, 4);
    assert(saver_dvd_advance(&d, 100, 80, 10, 60)); /* Left and bottom together. */
    assert(d.x == 4 && d.vx == 1 && d.y == 68 && d.vy == -1 && d.icon == 2);

    saver_dvd_place(&d, 0, 0, 1, 1, 3, 4);
    assert(saver_dvd_advance(&d, 100, 100, 10, 1800)); /* Full round trip, 180 px. */
    assert(d.x == 0 && d.y == 0 && d.vx == 1 && d.vy == 1 && d.icon == 0);

    saver_dvd_place(&d, 28, 28, 0, 0, 5, 1);
    assert(d.vx == 1 && d.vy == 1 && d.icon == 0);
    assert(saver_dvd_advance(&d, 40, 40, 10, 50));
    assert(d.icon == 0 && d.x == 27 && d.vx == -1 && d.y == 27 && d.vy == -1);

    saver_dvd_place(&d, 80, 80, 1, 1, 0, 0);
    assert(saver_dvd_advance(&d, 30, 30, 40, 50));
    assert(d.x == 0 && d.y == 0 && d.icon == 0);

    saver_dvd_place(NULL, 0, 0, 1, 1, 0, 2);
    assert(!saver_dvd_advance(NULL, 100, 80, 10, 40));
}

static void
test_saver_settings(void)
{
    FinderPrefs p;
    UiWindow *w;
    SetLay L;
    GrEvent ev;
    char host[PLAT_PATH_N];
    int idx, px, py;

    test_driver.curmode = &test_mode;
    test_mode.width = 640;
    test_mode.height = 480;
    memset(&test_ui, 0, sizeof(test_ui));
    w = &test_ui.windows[0];
    w->in_use = 1;
    w->kind = UI_WK_DIALOG;
    w->w = UI_SETTINGS_W;
    w->h = UI_SETTINGS_H;
    prefs_defaults(&p);
    p.bpp = 32;
    prefs_set(&p);
    load_draft_from_live();
    g_page = PAGE_SCREEN;
    settings_layout(w, &L);
    assert(L.saver_y > L.screen_y + 96 && L.saver_y + 22 < L.vy + L.vh);
    assert(L.minutes_unit_x + 6 * (int)(sizeof(SET_MIN_UNIT) - 1)
           == L.pop_x + SET_POP_W);
    assert(hit_test(w, L.minutes_x, L.saver_y, &idx) == HIT_SAVERMIN && idx == -1);
    assert(hit_test(w, L.minutes_field_x, L.saver_y, &idx) == HIT_SAVERMIN && idx == 0);
    assert(hit_test(w, L.minutes_plus_x, L.saver_y, &idx) == HIT_SAVERMIN && idx == 1);
    assert(hit_test(w, L.minutes_unit_x, L.saver_y, &idx) == HIT_NONE);
    assert(hit_test(w, L.pop_x, L.saverstyle_y, &idx) == HIT_SAVERSTYLE);
    assert(!settings_ibeam(w, L.minutes_field_x - 1, L.saver_y));
    assert(settings_ibeam(w, L.minutes_field_x, L.saver_y));
    assert(!settings_ibeam(w, L.minutes_plus_x, L.saver_y));
    g_focus = HIT_BPP;
    focus_move(1);
    assert(g_focus == HIT_SAVER);
    focus_activate(w);
    prefs_get(&p);
    assert(!p.saver && settings_draft.saver);
    focus_move(1);
    assert(g_focus == HIT_SAVERMIN);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = '6';
    raw_settings_key(w, &ev);
    ev.p1 = '0';
    raw_settings_key(w, &ev);
    assert(settings_draft.savermin == 60);
    ev.p1 = GrKey_Up;
    raw_settings_key(w, &ev);
    assert(settings_draft.savermin == 60 && g_focus == HIT_SAVERMIN);
    ev.p1 = GrKey_Down;
    raw_settings_key(w, &ev);
    assert(settings_draft.savermin == 59 && g_focus == HIT_SAVERMIN);
    ev.p1 = '1';
    raw_settings_key(w, &ev);
    ev.p1 = '5';
    raw_settings_key(w, &ev);
    assert(strcmp(g_minutes_text, "15") == 0 && settings_draft.savermin == 15);
    ev.p1 = GrKey_BackSpace;
    raw_settings_key(w, &ev);
    assert(strcmp(g_minutes_text, "1") == 0 && settings_draft.savermin == 1);
    ev.p1 = GrKey_Down;
    raw_settings_key(w, &ev);
    assert(settings_draft.savermin == 1 && g_focus == HIT_SAVERMIN);
    ev.p1 = 'x';
    raw_settings_key(w, &ev);
    assert(strcmp(g_minutes_text, "1") == 0);
    ev.p1 = GrKey_Control_A;
    raw_settings_key(w, &ev);
    ev.p1 = '3';
    raw_settings_key(w, &ev);
    ev.p1 = '0';
    raw_settings_key(w, &ev);
    assert(settings_draft.savermin == 30 && strcmp(g_minutes_text, "30") == 0);
    ev.p1 = GrKey_Home;
    raw_settings_key(w, &ev);
    ev.p1 = GrKey_Delete;
    raw_settings_key(w, &ev);
    assert(strcmp(g_minutes_text, "0") == 0 && settings_draft.savermin == 1);
    ev.p1 = GrKey_Return;
    raw_settings_key(w, &ev);
    assert(strcmp(g_minutes_text, "1") == 0);
    on_press(w, L.minutes_plus_x + 2, L.saver_y, 0, 0);
    on_release(w, L.minutes_plus_x + 2, L.saver_y);
    assert(settings_draft.savermin == 2);
    ev.p1 = GrKey_Tab;
    raw_settings_key(w, &ev);
    assert(g_focus == HIT_SAVERSTYLE);
    ev.p1 = GrKey_BackTab;
    raw_settings_key(w, &ev);
    assert(g_focus == HIT_SAVERMIN);
    ev.p1 = GrKey_Tab;
    raw_settings_key(w, &ev);
    ev.p1 = GrKey_Return;
    raw_settings_key(w, &ev);
    assert(settings_popup == POP_SAVERSTYLE && w->pop_open);
    ev.p1 = GrKey_Down;
    raw_settings_key(w, &ev);
    ev.p1 = GrKey_Down;
    raw_settings_key(w, &ev);
    assert(g_pop_hilite == PREFS_SAVER_ICONS);
    ev.p1 = GrKey_Return;
    raw_settings_key(w, &ev);
    assert(settings_popup == POP_NONE && !w->pop_open
           && settings_draft.saverstyle == PREFS_SAVER_ICONS);
    prefs_get(&p);
    assert(p.saverstyle == PREFS_SAVER_BLANK);
    g_focus = HIT_APPLY;
    focus_activate(w);
    prefs_load();
    prefs_get(&p);
    assert(p.saver && p.savermin == 2 && p.saverstyle == PREFS_SAVER_ICONS);
    settings_layout(w, &L);
    on_press(w, L.pop_x + 2, L.saverstyle_y + 2, 0, 0);
    on_release(w, L.pop_x + 2, L.saverstyle_y + 2);
    assert(settings_popup == POP_SAVERSTYLE && w->pop_open);
    px = w->pop_x;
    py = w->pop_y;
    on_press(w, px + 2, py + 2, 0, 0);
    on_release(w, px + 2, py + 2);
    assert(settings_popup == POP_NONE && !w->pop_open
           && settings_draft.saverstyle == PREFS_SAVER_BLANK);
    settings_draft.saver = 0;
    settings_draft.savermin = 60;
    assert(settings_close(w));
    load_draft_from_live();
    assert(settings_draft.saver && settings_draft.savermin == 2);
    assert(settings_draft.saverstyle == PREFS_SAVER_ICONS);
    g_page = PAGE_SCREEN;
    g_focus = HIT_SAVER;
    focus_activate(w);
    ev.p1 = GrKey_Escape;
    raw_settings_event(w, &ev);
    prefs_get(&p);
    assert(p.saver && p.savermin == 2 && !w->in_use);
    w->in_use = 1;
    load_draft_from_live();
    settings_draft.saver = 0;
    g_focus = HIT_CANCEL;
    focus_activate(w);
    prefs_get(&p);
    assert(p.saver && !w->in_use);
    w->in_use = 1;
    load_draft_from_live();
    settings_draft.saver = 0;
    settings_draft.savermin = 10;
    g_page = PAGE_SCREEN;
    g_focus = HIT_SAVERSTYLE;
    ev.p1 = GrKey_Return;
    raw_settings_key(w, &ev);
    assert(settings_popup == POP_SAVERSTYLE && w->pop_open);
    ev.p1 = GrKey_Down;
    raw_settings_key(w, &ev);
    assert(g_pop_hilite == PREFS_SAVER_BLANK);
    ev.p1 = GrKey_Down;
    raw_settings_key(w, &ev);
    assert(g_pop_hilite == PREFS_SAVER_ICONS);
    ev.p1 = GrKey_End;
    raw_settings_key(w, &ev);
    assert(g_pop_hilite == PREFS_SAVER_DVD);
    ev.p1 = GrKey_Return;
    raw_settings_key(w, &ev);
    assert(settings_popup == POP_NONE && !w->pop_open
           && settings_draft.saverstyle == PREFS_SAVER_DVD);
    assert(strcmp(settings_screen_pop_label(POP_SAVERSTYLE, PREFS_SAVER_DVD), "DVD")
           == 0);
    g_focus = HIT_OK;
    focus_activate(w);
    prefs_load();
    prefs_get(&p);
    assert(!p.saver && p.savermin == 10 && p.saverstyle == PREFS_SAVER_DVD);
    assert(!w->in_use && !settings_errors);
    plat_host_path("C:/FINDER.INI", host, sizeof(host));
    assert(unlink(host) == 0);
}

static void
test_mouse_settings(void)
{
    FinderPrefs p;
    UiWindow *w;
    SetLay L;
    GrEvent ev;
    char host[PLAT_PATH_N];
    int idx;

    assert(ui_wheel_dir(-1) == -1);
    assert(ui_wheel_dir(1) == 1);
    assert(ui_wheel_dir(4) == 1);
    assert(ui_wheel_dir(0) == 0);
    assert(ui_wheel_rows(0, 20, 5, ui_wheel_dir(-1), 1) == 0);
    assert(ui_wheel_rows(0, 20, 5, ui_wheel_dir(1), 1) == 3);
    assert(ui_wheel_rows(4, 20, 5, 1, 1) == 7);
    assert(ui_wheel_rows(14, 20, 5, 1, 1) == 15);
    assert(ui_wheel_rows(4, 20, 5, 1, 0) == 4);
    assert(ui_wheel_rows(2, 20, 5, -1, 1) == 0);

    prefs_defaults(&p);
    assert(!p.swapbuttons);
    p.bpp = 32;
    prefs_set(&p);
    prefs_apply();
    ui_set_wheel(1);
    memset(&test_ui, 0, sizeof(test_ui));
    test_ui.active_win = 0;
    test_ui.menu_open = -1;
    w = &test_ui.windows[0];
    w->in_use = 1;
    w->kind = UI_WK_DIALOG;
    w->w = UI_SETTINGS_W;
    w->h = UI_SETTINGS_H;
    load_draft_from_live();
    g_page = PAGE_MOUSE;
    settings_layout(w, &L);
    assert(L.gx + SET_IN + SET_BOX + 8 + ui_text_width(SET_SWAP_BUTTONS_LBL)
           < L.gx + L.gw);
    assert(L.gx + SET_IN + SET_BOX + 8 + ui_text_width(SET_WHEEL_LBL) < L.gx + L.gw);
    assert(L.wheel_y > L.swap_buttons_y + 16);
    assert(L.speed_y - 18 > L.wheel_y + 16);
    assert(L.test_y > L.dbl_y + 20);
    assert(hit_test(w, L.gx + SET_IN + SET_BOX + 9, L.swap_buttons_y + 2, &idx)
           == HIT_SWAP_BUTTONS);
    assert(hit_test(w, L.gx + SET_IN + 2, L.wheel_y + 2, &idx) == HIT_WHEEL);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_PRESSED;
    ev.p2 = L.gx + SET_IN + SET_BOX + 9;
    ev.p3 = L.swap_buttons_y + 2;
    raw_settings_event(w, &ev);
    ev.p1 = GRMOUSE_LB_RELEASED;
    raw_settings_event(w, &ev);
    assert(g_focus == HIT_SWAP_BUTTONS && settings_draft.swapbuttons
           && !applied_swap_buttons);
    focus_move(1);
    assert(g_focus == HIT_WHEEL);
    focus_activate(w);
    assert(settings_draft.wheel == 0 && ui_wheel_on() == 0);
    prefs_get(&p);
    assert(p.wheel == 1);
    assert(settings_close(w));
    assert(ui_wheel_on() == 1 && !applied_swap_buttons);
    load_draft_from_live();
    g_page = PAGE_MOUSE;
    g_focus = HIT_WHEEL;
    focus_activate(w);
    assert(ui_wheel_on() == 0);
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Escape;
    raw_settings_event(w, &ev);
    assert(ui_wheel_on() == 1 && !w->in_use);
    w->in_use = 1;
    load_draft_from_live();
    g_page = PAGE_MOUSE;
    settings_draft.wheel = 0;
    wheel_from_draft();
    assert(ui_wheel_on() == 0);
    g_focus = HIT_CANCEL;
    focus_activate(w);
    assert(ui_wheel_on() == 1 && !w->in_use);
    w->in_use = 1;
    load_draft_from_live();
    g_page = PAGE_MOUSE;
    g_focus = HIT_SWAP_BUTTONS;
    ev.type = GREV_KEY;
    ev.p1 = ' ';
    raw_settings_event(w, &ev);
    assert(settings_draft.swapbuttons && !applied_swap_buttons);
    settings_draft.wheel = 0;
    g_focus = HIT_OK;
    focus_activate(w);
    prefs_load();
    prefs_get(&p);
    assert(p.wheel == 0 && ui_wheel_on() == 0 && !w->in_use);
    assert(p.swapbuttons && applied_swap_buttons);
    p.swapbuttons = 0;
    p.wheel = 1;
    prefs_set(&p);
    prefs_apply();
    assert(prefs_save() == 0);
    plat_host_path("C:/FINDER.INI", host, sizeof(host));
    assert(unlink(host) == 0);
}

static void
test_timezone_conversion(void)
{
    static const struct {
        const char *zone;
        int month, day, hour, minute, offset;
    } cases[] = {
        {"+01:00", 1, 15, 15, 0, 60},    {"+01:00", 3, 29, 2, 0, 60},
        {"+01:00", 7, 15, 0, 30, 60},    {"+01:00", 10, 25, 2, 0, 60},
        {"+02:00", 7, 15, 0, 30, 120},   {"+05:45", 7, 15, 0, 0, 345},
        {"+09:30", 1, 15, 10, 0, 570},   {"+14:00", 1, 1, 0, 0, 840},
        {"-03:30", 12, 31, 23, 0, -210}, {"-12:00", 12, 31, 23, 0, -720},
    };
    struct tm local;
    time_t naive, stamp, before, after;
    PlatTimeZone zone, utc;
    size_t i;

    utc = plat_timezone_find("+00:00");
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        memset(&local, 0, sizeof(local));
        local.tm_year = 126;
        local.tm_mon = cases[i].month - 1;
        local.tm_mday = cases[i].day;
        local.tm_hour = cases[i].hour;
        local.tm_min = cases[i].minute;
        naive = timegm(&local);
        zone = plat_timezone_find(cases[i].zone);
        assert(plat_timezone_to_utc(zone, &local, &stamp) == 0);
        assert(stamp == naive - cases[i].offset * 60L);
    }
    local.tm_mon = 1;
    local.tm_mday = 29;
    assert(plat_timezone_to_utc(utc, &local, &stamp) == -1);
    local.tm_year = 124;
    naive = timegm(&local);
    assert(plat_timezone_to_utc(utc, &local, &stamp) == 0);
    assert(stamp == naive);

    local = (struct tm){.tm_year = 70, .tm_mday = 1};
    assert(plat_timezone_to_utc(plat_timezone_find("+01:00"), &local, &stamp) == -1);
    assert(plat_timezone_to_utc(utc, &local, &stamp) == 0 && stamp == 0);
    before = time(NULL);
    assert(plat_utc_now(plat_timezone_find("+01:00"), &stamp) == 0);
    after = time(NULL);
    assert(stamp >= before && stamp <= after);
}

static void
test_datetime(void)
{
    static const char *dates[] = {"09-11-2026", "09/11/2026", "11/09/2026",
                                  "2026-11-09", "09.11.2026", "2026/11/09"};
    FinderPrefs p;
    UiWindow *w;
    SetLay L;
    char buf[48], path[PLAT_PATH_N];
    int i, idx, x, y, zone;
    time_t stamp;
    struct tm parts;

    zone = plat_timezone_find("+01:00");
    prefs_defaults(&p);
    assert(p.hour12 == 0 && p.dateformat == 0);
    assert(p.timezone == PLAT_ZONE_SYSTEM);
    assert(plat_timezone_find("Unknown/Zone") == PLAT_ZONE_SYSTEM);
    assert(strcmp(plat_timezone_id(zone), "+01:00") == 0);
    for (i = 1; i < plat_timezone_count(); i++) {
        assert(strlen(plat_timezone_label(i)) == 10);
        assert(strncmp(plat_timezone_label(i), "UTC ", 4) == 0);
    }
    p.hour12 = -1;
    p.dateformat = -1;
    prefs_sanitize(&p);
    assert(p.hour12 == 1 && p.dateformat == 0);
    p.dateformat = UI_DATE_FORMAT_N;
    prefs_sanitize(&p);
    assert(p.dateformat == 0);
    for (i = 0; i < UI_DATE_FORMAT_N; i++) {
        p.hour12 = i % 2;
        p.dateformat = i;
        prefs_set(&p);
        assert(prefs_save() == 0);
        prefs_load();
        prefs_get(&p);
        assert(p.hour12 == i % 2 && p.dateformat == i);
        ui_datetime_set(p.hour12, p.dateformat);
        ui_format_date(buf, sizeof(buf), 2026, 11, 9);
        assert(strcmp(buf, dates[i]) == 0);
    }
    ui_datetime_set(0, 0);
    ui_format_time(buf, sizeof(buf), 0, 5, 9, 0);
    assert(strcmp(buf, "00:05") == 0);
    ui_format_time(buf, sizeof(buf), 23, 5, 9, 1);
    assert(strcmp(buf, "23:05:09") == 0);
    ui_datetime_set(1, 0);
    ui_format_time(buf, sizeof(buf), 0, 5, 9, 0);
    assert(strcmp(buf, "12:05 AM") == 0);
    ui_format_time(buf, sizeof(buf), 12, 5, 9, 1);
    assert(strcmp(buf, "12:05:09 PM") == 0);
    ui_format_time(buf, sizeof(buf), 23, 5, 9, 0);
    assert(strcmp(buf, "11:05 PM") == 0);
    setenv("TZ", "UTC-2", 1);
    tzset();
    memset(&parts, 0, sizeof(parts));
    parts.tm_year = 126;
    parts.tm_mon = 10;
    parts.tm_mday = 9;
    parts.tm_hour = 0;
    parts.tm_min = 5;
    parts.tm_isdst = -1;
    stamp = mktime(&parts);
    ui_format_timestamp((unsigned long)stamp, buf, sizeof(buf), 1);
    assert(strcmp(buf, "09-11-2026, 12:05 AM") == 0);
    ui_format_timestamp((unsigned long)stamp, buf, sizeof(buf), 0);
    assert(strcmp(buf, dates[0]) == 0);
    ui_format_timestamp(0, buf, sizeof(buf), 1);
    assert(strcmp(buf, "-") == 0);
    ui_format_date(buf, 5, 2026, 11, 9);
    assert(buf[4] == '\0');

    p.hour12 = 0;
    p.dateformat = 0;
    p.width = 640;
    p.height = 480;
    p.bpp = 32;
    prefs_set(&p);
    memset(&test_ui, 0, sizeof(test_ui));
    test_ui.active_win = 0;
    w = &test_ui.windows[0];
    w->kind = UI_WK_DIALOG;
    w->in_use = 1;
    w->w = UI_SETTINGS_W;
    w->h = UI_SETTINGS_H;
    load_draft_from_live();
    g_page = PAGE_DATETIME;
    g_focus = HIT_TIMEFORMAT;
    reveal_focus(w);
    settings_layout(w, &L);
    assert(hit_test(w, L.pop_x + 4, L.time_y + 4, &idx) == HIT_TIMEFORMAT);
    focus_activate(w);
    assert(settings_popup == POP_TIMEFORMAT);
    pop_choose(w, 1);
    assert(settings_draft.hour12 == 1);
    g_focus = HIT_DATEFORMAT;
    reveal_focus(w);
    settings_layout(w, &L);
    assert(hit_test(w, L.pop_x + 4, L.date_y + 4, &idx) == HIT_DATEFORMAT);
    assert(L.date_y + UI_BTN_H < L.perf_y);
    assert(L.pop_x + SET_POP_W == L.gx + L.gw - SET_IN);
    focus_activate(w);
    assert(settings_popup == POP_DATEFORMAT);
    pop_choose(w, 3);
    ui_format_date(buf, sizeof(buf), 2026, 11, 9);
    assert(strcmp(buf, dates[3]) == 0);
    focus_move(1);
    assert(g_focus == HIT_SECONDS);
    focus_move(1);
    assert(g_focus == HIT_TIMEZONE);
    focus_activate(w);
    assert(settings_popup == POP_TIMEZONE && w->draw_popup && w->pop_open);
    assert(w->pop_x == L.pop_x && w->pop_w == SET_POP_W);
    assert(w->pop_y + w->pop_h > w->y + w->h);
    assert(w->pop_y >= UI_MENUBAR_H && w->pop_y + w->pop_h + UI_SHADOW <= UI_SCREEN_H);
    popup_text_rows = 0;
    w->draw_popup(w);
    assert(popup_text_rows == g_pop_rows);
    x = w->pop_x + w->pop_w / 2;
    y = w->pop_y + w->pop_h - 2;
    on_press(w, x, y, 0, 0);
    on_release(w, x, y);
    assert(w->pop_open && g_pop_top == 1
           && settings_draft.timezone == PLAT_ZONE_SYSTEM);
    on_press(w, x, w->pop_y + 2, 0, 0);
    assert(w->pop_open && g_pop_top == 0);
    on_press(w, x, w->pop_y + 2, 0, 0);
    assert(w->pop_open && g_pop_top == 0);
    assert(pop_key(w, GrKey_Home) && g_pop_hilite == 0);
    assert(pop_key(w, GrKey_PageDown) && g_pop_hilite == g_pop_rows - 1);
    assert(pop_key(w, GrKey_End) && g_pop_hilite == plat_timezone_count() - 1);
    assert(g_pop_top + g_pop_rows == plat_timezone_count());
    assert(pop_key(w, GrKey_Escape) && settings_popup == POP_NONE && w->pop_h == 0);
    assert(settings_draft.timezone == PLAT_ZONE_SYSTEM);
    focus_activate(w);
    assert(settings_wheel(w, w->pop_x + 8, w->pop_y + 8, 0, 1) && g_pop_top == 3);
    ui_choice_popup_reveal(zone, g_pop_rows, &g_pop_top);
    x = w->pop_x + 8;
    y = w->pop_y + UI_POPUP_SCROLL_H + 1 + SET_POP_ROW * (zone - g_pop_top)
        + SET_POP_ROW / 2;
    on_press(w, x, y, 0, 0);
    on_release(w, x, y);
    assert(settings_popup == POP_NONE && settings_draft.timezone == zone);
    focus_move(1);
    assert(g_focus == HIT_DEFAULTS);
    assert(prefs_get_timezone() == PLAT_ZONE_SYSTEM);
    g_focus = HIT_CANCEL;
    focus_activate(w);
    ui_format_date(buf, sizeof(buf), 2026, 11, 9);
    assert(strcmp(buf, dates[0]) == 0);
    ui_format_time(buf, sizeof(buf), 13, 0, 0, 0);
    assert(strcmp(buf, "13:00") == 0);
    w->in_use = 1;
    load_draft_from_live();
    settings_draft.hour12 = 1;
    settings_draft.dateformat = 4;
    settings_draft.timezone = zone;
    g_focus = HIT_APPLY;
    focus_activate(w);
    prefs_load();
    prefs_get(&p);
    assert(p.hour12 == 1 && p.dateformat == 4);
    assert(prefs_get_timezone() == zone);
    g_page = PAGE_DATETIME;
    defaults_for_page();
    assert(settings_draft.hour12 == 0 && settings_draft.dateformat == 0);
    assert(settings_draft.timezone == PLAT_ZONE_SYSTEM);
    close_settings(w);
    ui_format_date(buf, sizeof(buf), 2026, 11, 9);
    assert(strcmp(buf, dates[4]) == 0);
    plat_host_path("C:/FINDER.INI", path, sizeof(path));
    assert(unlink(path) == 0);
}

static void
test_network_page(void)
{
    UiWindow *settings;
    GrEvent ev;
    SetLay L;
    int x, y, i;

    memset(&test_ui, 0, sizeof(test_ui));
    settings = &test_ui.windows[0];
    settings->in_use = 1;
    settings->kind = UI_WK_DIALOG;
    settings->w = UI_SETTINGS_W;
    settings->h = UI_SETTINGS_H;
    network_reads = 0;
    load_draft_from_live();
    assert(!g_network_held && network_reads == 0);

    page_scroll_to(settings, PAGE_NETWORK * SET_PAGE_ROW);
    settings_layout(settings, &L);
    on_press(settings, L.icon_x + 4, page_row_y(&L, PAGE_NETWORK) + 20, 0, 0);
    assert(g_page == PAGE_NETWORK && !g_network_held && network_reads == 1);
    assert(wait_cursor_depth == 0);
    settings_layout(settings, &L);
    network_text_count = 0;
    settings_draw_network(&L, g_focus);
    assert(network_text_count == 1
           && strcmp(network_text[0], "Network information is unavailable.") == 0);
    assert(network_button_y == L.refresh_y && network_button_y > network_group_bottom);

    x = L.gx + SET_IN + 4;
    y = L.refresh_y + 4;
    on_press(settings, x, y, 0, 0);
    on_move(settings, x, y + UI_BTN_H);
    assert(!settings_over);
    on_release(settings, x, y + UI_BTN_H);
    assert(network_reads == 1);
    on_press(settings, x, y, 0, 0);
    on_release(settings, x, y);
    assert(network_reads == 2 && g_focus == HIT_REFRESH && wait_cursor_depth == 0);

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Return;
    raw_settings_event(settings, &ev);
    assert(network_reads == 3 && wait_cursor_depth == 0);
    assert(ui_count_kind(UI_WK_DIALOG) == 1 && test_ui.active_win == 0);

    /* Exercise the successful DOS layout, including a full list of DNS servers. */
    g_network_status = NULL;
    strcpy(g_network_info.mac, "01:23:45:67:89:AB");
    strcpy(g_network_info.address, "192.168.0.2");
    strcpy(g_network_info.mask, "255.255.255.0");
    strcpy(g_network_info.gateway, "192.168.0.1");
    g_network_info.dns_count = NETWORK_DNS_MAX;
    for (i = 0; i < NETWORK_DNS_MAX; i++) {
        snprintf(g_network_info.dns[i], sizeof(g_network_info.dns[i]), "192.168.0.%d",
                 i + 10);
    }
    settings_layout(settings, &L);
    network_text_count = 0;
    settings_draw_network(&L, g_focus);
    assert(network_text_count == 19 && network_button_y > network_group_bottom);
    assert(network_button_y + UI_BTN_H + UI_DEFAULT_RING <= L.vy + L.vh);
    assert(hit_test(settings, x, network_button_y + 4, &i) == HIT_REFRESH);
    assert(strcmp(network_text[1], "01:23:45:67:89:AB") == 0);
    assert(strcmp(network_text[3], "192.168.0.2") == 0);
    assert(strcmp(network_text[5], "255.255.255.0") == 0);
    assert(strcmp(network_text[7], "192.168.0.1") == 0);
    assert(strcmp(network_text[9], "192.168.0.10") == 0);
    assert(strcmp(network_text[18], "192.168.0.19") == 0);

    g_network_held = 1;
    g_focus = HIT_PAGES;
    ev.p1 = GrKey_Up;
    raw_settings_event(settings, &ev);
    assert(!g_network_held);
    ev.p1 = GrKey_Down;
    raw_settings_event(settings, &ev);
    assert(g_page == PAGE_NETWORK && network_reads == 4);
    ev.p1 = GrKey_Tab;
    raw_settings_event(settings, &ev);
    assert(g_focus == HIT_REFRESH);
    ev.p1 = ' ';
    raw_settings_event(settings, &ev);
    assert(network_reads == 5 && g_network_status && !g_network_info.mac[0]);

    load_draft_from_live();
    assert(g_page == PAGE_GENERAL && !g_network_held && network_reads == 5);
    g_focus = HIT_PAGES;
    ev.p1 = GrKey_Up;
    raw_settings_event(settings, &ev);
    assert(g_page == PAGE_NETWORK && !g_network_held && network_reads == 6);
    g_network_held = 1;
    assert(settings_close(settings) && !g_network_held);
}

static void
test_section_scrolling(void)
{
    UiWindow *w;
    SetLay L;
    GrEvent ev;
    int maxs, thumb, y, idx;

    memset(&test_ui, 0, sizeof(test_ui));
    test_ui.active_win = 0;
    w = &test_ui.windows[0];
    w->in_use = 1;
    w->kind = UI_WK_DIALOG;
    w->w = UI_SETTINGS_W;
    w->h = UI_SETTINGS_H;
    load_draft_from_live();
    settings_layout(w, &L);
    maxs = PAGE_COUNT * SET_PAGE_ROW - (L.icon_h - 2);
    assert(maxs > 0 && w->w == 448 && w->h == 380);
    assert(hit_test(w, L.icon_x + 4, page_row_y(&L, PAGE_DATETIME) + 10, &idx)
           != HIT_PAGES);
    assert(settings_wheel(w, L.icon_x + 4, L.icon_y + 4, 0, 1));
    assert(g_page_scroll == plat_clamp_int(SET_PAGE_ROW, 0, maxs)
           && g_page == PAGE_GENERAL);
    assert(g_scroll[PAGE_GENERAL] == 0);
    page_scroll_to(w, 9999);
    assert(g_page_scroll == maxs);
    y = page_row_y(&L, PAGE_DATETIME) + 20;
    on_press(w, L.icon_x + 4, y, 0, 0);
    assert(g_page == PAGE_DATETIME && g_focus == HIT_PAGES);
    assert(w->w == 448 && w->h == 380 && g_scroll[PAGE_DATETIME] == 0);
    settings_draft.hour12 = 1;
    settings_draft.seconds = 1;
    g_focus = HIT_PAGES;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = GrKey_Up;
    raw_settings_event(w, &ev);
    assert(g_page == PAGE_KEYBOARD);
    ev.p1 = GrKey_Down;
    raw_settings_event(w, &ev);
    assert(g_page == PAGE_DATETIME && settings_draft.hour12 == 1
           && settings_draft.seconds == 1);
    ev.p1 = GrKey_Down;
    raw_settings_event(w, &ev);
    assert(g_page == PAGE_NETWORK && g_page_scroll == maxs);
    raw_settings_event(w, &ev);
    assert(g_page == PAGE_GENERAL && g_page_scroll == 0);
    ev.p1 = GrKey_Up;
    raw_settings_event(w, &ev);
    assert(g_page == PAGE_NETWORK && g_page_scroll == maxs);
    raw_settings_event(w, &ev);
    assert(g_page == PAGE_DATETIME);
    ev.p1 = GrKey_Tab;
    raw_settings_event(w, &ev);
    assert(g_focus == HIT_TIMEFORMAT);
    g_focus = HIT_PAGES;
    ev.p1 = GrKey_PageUp;
    raw_settings_event(w, &ev);
    assert(g_page_scroll == 0 && g_page == PAGE_DATETIME);
    ev.p1 = GrKey_PageDown;
    raw_settings_event(w, &ev);
    assert(g_page_scroll == maxs && g_scroll[PAGE_DATETIME] == 0);

    /* Both thumb policies operate on the section list, independently of the pane. */
    page_scroll_to(w, 0);
    thumb =
        ui_thumb_len(L.icon_h - 2 * UI_ARROW, L.icon_h, PAGE_COUNT * SET_PAGE_ROW + 2);
    y = L.icon_y + UI_ARROW + thumb / 2;
    preview_scroll = 0;
    on_press(w, L.icon_x + SET_PAGE_W + 4, y, 100, 0);
    assert(settings_hit == HIT_BAR && g_scroll_part == 3 && g_selector_tracking);
    on_move(w, L.icon_x + SET_PAGE_W + 4, L.icon_y + L.icon_h + 100);
    assert(g_page_scroll == 0 && g_scroll_pending == maxs);
    on_release(w, 0, 0);
    assert(g_page_scroll == maxs && g_scroll[PAGE_DATETIME] == 0);
    page_scroll_to(w, 0);
    preview_scroll = 1;
    on_press(w, L.icon_x + SET_PAGE_W + 4, y, 200, 0);
    on_move(w, L.icon_x + SET_PAGE_W + 4, L.icon_y + L.icon_h + 100);
    assert(g_page_scroll == maxs);
    on_release(w, 0, 0);
    page_scroll_to(w, 0);
    test_now = 1000;
    on_press(w, L.icon_x + SET_PAGE_W + 4, L.icon_y + L.icon_h - 4, 1000, 0);
    assert(g_page_scroll == 16 && g_scroll_part == 2);
    test_now = 1250;
    app_settings_tick();
    assert(g_page_scroll == 32);
    on_release(w, 0, 0);
    page_scroll_to(w, 0);
    test_now = 2000;
    on_press(w, L.icon_x + SET_PAGE_W + 4, L.icon_y + UI_ARROW + thumb + 2, 2000, 0);
    assert(g_scroll_part == 4 && g_page_scroll == maxs);
    on_release(w, 0, 0);
    assert(g_scroll[PAGE_GENERAL] == 0 && g_scroll[PAGE_DATETIME] == 0);
    close_settings(w);
    load_draft_from_live();
    assert(g_page_scroll == 0 && g_page == PAGE_GENERAL);
    test_ui.tracking = UI_TRACK_NONE;
}

static void
test_local_redraws(void)
{
    UiWindow *w;
    SetLay L;
    GrEvent ev;
    int page;

    memset(&test_ui, 0, sizeof(test_ui));
    test_ui.active_win = 1;
    /* A maximized document behind Settings must never receive damage. */
    test_ui.windows[0].in_use = 1;
    test_ui.windows[0].w = 640;
    test_ui.windows[0].h = 460;
    test_ui.windows[0].y = UI_MENUBAR_H;
    w = &test_ui.windows[1];
    w->in_use = 1;
    w->x = 96;
    w->y = 50;
    w->w = UI_SETTINGS_W;
    w->h = UI_SETTINGS_H;
    w->close_query = settings_close;
    load_draft_from_live();
    damage_owner = w;
    full_invalidations = 0;
    for (page = 0; page < PAGE_COUNT; page++) {
        page_reveal(w);
        page_scroll_to(w, page * SET_PAGE_ROW);
        settings_layout(w, &L);
        invalidations = 0;
        on_press(w, L.icon_x + 10, page_row_y(&L, page) + 10, 5000 + page, 0);
        assert(g_page == page && invalidations > 0 && full_invalidations == 0);
        on_release(w, L.icon_x + 10, page_row_y(&L, page) + 10);
        memset(&ev, 0, sizeof(ev));
        ev.type = GREV_KEY;
        ev.p1 = GrKey_Down;
        raw_settings_event(w, &ev);
        assert(g_page == (page + 1) % PAGE_COUNT && full_invalidations == 0);
    }
    g_page = PAGE_SCREEN;
    g_focus = HIT_SAVERMIN;
    settings_minutes_set(3, 1);
    settings_layout(w, &L);
    ui_field_press(g_minutes_text, &g_minutes_field, L.minutes_field_x + 5,
                   L.saver_y + 5, ui_field_text_x(L.minutes_field_x), 10000, 0);
    ui_field_drag(g_minutes_text, &g_minutes_field, L.minutes_field_x + 15,
                  ui_field_text_x(L.minutes_field_x));
    assert(full_invalidations == 0);
    g_focus = HIT_SAVER;
    focus_activate(w);
    defaults_for_page();
    open_pop(w, POP_RES, 1);
    pop_close(w);
    assert(full_invalidations == 0);
    damage_owner = NULL;
    memset(&test_ui, 0, sizeof(test_ui));
}

static void
test_dark_mode(void)
{
    UiWindow *w;
    SetLay L;
    FinderPrefs p;
    char host[PLAT_PATH_N];
    int idx;

    test_driver.curmode = &test_mode;
    test_mode.width = 640;
    test_mode.height = 480;
    prefs_defaults(&p);
    p.bpp = 32;
    prefs_set(&p);
    prefs_apply();
    assert(GrBlack() == 0 && GrWhite() == 15);
    assert(ui_dark() == 0);
    assert(icon_color(1, 0) == EGAR_BLACK);
    assert(glyph_color(1, 0) == EGAR_BLACK);
    assert(glyph_color(16, 0) == EGAR_WHITE);
    assert(glyph_color(1, 1) == EGAR_WHITE);
    assert(glyph_color(15, 0) == EGAR_YELLOW);
    memset(&test_ui, 0, sizeof(test_ui));
    w = &test_ui.windows[0];
    w->in_use = 1;
    w->kind = UI_WK_DIALOG;
    w->w = UI_SETTINGS_W;
    w->h = UI_SETTINGS_H;
    load_draft_from_live();
    settings_layout(w, &L);
    assert(hit_test(w, L.drag_x + 4, L.dark_y + 4, &idx) == HIT_DARK);
    g_focus = HIT_DARK;
    focus_activate(w);
    assert(settings_draft.dark == 1 && ui_dark() == 1);
    assert(GrBlack() == 15 && GrWhite() == 0);
    assert(icon_color(1, 0) == EGAR_BLACK);
    assert(icon_color(16, 0) == EGAR_WHITE);
    assert(icon_color(1, 1) == EGAR_WHITE);
    assert(glyph_color(1, 0) == EGAR_WHITE);
    assert(glyph_color(16, 0) == EGAR_BLACK);
    assert(glyph_color(1, 1) == EGAR_BLACK);
    assert(glyph_color(15, 0) == EGAR_YELLOW);
    assert(glyph_color(15, 1) == EGAR_BLUE);
    prefs_get(&p);
    assert(p.dark == 0);
    assert(settings_close(w));
    assert(ui_dark() == 0 && GrBlack() == 0 && GrWhite() == 15);
    assert(glyph_color(1, 0) == EGAR_BLACK);
    assert(icon_color(1, 0) == EGAR_BLACK);

    w->in_use = 1;
    load_draft_from_live();
    g_focus = HIT_DARK;
    focus_activate(w);
    g_focus = HIT_APPLY;
    focus_activate(w);
    prefs_load();
    prefs_get(&p);
    assert(p.dark == 1 && ui_dark() == 1 && GrBlack() == 15);
    g_page = PAGE_GENERAL;
    g_focus = HIT_DEFAULTS;
    focus_activate(w);
    assert(settings_draft.dark == 0 && ui_dark() == 0 && GrBlack() == 0);
    prefs_get(&p);
    assert(p.dark == 1);
    g_focus = HIT_CANCEL;
    focus_activate(w);
    assert(ui_dark() == 1 && GrBlack() == 15 && GrWhite() == 0);

    prefs_defaults(&p);
    p.bpp = 32;
    prefs_set(&p);
    prefs_apply();
    assert(ui_dark() == 0 && GrBlack() == 0 && GrWhite() == 15);
    assert(plat_host_path("C:/FINDER.INI", host, sizeof(host)) == 0);
    assert(unlink(host) == 0);
    plat_host_path("C:/FINDER.WIN", host, sizeof(host));
    unlink(host);
}

static void
test_assoc_prefs(void)
{
    FinderPrefs p;
    char host[PLAT_PATH_N];
    FILE *fp;

    prefs_defaults(&p);
    p.assoc_count = 1;
    strcpy(p.assoc_ext[0], "png");
    strcpy(p.assoc_app[0], "artview.app");
    prefs_set(&p);
    prefs_get(&p);
    assert(p.assoc_count == 1);
    assert(strcmp(p.assoc_ext[0], "PNG") == 0);
    assert(strcmp(p.assoc_app[0], "ARTVIEW.APP") == 0);
    assert(prefs_save() == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.assoc_count == 1);
    assert(strcmp(p.assoc_ext[0], "PNG") == 0);
    assert(strcmp(p.assoc_app[0], "ARTVIEW.APP") == 0);

    prefs_defaults(&p);
    p.assoc_count = 2;
    strcpy(p.assoc_ext[0], "bad ext");
    strcpy(p.assoc_app[0], "nope");
    strcpy(p.assoc_ext[1], "PNG");
    strcpy(p.assoc_app[1], "ARTVIEW.APP");
    prefs_set(&p);
    prefs_get(&p);
    assert(p.assoc_count == 1);
    assert(strcmp(p.assoc_ext[0], "PNG") == 0);
    assert(strcmp(p.assoc_app[0], "ARTVIEW.APP") == 0);

    prefs_defaults(&p);
    p.assoc_count = 2;
    strcpy(p.assoc_ext[0], "PNG");
    strcpy(p.assoc_app[0], "SKETCH.APP");
    strcpy(p.assoc_ext[1], "png");
    strcpy(p.assoc_app[1], "artview.app");
    prefs_set(&p);
    prefs_get(&p);
    assert(p.assoc_count == 1);
    assert(strcmp(p.assoc_ext[0], "PNG") == 0);
    assert(strcmp(p.assoc_app[0], "ARTVIEW.APP") == 0);

    p.assoc_count = 0;
    prefs_set(&p);
    assert(prefs_save() == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.assoc_count == 0);

    assert(plat_host_path("C:/FINDER.INI", host, sizeof(host)) == 0);
    fp = fopen(host, "w");
    assert(fp != NULL);
    fputs("assoc99=PNG,ARTVIEW.APP\nassoc0=JPG,PICTURE.APP\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.assoc_count == 0);

    fp = fopen(host, "w");
    assert(fp != NULL);
    fputs("assoc_count=1\nassoc0=jpg,picture.app\nassoc1=PNG,ARTVIEW.APP\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.assoc_count == 1);
    assert(strcmp(p.assoc_ext[0], "JPG") == 0);
    assert(strcmp(p.assoc_app[0], "PICTURE.APP") == 0);
    assert(unlink(host) == 0);
    prefs_defaults(&p);
    prefs_set(&p);
}

static int
slurp_logical(const char *logical, char *buf, int n)
{
    char host[PLAT_PATH_N];
    FILE *fp;
    size_t got;

    buf[0] = '\0';
    if (plat_host_path(logical, host, (int)sizeof(host)) != 0) {
        return -1;
    }
    fp = fopen(host, "r");
    if (fp == NULL) {
        return 0;
    }
    got = fread(buf, 1, (size_t)n - 1, fp);
    buf[got] = '\0';
    assert(fclose(fp) == 0);
    return 1;
}

static void
write_logical(const char *logical, const char *text)
{
    char host[PLAT_PATH_N];
    FILE *fp;

    assert(plat_host_path(logical, host, (int)sizeof(host)) == 0);
    fp = fopen(host, "w");
    assert(fp != NULL);
    fputs(text, fp);
    assert(fclose(fp) == 0);
}

static void
remove_logical(const char *logical)
{
    char host[PLAT_PATH_N];

    if (plat_host_path(logical, host, (int)sizeof(host)) == 0) {
        unlink(host);
        rmdir(host);
    }
}

void editor_wrap_reset(void);

static void
test_editor_wrap(void)
{
    FinderPrefs p;
    char text[1200];

    editor_wrap_reset();
    remove_logical("C:/APPDATA/EDITOR.APP/SETTINGS.INI");
    fail_mkdir = 1;
    write_logical("C:/FINDER.INI", "wrap=1\nmouse=4\n");
    prefs_load();
    prefs_get(&p);
    assert(p.wrap == 1 && p.mouse == 4);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "wrap=1\n") != NULL);
    assert(slurp_logical("C:/APPDATA/EDITOR.APP/SETTINGS.INI", text, (int)sizeof(text))
           == 0);

    fail_mkdir = 0;
    prefs_load();
    prefs_get(&p);
    assert(p.wrap == 1 && p.mouse == 4);
    assert(slurp_logical("C:/APPDATA/EDITOR.APP/SETTINGS.INI", text, (int)sizeof(text))
           == 1);
    assert(strstr(text, "wrap=1") != NULL && strstr(text, "migrated=1") != NULL);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "wrap=") == NULL);

    editor_wrap_reset();
    write_logical("C:/APPDATA/EDITOR.APP/SETTINGS.INI", "[Settings]\r\nwrap=0\r\n");
    write_logical("C:/FINDER.INI", "wrap=1\nmouse=5\n");
    prefs_load();
    prefs_get(&p);
    assert(p.wrap == 0 && p.mouse == 5);
    assert(slurp_logical("C:/APPDATA/EDITOR.APP/SETTINGS.INI", text, (int)sizeof(text))
           == 1);
    assert(strstr(text, "wrap=0") != NULL && strstr(text, "migrated=1") != NULL);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "wrap=") == NULL);

    editor_wrap_reset();
    write_logical("C:/APPDATA/EDITOR.APP/SETTINGS.INI",
                  "[Settings]\r\nwrap=1\r\nmigrated=1\r\n");
    write_logical("C:/FINDER.INI", "wrap=0\nmouse=2\n");
    prefs_load();
    prefs_get(&p);
    assert(p.wrap == 1 && p.mouse == 2);
    prefs_defaults(&p);
    prefs_set(&p);
    assert(prefs_save() == 0);
    editor_wrap_reset();
    prefs_load();
    prefs_get(&p);
    assert(p.wrap == 1);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "wrap=") == NULL);
    fail_mkdir = 0;
}

static void
test_sound_background(void)
{
    FinderPrefs p;
    char text[1200];

    sound_soundbg_reset();
    remove_logical("C:/APPDATA/SOUND.APP/SETTINGS.INI");
    remove_logical("C:/APPDATA/SOUND.APP/SETTINGS.BAK");
    fail_mkdir = 1;
    write_logical("C:/FINDER.INI", "soundbg=1\nmouse=4\n");
    prefs_load();
    prefs_get(&p);
    assert(p.soundbg == 1 && p.mouse == 4);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "soundbg=1\n") != NULL);
    assert(slurp_logical("C:/APPDATA/SOUND.APP/SETTINGS.INI", text, (int)sizeof(text))
           == 0);

    fail_mkdir = 0;
    prefs_load();
    prefs_get(&p);
    assert(p.soundbg == 1 && p.mouse == 4);
    assert(slurp_logical("C:/APPDATA/SOUND.APP/SETTINGS.INI", text, (int)sizeof(text))
           == 1);
    assert(strstr(text, "soundbg=1") != NULL && strstr(text, "migrated=1") != NULL);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "soundbg=") == NULL);

    sound_soundbg_reset();
    write_logical("C:/APPDATA/SOUND.APP/SETTINGS.INI", "[Settings]\r\nsoundbg=0\r\n");
    write_logical("C:/FINDER.INI", "soundbg=1\nmouse=5\n");
    prefs_load();
    prefs_get(&p);
    assert(p.soundbg == 0 && p.mouse == 5);
    assert(slurp_logical("C:/APPDATA/SOUND.APP/SETTINGS.INI", text, (int)sizeof(text))
           == 1);
    assert(strstr(text, "soundbg=0") != NULL && strstr(text, "migrated=1") != NULL);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "soundbg=") == NULL);

    sound_soundbg_reset();
    write_logical("C:/APPDATA/SOUND.APP/SETTINGS.INI",
                  "[Settings]\r\nsoundbg=1\r\nmigrated=1\r\n");
    write_logical("C:/FINDER.INI", "soundbg=0\nmouse=2\n");
    prefs_load();
    prefs_get(&p);
    assert(p.soundbg == 1 && p.mouse == 2);
    prefs_defaults(&p);
    prefs_set(&p);
    assert(prefs_save() == 0);
    sound_soundbg_reset();
    prefs_load();
    prefs_get(&p);
    assert(p.soundbg == 1);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "soundbg=") == NULL);
    fail_mkdir = 0;
}

static void
test_audio_levels(void)
{
    FinderPrefs p;
    char text[1200], audio[PLAT_PATH_N], dir[PLAT_PATH_N];

    audio_levels_reset();
    remove_logical("C:/APPDATA/AUDIO.INI");
    remove_logical("C:/APPDATA/AUDIO.BAK");
    fail_mkdir = 1;
    write_logical("C:/FINDER.INI",
                  "volmaster=7\nvolpcm=18\nvolmidi=0\nvolcd=31\n"
                  "mutemaster=1\nmutepcm=0\nmutemidi=1\nmutecd=0\nmouse=4\n");
    prefs_load();
    prefs_get(&p);
    assert(p.volmaster == 7 && p.volpcm == 18 && p.volmidi == 0 && p.volcd == 31);
    assert(p.mutemaster == 1 && !p.mutepcm && p.mutemidi == 1 && !p.mutecd);
    assert(p.mouse == 4);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "volmaster=7\n") != NULL);
    assert(slurp_logical("C:/APPDATA/AUDIO.INI", text, (int)sizeof(text)) == 0);

    fail_mkdir = 0;
    prefs_load();
    prefs_get(&p);
    assert(p.volmaster == 7 && p.volpcm == 18 && p.mouse == 4);
    assert(p.mutemaster == 1 && p.mutemidi == 1);
    assert(slurp_logical("C:/APPDATA/AUDIO.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "volmaster=7") != NULL && strstr(text, "migrated=1") != NULL);
    assert(strstr(text, "mutemaster=1") != NULL);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "volmaster=") == NULL && strstr(text, "mutemaster=") == NULL);
    assert(strstr(text, "mouse=4") != NULL);

    audio_levels_reset();
    write_logical("C:/APPDATA/AUDIO.INI", "[Settings]\r\nvolmaster=4\r\n");
    write_logical("C:/FINDER.INI", "volmaster=9\nvolpcm=3\nmouse=5\n");
    prefs_load();
    prefs_get(&p);
    assert(p.volmaster == 4 && p.volpcm == 3 && p.mouse == 5);
    assert(slurp_logical("C:/APPDATA/AUDIO.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "volmaster=4") != NULL && strstr(text, "volpcm=3") != NULL);
    assert(strstr(text, "migrated=1") != NULL);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "volmaster=") == NULL && strstr(text, "volpcm=") == NULL);

    audio_levels_reset();
    write_logical("C:/APPDATA/AUDIO.INI",
                  "[Settings]\r\nvolmaster=11\r\nmigrated=1\r\n");
    write_logical("C:/FINDER.INI", "volmaster=2\nmouse=2\n");
    prefs_load();
    prefs_get(&p);
    assert(p.volmaster == 11 && p.volpcm == 31 && p.mouse == 2);
    prefs_defaults(&p);
    prefs_set(&p);
    assert(prefs_save() == 0);
    audio_levels_reset();
    prefs_load();
    prefs_get(&p);
    assert(p.volmaster == 11);
    assert(slurp_logical("C:/FINDER.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "volmaster=") == NULL);

    prefs_get(&p);
    p.volmaster = 9;
    prefs_set(&p);
    assert(plat_host_path("C:/APPDATA/AUDIO.INI", audio, (int)sizeof(audio)) == 0);
    assert(plat_host_path("C:/APPDATA", dir, (int)sizeof(dir)) == 0);
    assert(chmod(audio, 0444) == 0);
    assert(chmod(dir, 0555) == 0);
    assert(audio_levels_commit() != 0);
    assert(chmod(dir, 0755) == 0);
    assert(chmod(audio, 0644) == 0);
    prefs_get(&p);
    assert(p.volmaster == 9);
    assert(slurp_logical("C:/APPDATA/AUDIO.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "volmaster=11") != NULL);
    assert(strstr(text, "volmaster=9") == NULL);
    assert(audio_levels_commit() == 0);
    assert(slurp_logical("C:/APPDATA/AUDIO.INI", text, (int)sizeof(text)) == 1);
    assert(strstr(text, "volmaster=9") != NULL);
    fail_mkdir = 0;
}

int
main(void)
{
    test_preferences();
    test_first_use();
    test_remember();
    test_folder_view_settings();
    test_scrolling();
    test_repeat_and_blink();
    test_pages();
    test_app_pins();
    test_settings_popup_alignment();
    test_24_bpp();
    test_plain_field();
    test_long_field();
    test_field_history_and_word_navigation();
    test_lfn_field();
    test_page_defaults();
    test_assoc_prefs();
    test_keyboard_field_shortcuts();
    test_keyboard_field_cursor();
    test_saver();
    test_dvd();
    test_saver_settings();
    test_mouse_settings();
    test_datetime();
    test_timezone_conversion();
    test_section_scrolling();
    test_network_page();
    test_local_redraws();
    test_dark_mode();
    test_editor_wrap();
    test_sound_background();
    test_audio_levels();
    remove_logical("C:/FINDER.INI");
    remove_logical("C:/FINDER.WIN");
    remove_logical("C:/APPDATA/EDITOR.APP/SETTINGS.INI");
    remove_logical("C:/APPDATA/EDITOR.APP/SETTINGS.BAK");
    remove_logical("C:/APPDATA/SOUND.APP/SETTINGS.INI");
    remove_logical("C:/APPDATA/SOUND.APP/SETTINGS.BAK");
    remove_logical("C:/APPDATA/EDITOR.APP");
    remove_logical("C:/APPDATA/SOUND.APP");
    remove_logical("C:/APPDATA/AUDIO.INI");
    remove_logical("C:/APPDATA/AUDIO.BAK");
    remove_logical("C:/APPDATA");
    remove_logical("C:/EDITOR.APP");
    remove_logical("C:/SOUND.APP");
    assert(rmdir(test_root) == 0);
    puts(
        "Settings: preferences, timing, page geometry, focus, text field, page defaults, shortcut routing, scrolling, field cursor, screensaver, mouse wheel, date/time formats, section scrolling, network page, editor wrap migration, sound background migration, and audio level migration passed");
    return 0;
}
