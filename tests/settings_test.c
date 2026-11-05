#include <assert.h>
#include <limits.h>
#include <stdlib.h>
#include <unistd.h>

/* Exercise page geometry and focus order without starting graphics. */
#include "../src/app/settings.c"
#include "platform/plat_clip.h"

static UiState test_ui;
static long test_now;
static int invalidations;
static int full_invalidations, damage_x, damage_y, damage_w, damage_h;
static int preview_seconds, preview_drag, preview_scroll;
static char test_root[] = "/tmp/finder-settings-XXXXXX";
GrFont GrFont_PC8x8;

UiState *ui_get(void) { return &test_ui; }
long GrMsecTime(void) { return test_now; }
void ui_mark_dirty(void) { invalidations++; full_invalidations++; }
void ui_invalidate(int x, int y, int w, int h)
{
    invalidations++;
    damage_x = x;
    damage_y = y;
    damage_w = w;
    damage_h = h;
}
int ui_text_width(const char *s) { return (int)strlen(s) * 8; }
int GrFontStringWidth(const GrFont *font, const void *text, int len, int type)
{
    (void)font; (void)text; (void)type;
    return len * 8;
}
int ui_in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}
int plat_install_dir(char *out, int n)
{
    snprintf(out, (size_t)n, "C:/");
    return 0;
}
int plat_host_path(const char *path, char *out, int n)
{
    (void)path;
    snprintf(out, (size_t)n, "%s/FINDER.INI", test_root);
    return 0;
}
void plat_beep(void) { }
int plat_clip_get(char *out, int n) { (void)out; (void)n; return 0; }
int plat_clip_put(const char *text, int n) { (void)text; (void)n; return 0; }

void ui_clock_set_seconds(int on) { preview_seconds = on; }
void ui_set_live_drag(int on) { preview_drag = on; }
void ui_set_live_scroll(int on) { preview_scroll = on; }
int finder_mode_has(int w, int h, int bpp)
{
    return w == 640 && h == 480 && bpp == 32;
}
int finder_mode_depth_count(int w, int h)
{
    return w == 640 && h == 480 ? 1 : 0;
}
int finder_mode_depth_at(int w, int h, int index)
{
    return finder_mode_depth_count(w, h) && index == 0 ? 32 : 0;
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
    plat_host_path("", path, sizeof(path));
    fp = fopen(path, "w");
    assert(fp != NULL);
    fputs("mouse=6\n", fp);
    assert(fclose(fp) == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.mouse == 6 && p.keydelay == 250 && p.keyrate == 20 && p.blink == 500);
    assert(p.menublink == 3); /* Missing INI key. */
    p.menublink = -1;
    prefs_sanitize(&p);
    assert(p.menublink == 0);
    p.menublink = 99;
    prefs_sanitize(&p);
    assert(p.menublink == 3);
    p.menublink = 2;
    p.keydelay = 690;
    p.keyrate = 18;
    p.blink = 275;
    prefs_sanitize(&p);
    assert(p.keydelay == 750 && p.keyrate == 20 && p.blink == 300);
    p.keydelay = INT_MIN;
    p.keyrate = INT_MAX;
    p.blink = INT_MIN;
    prefs_sanitize(&p);
    assert(p.keydelay == 0 && p.keyrate == 30 && p.blink == 0);
    p.keydelay = 1000;
    p.keyrate = 6;
    p.blink = 800;
    prefs_set(&p);
    assert(prefs_save() == 0);
    prefs_load();
    prefs_get(&p);
    assert(p.keydelay == 1000 && p.keyrate == 6 && p.blink == 800);
    assert(p.menublink == 2);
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
    assert(unlink(path) == 0);
    assert(rmdir(test_root) == 0);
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
test_pages(void)
{
    UiWindow w;
    SetLay L;
    int page, idx, x, y, i, sx, sy, dx, dy;

    memset(&w, 0, sizeof(w));
    w.kind = UI_WK_DIALOG;
    w.w = UI_SETTINGS_W;
    w.h = UI_SETTINGS_H;
    w.x = (640 - w.w) / 2;
    w.y = (480 - w.h) / 2;
    set_lay(&w, &L);
    assert(w.x >= 0 && w.y >= UI_MENUBAR_H);
    assert(w.x + w.w <= 640 && w.y + w.h <= 480);
    assert(w.w == 448 && w.h == 380);
    assert(ICON_SIZE == 32);
    assert(page_row_y(&L, 4) == L.icon_y + L.icon_h - 1);
    for (i = 0; i < 4; i++) {
        assert(page_row_y(&L, i + 1) - page_row_y(&L, i)
               >= ICON_SIZE + UI_ICON_LABEL_GAP + 8);
        assert(hit_test(&w, L.icon_x + 4, page_row_y(&L, i), &idx) == HIT_PAGES);
        assert(idx == i);
        assert(hit_test(&w, L.icon_x + 4, page_row_y(&L, i + 1) - 1, &idx)
               == HIT_PAGES);
        assert(idx == i);
    }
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
        assert(sy + SET_PH < L.sec_y);
        assert(hit_test(&w, sx + 2, sy + 2, &idx) == HIT_PAT);
        assert(idx == i);
    }
    assert(L.bpp_y > L.res_y + UI_BTN_H);
    assert(L.test_y > L.dbl_y + 20);
    assert(L.ms_x + 8 * 7 < L.gx + L.gw);
    assert(L.prev_y + SET_PREV < L.sec_y);
    btn_rect(&w, 0, &x, &y);
    assert(y == L.footer_y);
    assert(y + UI_BTN_H + UI_DEFAULT_RING == L.cy + L.ch - SET_IN);
    assert(L.separator_y == L.footer_y - 8);
    assert(L.icon_y - L.cy == L.separator_y - (L.icon_y + L.icon_h));
    assert(L.live_y + 16 < L.menu_y - 10);
    assert(L.menu_y + 20 + UI_DEFAULT_RING < L.separator_y);
    assert(L.ms_x + 24 < L.gx + L.gw);
    g_page = PAGE_GENERAL;
    assert(hit_test(&w, L.key_x + 5, L.menu_y + 5, &idx) == HIT_MENUBLINK);
    g_focus = HIT_SCROLL;
    focus_move(1);
    assert(g_focus == HIT_MENUBLINK);
    key_slider_mouse(&L, HIT_MENUBLINK, L.key_x + 5);
    assert(g_draft.menublink == 0);
    key_slider_mouse(&L, HIT_MENUBLINK, L.key_x + SET_TRACK_W - 6);
    assert(g_draft.menublink == 3);
    key_slider(HIT_MENUBLINK, 2);
    assert(g_draft.menublink == 2);
    key_slider(HIT_MENUBLINK, -1);
    assert(g_draft.menublink == 0);
    key_slider(HIT_MENUBLINK, 5);
    assert(g_draft.menublink == 3);
    assert(L.field_y + 24 < y - 8);
    for (page = 0; page < 4; page++) {
        g_page = page;
        assert(hit_test(&w, L.icon_x + 4,
                        page_row_y(&L, page) + 10, &idx) == HIT_PAGES);
        assert(idx == page);
        assert(hit_test(&w, x + 4, y + 4, &idx) == HIT_OK);
        btn_rect(&w, 3, &dx, &dy);
        assert(dy == y && dx + SET_DEFAULT_W + 2 * UI_DEFAULT_RING < x);
        assert(hit_test(&w, dx + 4, dy + 4, &idx) == HIT_DEFAULTS);
        assert(hit_test(&w, dx + SET_DEFAULT_W - 1, dy + UI_BTN_H - 1, &idx)
               == HIT_DEFAULTS);
        g_focus = HIT_OK;
        focus_move(-1);
        assert(g_focus == HIT_DEFAULTS);
        focus_move(1);
        assert(g_focus == HIT_OK);
        g_focus = HIT_APPLY;
        focus_move(1);
        assert(g_focus == HIT_PAGES);
        focus_move(1);
        assert(g_focus == (page == PAGE_GENERAL ? HIT_COLOR
                          : page == PAGE_SCREEN ? HIT_RES
                          : page == PAGE_MOUSE ? HIT_SPEED : HIT_DELAY));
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
    assert(hit_test(&w, L.res_x + 3, L.res_y + 3, &idx) != HIT_RES);
    g_page = PAGE_SCREEN;
    assert(hit_test(&w, L.res_x + 3, L.res_y + 3, &idx) == HIT_RES);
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
    before.dblclick_ms = 900;
    before.color = 1;
    before.pattern = 2;
    before.seconds = 1;
    before.wrap = 1;
    before.livedrag = 1;
    before.livescroll = 0;
    before.keydelay = 1000;
    before.keyrate = 30;
    before.blink = 0;
    before.menublink = 1;
    prefs_set(&before);
    for (page = 0; page < 4; page++) {
        g_page = page;
        g_draft = before;
        expected = before;
        preview_seconds = preview_drag = preview_scroll = -1;
        if (page == PAGE_GENERAL) {
            expected.color = defaults.color;
            expected.pattern = defaults.pattern;
            expected.seconds = defaults.seconds;
            expected.livedrag = defaults.livedrag;
            expected.livescroll = defaults.livescroll;
            expected.menublink = defaults.menublink;
        } else if (page == PAGE_SCREEN) {
            expected.width = defaults.width;
            expected.height = defaults.height;
            expected.bpp = 32; /* This test driver supports only 32-bit VGA. */
        } else if (page == PAGE_MOUSE) {
            expected.mouse = defaults.mouse;
            expected.dblclick_ms = defaults.dblclick_ms;
            g_sample = 2;
            g_sample_t = 1234;
        } else {
            expected.keydelay = defaults.keydelay;
            expected.keyrate = defaults.keyrate;
            expected.blink = defaults.blink;
        }
        defaults_for_page();
        assert(memcmp(&g_draft, &expected, sizeof(expected)) == 0);
        prefs_get(&saved);
        assert(memcmp(&saved, &before, sizeof(before)) == 0);
        if (page == PAGE_GENERAL) {
            assert(preview_seconds == defaults.seconds);
            assert(preview_drag == defaults.livedrag);
            assert(preview_scroll == defaults.livescroll);
        } else {
            assert(preview_seconds == -1 && preview_drag == -1 && preview_scroll == -1);
        }
        if (page == PAGE_MOUSE) {
            assert(g_sample == 0 && g_sample_t == 0);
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
    set_lay(w, &L);
    g_pop = POP_NONE;
    g_hit = HIT_NONE;
    for (page = 0; page < 4; page++) {
        g_page = page;
        assert(settings_ibeam(w, L.gx + SET_IN + 4, L.field_y + 4)
               == (page == PAGE_KEYBOARD));
    }
    assert(!settings_ibeam(w, L.gx + SET_IN - 1, L.field_y + 4));
    assert(!settings_ibeam(w, L.gx + L.gw - SET_IN, L.field_y + 4));
    assert(!settings_ibeam(w, L.gx + SET_IN + 4, L.field_y - 1));
    assert(!settings_ibeam(w, L.gx + SET_IN + 4, L.field_y + 24));
    assert(!settings_ibeam(w, L.key_x, L.key_y));
    assert(!settings_ibeam(w, L.gx + SET_IN + 4, L.footer_y + 4));
    g_pop = POP_RES;
    assert(!settings_ibeam(w, L.gx + SET_IN + 4, L.field_y + 4));
    g_pop = POP_NONE;
    g_hit = HIT_KEYTEST;
    test_ui.tracking = UI_TRACK_BTN;
    test_ui.track_win = 0;
    assert(settings_ibeam(w, L.gx, L.field_y + 30));
    g_hit = HIT_NONE;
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
    w->capture_key = settings_capture_key;
    g_page = PAGE_KEYBOARD;
    g_focus = HIT_KEYTEST;
    g_pop = POP_NONE;
    ui_field_set(g_keytext, &g_keyfield, "Repeat test", 0);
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
test_plain_field(void)
{
    UiTextField f;
    char text[64];
    int i;

    memset(&f, 0, sizeof(f));
    ui_field_set(text, &f, "", 0);
    assert(ui_field_key(text, &f, ' ', 0));
    assert(text[0] == '\0'); /* Name fields still reject a space. */
    f.maxlen = 50;
    for (i = 0; i < 20; i++) {
        assert(ui_field_key(text, &f, 'a', 0));
    }
    assert(strlen(text) == 20);
    assert(ui_field_key(text, &f, ' ', 0));
    assert(strlen(text) == 21);
}

int
main(void)
{
    test_preferences();
    test_repeat_and_blink();
    test_pages();
    test_plain_field();
    test_page_defaults();
    test_keyboard_field_shortcuts();
    test_keyboard_field_cursor();
    puts("Settings: preferences, timing, page geometry, focus, text field, page defaults, shortcut routing, and field cursor passed");
    return 0;
}
