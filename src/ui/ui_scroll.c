#include "ui/finderui.h"
#include "platform/plat.h"

/* 1 up, 2 down, 3 left, 4 right. The button stays black until mouse-up.
 * live is 1 while another step can still move the content. */
static int g_arrow_dir;
static int g_arrow_win;
static int g_arrow_live;
static long g_arrow_next;

static int
arrow_on(const UiWindow *w)
{
    UiState *ui;

    if (g_arrow_dir == 0 || w == NULL) {
        return 0;
    }
    ui = ui_get();
    if (g_arrow_win < 0 || g_arrow_win >= UI_MAX_WINDOWS) {
        return 0;
    }
    return w == &ui->windows[g_arrow_win];
}

int
ui_thumb_len(int track, int visible, int content)
{
    int t;
    if (content <= 0 || visible <= 0 || track <= 0) {
        return 0;
    }
    if (content <= visible) {
        return 0;
    }
    t = (int)(((long)track * (long)visible) / (long)content);
    if (t < UI_SCROLL_THUMB_MIN) {
        t = UI_SCROLL_THUMB_MIN;
    }
    if (t > track) {
        t = track;
    }
    return t;
}

int
ui_thumb_pos(int track, int thumb, int scroll, int visible, int content)
{
    int maxs, range;
    maxs = content - visible;
    if (maxs <= 0 || track <= thumb) {
        return 0;
    }
    range = track - thumb;
    return (int)(((long)scroll * (long)range) / (long)maxs);
}

/* White block with a 1 px black border (System 7 thumb). */
static void
draw_thumb(int x1, int y1, int x2, int y2)
{
    if (x2 < x1 || y2 < y1) {
        return;
    }
    ui_fill_white(x1, y1, x2, y2);
    GrBox(x1, y1, x2, y2, GrBlack());
}

static void
fill_arrow(int x1, int y1, int x2, int y2, int down, GrColor *ink)
{
    if (down) {
        ui_fill_black(x1, y1, x2, y2);
        *ink = GrWhite();
    } else {
        GrBox(x1, y1, x2, y2, GrBlack());
        *ink = GrBlack();
    }
}

void
ui_draw_vscroll(int x, int y, int h, int scroll, int visible, int content,
                int pressed)
{
    int track, thumb, pos;
    GrColor up, dn;

    if (h < 2) {
        return;
    }
    GrBox(x, y, x + UI_SCROLL_W - 1, y + h - 1, GrBlack());
    ui_fill_white(x + 1, y + 1, x + UI_SCROLL_W - 2, y + h - 2);
    if (h < 2 * UI_ARROW) {
        return;
    }
    fill_arrow(x, y, x + UI_SCROLL_W - 1, y + UI_ARROW - 1, pressed == 1, &up);
    fill_arrow(x, y + h - UI_ARROW, x + UI_SCROLL_W - 1, y + h - 1,
               pressed == 2, &dn);
    /* up caret: peak at top */
    GrLine(x + UI_SCROLL_W / 2, y + 4, x + 4, y + UI_ARROW - 5, up);
    GrLine(x + UI_SCROLL_W / 2, y + 4, x + UI_SCROLL_W - 5, y + UI_ARROW - 5, up);
    GrLine(x + 4, y + UI_ARROW - 5, x + UI_SCROLL_W - 5, y + UI_ARROW - 5, up);
    /* down caret: peak at bottom */
    GrLine(x + UI_SCROLL_W / 2, y + h - 5, x + 4, y + h - UI_ARROW + 4, dn);
    GrLine(x + UI_SCROLL_W / 2, y + h - 5, x + UI_SCROLL_W - 5, y + h - UI_ARROW + 4, dn);
    GrLine(x + 4, y + h - UI_ARROW + 4, x + UI_SCROLL_W - 5, y + h - UI_ARROW + 4, dn);

    track = h - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, visible, content);
    if (thumb > 0) {
        ui_fill_scroll(x + 1, y + UI_ARROW, x + UI_SCROLL_W - 2, y + h - UI_ARROW - 1);
        pos = ui_thumb_pos(track, thumb, scroll, visible, content);
        draw_thumb(x + 1, y + UI_ARROW + pos,
                   x + UI_SCROLL_W - 2, y + UI_ARROW + pos + thumb - 1);
    }
}

void
ui_vscroll_rect(const UiWindow *w, int *x, int *y, int *h)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cx;
    (void)cw;
    *x = w->x + w->w - UI_FRAME - UI_SCROLL_W;
    /* Folder windows: the lower info rule is this bar's top edge. */
    if (w->has_info) {
        *y = cy - 1;
        *h = ch + 1;
    } else {
        *y = cy;
        *h = ch;
    }
}

void
ui_draw_scrollbars(UiWindow *w)
{
    int cx, cy, cw, ch;
    int vx, vy, vh;
    int hx, hy, hw, hh;
    int track, thumb, pos;
    int gx, gy;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    ui_vscroll_rect(w, &vx, &vy, &vh);
    {
        int pressed;
        pressed = 0;
        if (arrow_on(w) && (g_arrow_dir == 1 || g_arrow_dir == 2)) {
            pressed = g_arrow_dir;
        }
        ui_draw_vscroll(vx, vy, vh, w->scroll_y, ch, w->content_h, pressed);
    }

    hx = cx;
    hy = w->y + w->h - UI_FRAME - UI_SCROLL_W;
    hw = cw;
    hh = UI_SCROLL_W;

    /* horizontal */
    {
        GrColor lc, rc;
        int held;
        held = arrow_on(w);
        GrBox(hx, hy, hx + hw - 1, hy + hh - 1, GrBlack());
        ui_fill_white(hx + 1, hy + 1, hx + hw - 2, hy + hh - 2);
        fill_arrow(hx, hy, hx + UI_ARROW - 1, hy + hh - 1, held && g_arrow_dir == 3, &lc);
        fill_arrow(hx + hw - UI_ARROW, hy, hx + hw - 1, hy + hh - 1,
                   held && g_arrow_dir == 4, &rc);
        GrLine(hx + 4, hy + hh / 2, hx + UI_ARROW - 5, hy + 4, lc);
        GrLine(hx + 4, hy + hh / 2, hx + UI_ARROW - 5, hy + hh - 5, lc);
        GrLine(hx + UI_ARROW - 5, hy + 4, hx + UI_ARROW - 5, hy + hh - 5, lc);
        GrLine(hx + hw - 4, hy + hh / 2, hx + hw - UI_ARROW + 4, hy + 4, rc);
        GrLine(hx + hw - 4, hy + hh / 2, hx + hw - UI_ARROW + 4, hy + hh - 5, rc);
        GrLine(hx + hw - UI_ARROW + 4, hy + 4, hx + hw - UI_ARROW + 4, hy + hh - 5, rc);
    }

    track = hw - 2 * UI_ARROW;
    if (track > 0) {
        thumb = ui_thumb_len(track, cw, w->content_w);
        if (thumb > 0) {
            ui_fill_scroll(hx + UI_ARROW, hy + 1, hx + hw - UI_ARROW - 1, hy + hh - 2);
            pos = ui_thumb_pos(track, thumb, w->scroll_x, cw, w->content_w);
            draw_thumb(hx + UI_ARROW + pos, hy + 1,
                       hx + UI_ARROW + pos + thumb - 1, hy + hh - 2);
        }
    }

    gx = w->x + w->w - UI_FRAME - UI_GROWBOX;
    gy = w->y + w->h - UI_FRAME - UI_GROWBOX;
    ui_fill_white(gx, gy, gx + UI_GROWBOX - 1, gy + UI_GROWBOX - 1);
    GrBox(gx, gy, gx + UI_GROWBOX - 1, gy + UI_GROWBOX - 1, GrBlack());
    GrLine(gx + 4, gy + UI_GROWBOX - 3, gx + UI_GROWBOX - 3, gy + 4, GrBlack());
    GrLine(gx + 8, gy + UI_GROWBOX - 3, gx + UI_GROWBOX - 3, gy + 8, GrBlack());
}

static void
clamp_scroll(UiWindow *w)
{
    int cx, cy, cw, ch;
    int maxs;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    maxs = w->content_h - ch;
    if (maxs < 0) {
        maxs = 0;
    }
    w->scroll_y = plat_clamp_int(w->scroll_y, 0, maxs);
    maxs = w->content_w - cw;
    if (maxs < 0) {
        maxs = 0;
    }
    w->scroll_x = plat_clamp_int(w->scroll_x, 0, maxs);
}

static void
scroll_by_dir(UiWindow *w, int dir)
{
    if (dir == 1) {
        w->scroll_y -= 16;
    } else if (dir == 2) {
        w->scroll_y += 16;
    } else if (dir == 3) {
        w->scroll_x -= 16;
    } else if (dir == 4) {
        w->scroll_x += 16;
    }
    clamp_scroll(w);
}

static int
arrow_step(void)
{
    UiWindow *w;
    int ox, oy;

    if (g_arrow_win < 0 || g_arrow_win >= UI_MAX_WINDOWS) {
        return 0;
    }
    w = &ui_get()->windows[g_arrow_win];
    if (!w->in_use) {
        g_arrow_dir = 0;
        g_arrow_live = 0;
        return 0;
    }
    ox = w->scroll_x;
    oy = w->scroll_y;
    scroll_by_dir(w, g_arrow_dir);
    return w->scroll_x != ox || w->scroll_y != oy;
}

static void
arm_arrow(UiWindow *w, int dir)
{
    UiState *ui;

    ui = ui_get();
    g_arrow_dir = dir;
    g_arrow_win = (int)(w - ui->windows);
    if (arrow_step()) {
        g_arrow_live = 1;
        g_arrow_next = (long)GrMsecTime() + UI_SCROLL_ARROW_DELAY;
    } else {
        g_arrow_live = 0;
    }
}

void
ui_scroll_arrow_up(void)
{
    if (g_arrow_dir == 0) {
        return;
    }
    g_arrow_dir = 0;
    g_arrow_live = 0;
    if (g_arrow_win >= 0 && g_arrow_win < UI_MAX_WINDOWS) {
        ui_invalidate_window(&ui_get()->windows[g_arrow_win]);
    }
}

long
ui_scroll_repeat_ms(void)
{
    if (!g_arrow_live) {
        return -1;
    }
    return g_arrow_next;
}

void
ui_scroll_repeat_tick(void)
{
    if (!g_arrow_live) {
        return;
    }
    if ((long)(GrMsecTime() - (unsigned long)g_arrow_next) < 0) {
        return;
    }
    if (!arrow_step()) {
        g_arrow_live = 0;
        return;
    }
    g_arrow_next = (long)GrMsecTime() + UI_SCROLL_ARROW_REPEAT;
    if (g_arrow_win >= 0 && g_arrow_win < UI_MAX_WINDOWS) {
        ui_invalidate_window(&ui_get()->windows[g_arrow_win]);
    }
}

void
ui_scroll_press(UiWindow *w, int mx, int my)
{
    UiState *ui;
    int cx, cy, cw, ch;
    int vx, vy, vh;
    int hx, hy, hw;
    int track, thumb, pos;
    int page;

    ui = ui_get();
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    ui_vscroll_rect(w, &vx, &vy, &vh);
    (void)cy;
    hx = cx;
    hy = w->y + w->h - UI_FRAME - UI_SCROLL_W;
    hw = cw;
    page = ch - 16;
    if (page < 16) {
        page = 16;
    }

    if (ui_in_rect(mx, my, vx, vy, UI_SCROLL_W, UI_ARROW)) {
        arm_arrow(w, 1);
    } else if (ui_in_rect(mx, my, vx, vy + vh - UI_ARROW, UI_SCROLL_W, UI_ARROW)) {
        arm_arrow(w, 2);
    } else if (ui_in_rect(mx, my, vx, vy + UI_ARROW, UI_SCROLL_W, vh - 2 * UI_ARROW)) {
        track = vh - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, ch, w->content_h);
        pos = ui_thumb_pos(track, thumb, w->scroll_y, ch, w->content_h);
        if (thumb > 0 && my < vy + UI_ARROW + pos) {
            w->scroll_y -= page;
        } else if (thumb > 0 && my > vy + UI_ARROW + pos + thumb) {
            w->scroll_y += page;
        } else {
            ui->tracking = UI_TRACK_SCROLL_V;
            ui->track_win = (int)(w - ui->windows);
            ui->track_wy = my - (vy + UI_ARROW + pos);
        }
    } else if (ui_in_rect(mx, my, hx, hy, UI_ARROW, UI_SCROLL_W)) {
        arm_arrow(w, 3);
    } else if (ui_in_rect(mx, my, hx + hw - UI_ARROW, hy, UI_ARROW, UI_SCROLL_W)) {
        arm_arrow(w, 4);
    } else if (ui_in_rect(mx, my, hx + UI_ARROW, hy, hw - 2 * UI_ARROW, UI_SCROLL_W)) {
        track = hw - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, cw, w->content_w);
        pos = ui_thumb_pos(track, thumb, w->scroll_x, cw, w->content_w);
        if (thumb > 0 && mx < hx + UI_ARROW + pos) {
            w->scroll_x -= (cw - 16);
        } else if (thumb > 0 && mx > hx + UI_ARROW + pos + thumb) {
            w->scroll_x += (cw - 16);
        } else {
            ui->tracking = UI_TRACK_SCROLL_H;
            ui->track_win = (int)(w - ui->windows);
            ui->track_wx = mx - (hx + UI_ARROW + pos);
        }
    }
    clamp_scroll(w);
    ui_invalidate_window(w);
}

void
ui_scroll_move(int mx, int my)
{
    UiState *ui;
    UiWindow *w;
    int cx, cy, cw, ch;
    int vx, vy, vh;
    int track, thumb, range, maxs, pos;

    ui = ui_get();
    if (ui->track_win < 0 || ui->track_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &ui->windows[ui->track_win];
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    if (ui->tracking == UI_TRACK_SCROLL_V) {
        ui_vscroll_rect(w, &vx, &vy, &vh);
        (void)vx;
        track = vh - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, ch, w->content_h);
        range = track - thumb;
        maxs = w->content_h - ch;
        if (range > 0 && maxs > 0 && thumb > 0) {
            pos = my - (vy + UI_ARROW) - ui->track_wy;
            pos = plat_clamp_int(pos, 0, range);
            w->scroll_y = (int)(((long)pos * (long)maxs) / (long)range);
        }
    } else if (ui->tracking == UI_TRACK_SCROLL_H) {
        track = cw - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, cw, w->content_w);
        range = track - thumb;
        maxs = w->content_w - cw;
        if (range > 0 && maxs > 0 && thumb > 0) {
            pos = mx - (cx + UI_ARROW) - ui->track_wx;
            pos = plat_clamp_int(pos, 0, range);
            w->scroll_x = (int)(((long)pos * (long)maxs) / (long)range);
        }
    }
    clamp_scroll(w);
    ui_invalidate_window(w);
}

void
ui_scroll_release(void)
{
    UiState *ui;
    ui = ui_get();
    if (ui->track_win >= 0 && ui->track_win < UI_MAX_WINDOWS) {
        ui_invalidate_window(&ui->windows[ui->track_win]);
    }
    ui->tracking = UI_TRACK_NONE;
}
