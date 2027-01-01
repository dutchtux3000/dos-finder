#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/ui/ui_core.c"

static int checking, calls[UI_MAX_WINDOWS], pop_calls[UI_MAX_WINDOWS];
static GrColor colors[UI_MAX_WINDOWS], background;
static GrContext *reference;

static void
check_visible(UiWindow *w)
{
    UiWindow *upper;
    int i, x1, y1, x2, y2;

    if (!checking) return;
    GrGetClipBox(&x1, &y1, &x2, &y2);
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        upper = &g_ui.windows[i];
        if (!upper->in_use || upper->z <= w->z) continue;
        assert(!ui_damage_overlap(x1, y1, x2 - x1 + 1, y2 - y1 + 1, upper->x, upper->y,
                                  upper->w, upper->h));
        assert(!ui_damage_overlap(x1, y1, x2 - x1 + 1, y2 - y1 + 1,
                                  upper->x + UI_SHADOW, upper->y + UI_SHADOW, upper->w,
                                  upper->h));
    }
}

static void
content(UiWindow *w)
{
    int cx, cy, cw, ch, slot;
    slot = (int)(w - g_ui.windows);
    check_visible(w);
    if (checking) {
        calls[slot]++;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    GrFilledBox(cx, cy, cx + cw - 1, cy + ch - 1, colors[slot]);
}

static void
popup(UiWindow *w)
{
    check_visible(w);
    if (checking) {
        pop_calls[w - g_ui.windows]++;
    }
    /* A deliberately transparent popup verifies conservative occlusion. */
    GrBox(w->pop_x, w->pop_y, w->pop_x + w->pop_w - 1, w->pop_y + w->pop_h - 1,
          colors[w - g_ui.windows]);
}

static void
reset(void)
{
    memset(&g_ui, 0, sizeof(g_ui));
    g_ui.active_win = -1;
}

static UiWindow *
window(int slot, int x, int y, int w, int h)
{
    UiWindow *win;
    win = &g_ui.windows[slot];
    win->in_use = 1;
    win->z = slot;
    win->x = x;
    win->y = y;
    win->w = w;
    win->h = h;
    win->draw_content = content;
    strcpy(win->title, "Visibility");
    return win;
}

static void
compare(int x, int y, int w, int h)
{
    UiWindow *win;
    int i, z, px, py;

    checking = 0;
    GrSetContext(reference);
    ui_clip_reset();
    GrClearContext(background);
    ui_clip_push(x, y, x + w - 1, y + h - 1);
    /* Reference is the original back-to-front renderer, without occlusion. */
    for (z = 0; z < UI_MAX_WINDOWS; z++) {
        for (i = 0; i < UI_MAX_WINDOWS; i++) {
            win = &g_ui.windows[i];
            if (!win->in_use || win->z != z) continue;
            ui_draw_window_chrome(win, i == g_ui.active_win);
            if (win->pop_open && win->draw_popup && win->pop_w > 0 && win->pop_h > 0) {
                ui_clip_push(win->pop_x, win->pop_y,
                             win->pop_x + win->pop_w + UI_SHADOW - 1,
                             win->pop_y + win->pop_h + UI_SHADOW - 1);
                win->draw_popup(win);
                ui_clip_pop();
            }
        }
    }
    ui_clip_pop();
    GrSetContext(GrScreenContext());
    ui_clip_reset();
    GrClearScreen(background);
    memset(calls, 0, sizeof(calls));
    memset(pop_calls, 0, sizeof(pop_calls));
    checking = 1;
    ui_clip_push(x, y, x + w - 1, y + h - 1);
    ui_draw_windows_in(x, y, w, h);
    ui_clip_pop();
    checking = 0;
    for (py = 0; py < 480; py++) {
        for (px = 0; px < 640; px++) {
            assert(GrPixelC(reference, px, py) == GrPixelC(GrScreenContext(), px, py));
        }
    }
}

static void
check_popup_focus(void)
{
    const int x = 20, y = 24, width = 64;
    GrColor ring;
    int px;

    GrSetContext(reference);
    ui_clip_reset();
    GrClearContext(background);
    ui_draw_popup(x, y, width, UI_BTN_H, "", 0, 1);
    for (px = x - 1; px <= x + width; px++) {
        ring = (px + y - 2) & 1 ? GrWhite() : GrBlack();
        assert(GrPixelC(reference, px, y - 2) == ring);
        assert(GrPixelC(reference, px, y + UI_BTN_H + 1) != background);
        assert(GrPixelC(reference, px, y - 1) == background);
        assert(GrPixelC(reference, px, y + UI_BTN_H) == background);
        assert(GrPixelC(reference, px, y - 3) == background);
    }
    assert(GrPixelC(reference, x, y) == GrBlack());
    assert(GrPixelC(reference, x + 1, y + 1) == GrWhite());

    GrClearContext(background);
    ui_draw_popup_disabled(x, y, width, UI_BTN_H, "");
    assert(GrPixelC(reference, x + 1, y - 2) == background);
    ui_draw_button(x, y, width, UI_BTN_H, "", 0, 1);
    assert(GrPixelC(reference, x + width / 2, y - UI_DEFAULT_RING) == GrBlack());
}

/* Pattern 0 is AA/55, screen aligned. Ink where (x + y) is even. */
static void
check_desktop_cache(void)
{
    GrColor ink, bg, blue, poison;
    int x, y;

    GrSetContext(GrScreenContext());
    ui_clip_reset();
    patterns_set_desktop(15, 0);
    ink = icons_ega(0);
    bg = icons_ega(15);
    poison = GrAllocColor(1, 2, 3);
    GrFilledBox(0, 0, 31, 15, poison);
    ui_fill_desktop(0, 0, 31, 15);
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 32; x++) {
            assert(GrPixel(x, y) == (((x + y) & 1) ? bg : ink));
        }
    }
    /* The fill keeps the screen phase. It does not restart at the rect.
     * This mode is 16 bpp, so the picture cache stays unused. */
    GrFilledBox(10, 7, 20, 14, poison);
    ui_fill_desktop(10, 7, 20, 14);
    for (y = 7; y <= 14; y++) {
        for (x = 10; x <= 20; x++) {
            assert(GrPixel(x, y) == (((x + y) & 1) ? bg : ink));
        }
    }
    patterns_set_desktop(15, 1);
    ui_fill_desktop(0, 0, 7, 7);
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            assert(GrPixel(x, y) == bg);
        }
    }
    patterns_set_desktop(1, 0);
    blue = icons_ega(1);
    ui_fill_desktop(0, 0, 3, 3);
    assert(GrPixel(0, 0) == ink);
    assert(GrPixel(1, 0) == blue);
    patterns_set_desktop(15, 0);
}

int
main(void)
{
    UiWindow *win;
    int i, pass;

    GrSetDriver("memory gw 640 gh 480 nc 64K");
    assert(GrSetMode(GR_width_height_bpp_graphics, 640, 480, 16));
    check_desktop_cache();
    reference = GrCreateFrameContext(GrScreenFrameMode(), 640, 480, NULL, NULL);
    assert(reference);
    reference->gc_driver = GrScreenContext()->gc_driver;
    background = GrAllocColor(30, 40, 50);
    check_popup_focus();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        colors[i] = GrAllocColor(40 + i * 12, 200 - i * 10, 80 + i * 8);
    }
    reset();
    window(0, 20, 40, 150, 120);
    window(1, 20, 40, 150, 120);
    compare(0, 0, 640, 480);
    assert(calls[0] == 0 && calls[1] > 0);

    /* Two higher windows together hide the lower window. */
    reset();
    window(0, 20, 40, 150, 120);
    window(1, 20, 40, 75, 122);
    window(2, 95, 40, 77, 122);
    compare(0, 0, 640, 480);
    assert(calls[0] == 0);

    /* Exposed bands, an interior cover, and the shadow's empty corners. */
    reset();
    window(0, 20, 40, 200, 160);
    window(1, 70, 80, 60, 60);
    compare(0, 0, 640, 480);
    assert(calls[0] > 1);
    compare(130, 80, 2, 2);
    assert(calls[0] > 0); /* Above the shadow, right of the frame. */

    /* A hidden window can still have an exposed hanging popup. */
    reset();
    win = window(0, 20, 40, 150, 120);
    win->pop_open = 1;
    win->draw_popup = popup;
    win->pop_x = 30;
    win->pop_y = 145;
    win->pop_w = 100;
    win->pop_h = 60;
    window(1, 20, 40, 150, 120);
    compare(0, 0, 640, 480);
    assert(calls[0] == 0 && pop_calls[0] > 0);
    window(2, 20, 160, 150, 70);
    compare(0, 0, 640, 480);
    assert(pop_calls[0] == 0);

    /* A transparent upper popup must not suppress lower content. */
    reset();
    window(0, 20, 40, 200, 180);
    win = window(1, 240, 40, 100, 80);
    win->pop_open = 1;
    win->draw_popup = popup;
    win->pop_x = 50;
    win->pop_y = 90;
    win->pop_w = 80;
    win->pop_h = 50;
    compare(0, 0, 640, 480);
    assert(calls[0] > 0 && pop_calls[1] > 0);

    /* Move, close, focus, offscreen clipping, and fragmented full window stacks. */
    for (pass = 0; pass < 12; pass++) {
        reset();
        for (i = 0; i < UI_MAX_WINDOWS; i++) {
            win = window(i, (i * 37 + pass * 11) % 350 - 20,
                         20 + (i * 29 + pass * 7) % 170, 50 + (i * 17) % 130,
                         40 + (i * 23) % 120);
            win->z = (i * 7) % UI_MAX_WINDOWS;
        }
        g_ui.active_win = pass % 2 ? -1 : 7;
        if (pass > 5) {
            g_ui.windows[4].in_use = 0;
        }
        compare(pass % 2 ? 100 : 0, pass % 2 ? 80 : 0, pass % 2 ? 180 : 640,
                pass % 2 ? 120 : 480);
    }
    /* A window inside a higher body, including its shadow, adds no damage. */
    reset();
    ui_damage_reset(&g_dmg);
    g_ui.dirty = 0;
    window(0, 100, 80, 80, 60);
    win = window(1, 40, 40, 300, 200);
    g_ui.windows[0].z = 1;
    win->z = 2;
    ui_invalidate_window(&g_ui.windows[0]);
    assert(g_dmg.n == 0 && g_dmg.all == 0 && g_ui.dirty == 0);
    ui_invalidate_window(win);
    assert(g_ui.dirty == 1 && g_dmg.n == 1);

    /* Two higher windows can cover one lower window together. */
    reset();
    ui_damage_reset(&g_dmg);
    g_ui.dirty = 0;
    window(0, 20, 40, 200, 80);
    window(1, 20, 40, 110, 84);
    window(2, 120, 40, 102, 84);
    g_ui.windows[0].z = 1;
    g_ui.windows[1].z = 2;
    g_ui.windows[2].z = 3;
    ui_invalidate_window(&g_ui.windows[0]);
    assert(g_dmg.n == 0 && g_ui.dirty == 0);

    /* A window that sticks out still invalidates its whole rectangle. */
    reset();
    ui_damage_reset(&g_dmg);
    g_ui.dirty = 0;
    window(0, 300, 80, 80, 60);
    win = window(1, 40, 40, 300, 200);
    g_ui.windows[0].z = 1;
    win->z = 2;
    ui_invalidate_window(&g_ui.windows[0]);
    assert(g_ui.dirty == 1 && g_dmg.n == 1);
    assert(g_dmg.r[0].x == 300 && g_dmg.r[0].w == 80 + UI_SHADOW);

    GrSetContext(GrScreenContext());
    patterns_cache_drop();
    GrDestroyContext(reference);
    GrSetMode(GR_default_text);
    puts(
        "Window occlusion: hidden callbacks skipped, exposed clips and reference pixels passed");
    return 0;
}
