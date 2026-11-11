#include "help/topics.h"
/* Modeless volume controls. Hardware policy stays in the platform layer. */
#include <string.h>
#include <mgrxkeys.h>
#include "app/prefs.h"
#include "platform/plat.h"
#include "sound/mixer.h"
#include "sound/volume.h"
#include "ui/finderui.h"

#define MIX_W 240
#define MIX_TRACK_W 20
#define MIX_TRACK_H 120
#define MIX_H (UI_FRAME * 2 + UI_TITLEBAR_H + 68 + MIX_TRACK_H)
#define MIX_THUMB 11

static const char *g_names[4] = { "Master", "PCM", "MIDI", "CD" };
static int g_focus;
static int g_focus_mute;
static int g_check_down = -1;
static int g_drag = -1;
static int g_port_failed;
static int g_save_alerted;

static void draw_mixer(UiWindow *w);

static int
level_get(const FinderPrefs *p, int row)
{
    switch (row) {
    case 0: return p->volmaster;
    case 1: return p->volpcm;
    case 2: return p->volmidi;
    default: return p->volcd;
    }
}

static int
mute_get(const FinderPrefs *p, int row)
{
    switch (row) {
    case 0: return p->mutemaster;
    case 1: return p->mutepcm;
    case 2: return p->mutemidi;
    default: return p->mutecd;
    }
}

static void
apply_channel(const FinderPrefs *p, int row)
{
    if (plat_mixer_set(row, level_get(p, row), mute_get(p, row)) < 0) {
        g_port_failed = 1;
    }
}

static void
mute_toggle(int row)
{
    FinderPrefs p;

    prefs_get(&p);
    switch (row) {
    case 0: p.mutemaster = !p.mutemaster; break;
    case 1: p.mutepcm = !p.mutepcm; break;
    case 2: p.mutemidi = !p.mutemidi; break;
    default: p.mutecd = !p.mutecd; break;
    }
    prefs_set(&p);
    apply_channel(&p, row);
}

static void
level_set(int row, int level)
{
    FinderPrefs p;

    prefs_get(&p);
    level = snd_volume_clamp(level);
    switch (row) {
    case 0: p.volmaster = level; break;
    case 1: p.volpcm = level; break;
    case 2: p.volmidi = level; break;
    default: p.volcd = level; break;
    }
    prefs_set(&p);
    apply_channel(&p, row);
}

void
mixer_apply_startup(void)
{
    FinderPrefs p;
    int i, failed;

    prefs_get(&p);
    failed = 0;
    for (i = 0; i < 4; i++) {
        if (plat_mixer_set(i, level_get(&p, i), mute_get(&p, i)) < 0) failed = 1;
    }
    plat_log("mixer startup: Master=%d/%d PCM=%d/%d MIDI=%d/%d CD=%d/%d (level/mute)%s",
             p.volmaster, p.mutemaster, p.volpcm, p.mutepcm,
             p.volmidi, p.mutemidi, p.volcd, p.mutecd,
             failed ? " port write failed" : "");
}

static int
find_mixer(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].draw_content == draw_mixer) {
            return i;
        }
    }
    return -1;
}

int
mixer_is_front(void)
{
    int i;

    i = find_mixer();
    return i >= 0 && ui_get()->active_win == i;
}

static void
slider_rect(const UiWindow *w, int row, int *x, int *y, int *height)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)ch;
    *x = cx + (2 * row + 1) * cw / 8 - MIX_TRACK_W / 2;
    *y = cy + 12;
    *height = MIX_TRACK_H;
}

static void
mute_rect(const UiWindow *w, int row, int *x, int *y)
{
    int sx, sy, height;

    slider_rect(w, row, &sx, &sy, &height);
    *x = sx + MIX_TRACK_W / 2 - 25;
    *y = sy + height + 32;
}

static int
hit_mute(const UiWindow *w, int row, int mx, int my)
{
    int x, y;

    mute_rect(w, row, &x, &y);
    return ui_in_rect(mx, my, x, y - 1, 50, 14);
}

static void
draw_mixer(UiWindow *w)
{
    FinderPrefs p;
    int i, x, y, height, ty, label_w, bx, by;
    int cx, cy, cw, ch;

    prefs_get(&p);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    for (i = 1; i < 4; i++) {
        x = cx + i * cw / 4;
        GrLine(x, cy + 12, x, cy + ch - 13, GrBlack());
    }
    for (i = 0; i < 4; i++) {
        slider_rect(w, i, &x, &y, &height);
        label_w = (int)strlen(g_names[i]) * 8;
        ui_text_font(&GrFont_PC8x8, x + MIX_TRACK_W / 2 - label_w / 2,
                     y + height + 12, g_names[i], GrBlack(), GrWhite());
        GrLine(x + 10, y, x + 10, y + height - 1, GrBlack());
        ty = y + (31 - level_get(&p, i)) * (height - MIX_THUMB) / 31;
        ui_fill_white(x + 2, ty, x + 17, ty + MIX_THUMB - 1);
        GrBox(x + 2, ty, x + 17, ty + MIX_THUMB - 1, GrBlack());
        if (i == g_focus && !g_focus_mute && mixer_is_front()) {
            GrBox(x - 2, y - 4, x + MIX_TRACK_W + 1, y + height + 3, GrBlack());
            GrBox(x - 1, y - 3, x + MIX_TRACK_W, y + height + 2, GrBlack());
        }
        mute_rect(w, i, &bx, &by);
        ui_fill_white(bx, by, bx + 11, by + 11);
        GrBox(bx, by, bx + 11, by + 11, GrBlack());
        if (mute_get(&p, i)) {
            GrLine(bx + 2, by + 2, bx + 9, by + 9, GrBlack());
            GrLine(bx + 9, by + 2, bx + 2, by + 9, GrBlack());
        }
        ui_text(bx + 18, by - 1, "Mute", GrBlack(), GrWhite());
        if (i == g_focus && g_focus_mute && mixer_is_front()) {
            GrBox(bx - 4, by - 5, bx + 53, by + 16, GrBlack());
            GrBox(bx - 3, by - 4, bx + 52, by + 15, GrBlack());
        }
    }
}

static void
commit_level(int row)
{
    FinderPrefs p;
    int failed;

    prefs_get(&p);
    plat_log("mixer %s: level=%d mute=%d%s", g_names[row],
             level_get(&p, row), mute_get(&p, row),
             g_port_failed ? " port write failed" : "");
    g_port_failed = 0;
    failed = prefs_save() != 0;
    if (failed && !g_save_alerted) {
        g_save_alerted = 1;
        ui_error("Cannot save Finder settings.");
    }
    if (!failed) g_save_alerted = 0;
}

static void
move_thumb(UiWindow *w, int my)
{
    int x, y, height, pos, span;

    slider_rect(w, g_drag, &x, &y, &height);
    span = height - MIX_THUMB;
    pos = plat_clamp_int(my - y - MIX_THUMB / 2, 0, span);
    level_set(g_drag, 31 - (pos * 31 + span / 2) / span);
    ui_invalidate_window(w);
}

static int
mixer_close(UiWindow *w)
{
    int row;

    (void)w;
    row = g_drag;
    g_drag = -1;
    g_check_down = -1;
    if (row >= 0) commit_level(row);
    return 1;
}

static int
mixer_event(UiWindow *w, GrEvent *ev)
{
    FinderPrefs p;
    UiState *ui;
    long key;
    int row, x, y, height, value;

    if (ev->type == GREV_KEY) {
        key = ev->p1;
        if (key == GrKey_Escape || key == 27) {
            mixer_close(w);
            ui_window_destroy((int)(w - ui_get()->windows));
        } else if (key == GrKey_Tab || key == GrKey_BackTab) {
            if (key == GrKey_Tab) {
                if (g_focus_mute) g_focus = (g_focus + 1) % 4;
            } else {
                if (!g_focus_mute) g_focus = (g_focus + 3) % 4;
            }
            g_focus_mute = !g_focus_mute;
        } else if (key == ' ' || (g_focus_mute && key == GrKey_Return)) {
            mute_toggle(g_focus);
            commit_level(g_focus);
        } else if (key == GrKey_Left || key == GrKey_Right) {
            g_focus = (g_focus + (key == GrKey_Left ? 3 : 1)) % 4;
        } else if (key == GrKey_Up || key == GrKey_Down
                   || key == GrKey_Home || key == GrKey_End) {
            if (g_focus_mute) return 1;
            prefs_get(&p);
            value = level_get(&p, g_focus);
            if (key == GrKey_Down) value--;
            if (key == GrKey_Up) value++;
            if (key == GrKey_Home) value = 0;
            if (key == GrKey_End) value = 31;
            level_set(g_focus, value);
            commit_level(g_focus);
        } else {
            return 0;
        }
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        for (row = 0; row < 4; row++) {
            if (hit_mute(w, row, (int)ev->p2, (int)ev->p3)) {
                g_focus = row;
                g_focus_mute = 1;
                g_check_down = row;
                ui = ui_get();
                ui->tracking = UI_TRACK_BTN;
                ui->track_win = (int)(w - ui->windows);
                ui_invalidate_window(w);
                return 1;
            }
            slider_rect(w, row, &x, &y, &height);
            if (!ui_in_rect((int)ev->p2, (int)ev->p3, x, y, MIX_TRACK_W, height)) continue;
            g_focus = row;
            g_focus_mute = 0;
            g_drag = row;
            g_port_failed = 0;
            ui = ui_get();
            ui->tracking = UI_TRACK_BTN;
            ui->track_win = (int)(w - ui->windows);
            move_thumb(w, (int)ev->p3);
            return 1;
        }
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED
        && g_check_down >= 0) {
        row = g_check_down;
        g_check_down = -1;
        if (hit_mute(w, row, (int)ev->p2, (int)ev->p3)) {
            mute_toggle(row);
            commit_level(row);
        }
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type == GREV_MMOVE && g_check_down >= 0) return 1;
    if (ev->type == GREV_MMOVE && g_drag >= 0) {
        move_thumb(w, (int)ev->p3);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED && g_drag >= 0) {
        move_thumb(w, (int)ev->p3);
        row = g_drag;
        g_drag = -1;
        commit_level(row);
        return 1;
    }
    return 0;
}

void
mixer_show(void)
{
    UiWindow *w;
    int i;

    i = find_mixer();
    if (i >= 0) {
        ui_window_raise(i);
        return;
    }
    i = ui_window_create(UI_WK_DIALOG, "Sound mixer", (UI_SCREEN_W - MIX_W) / 2,
                          (UI_SCREEN_H - MIX_H) / 2, MIX_W, MIX_H);
    if (i < 0) return;
    w = &ui_get()->windows[i];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = MIX_W;
    w->min_h = MIX_H;
    w->help_topic = HELP_MIXER;
    w->draw_content = draw_mixer;
    w->event_content = mixer_event;
    w->close_query = mixer_close;
    g_focus = 0;
    g_focus_mute = 0;
    g_check_down = -1;
    g_drag = -1;
    g_port_failed = 0;
    g_save_alerted = 0;
    ui_invalidate_window(w);
}
