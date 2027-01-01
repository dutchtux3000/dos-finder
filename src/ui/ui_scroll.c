#include "ui/finderui.h"
#include "ui/input_backend.h"
#include "platform/plat.h"
#include <mgrxkeys.h>

/* 1 up, 2 down, 3 left, 4 right. The button stays black until mouse-up.
 * live is 1 while another step can still move the content. */
static int g_arrow_dir;
static int g_arrow_win;
static int g_arrow_live;
static long g_arrow_next;
/* Thumb drag that has not moved the content yet. */
static int g_hold;
static int g_hold_win;
static int g_hold_vert;
static int g_hold_pos;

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
    scroll = plat_clamp_int(scroll, 0, maxs);
    range = track - thumb;
    return (int)(((long long)scroll * range) / (long)maxs);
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
ui_draw_vscroll(int x, int y, int h, int scroll, int visible, int content, int pressed)
{
    ui_draw_window_vscroll(NULL, x, y, h, scroll, visible, content, pressed);
}

/* Extend only the painted borders to adjacent rules. Track lengths and
 * button hit areas stay inside the window. */
void
ui_draw_window_vscroll(const UiWindow *w, int x, int y, int h, int scroll, int visible,
                       int content, int pressed)
{
    int track, thumb, pos;
    int right = x + UI_SCROLL_W - 1, top = y, bottom = y + h - 1;
    GrColor up, dn;

    if (h < 2) {
        return;
    }
    if (w) {
        int frame = w->y + w->h - 1;

        right = w->x + w->w - 1;
        if (y == w->y + UI_FRAME + UI_TITLEBAR_H) {
            top--;
        }
        if (y + h == frame || (w->has_grow && y + h == frame - UI_GROWBOX)) {
            bottom++;
        }
    }
    GrBox(x, top, right, bottom, GrBlack());
    ui_fill_white(x + 1, top + 1, right - 1, bottom - 1);
    if (h < 2 * UI_ARROW) {
        return;
    }
    fill_arrow(x, top, right, y + UI_ARROW - 1, pressed == 1, &up);
    fill_arrow(x, y + h - UI_ARROW, right, bottom, pressed == 2, &dn);
    /* up caret: peak at top */
    GrLine(x + UI_SCROLL_W / 2, y + 4, x + 4, y + UI_ARROW - 5, up);
    GrLine(x + UI_SCROLL_W / 2, y + 4, x + UI_SCROLL_W - 5, y + UI_ARROW - 5, up);
    GrLine(x + 4, y + UI_ARROW - 5, x + UI_SCROLL_W - 5, y + UI_ARROW - 5, up);
    /* down caret: peak at bottom */
    GrLine(x + UI_SCROLL_W / 2, y + h - 5, x + 4, y + h - UI_ARROW + 4, dn);
    GrLine(x + UI_SCROLL_W / 2, y + h - 5, x + UI_SCROLL_W - 5, y + h - UI_ARROW + 4,
           dn);
    GrLine(x + 4, y + h - UI_ARROW + 4, x + UI_SCROLL_W - 5, y + h - UI_ARROW + 4, dn);

    track = h - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, visible, content);
    if (thumb > 0) {
        ui_fill_scroll(x + 1, y + UI_ARROW, right - 1, y + h - UI_ARROW - 1);
        pos = ui_thumb_pos(track, thumb, scroll, visible, content);
        draw_thumb(x, y + UI_ARROW + pos - (pos == 0), right,
                   y + UI_ARROW + pos + thumb - 1 + (pos + thumb == track));
    }
}

void
ui_vscroll_rect(const UiWindow *w, int *x, int *y, int *h)
{
    int cx, cy, cw, ch;

    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    (void)cx;
    (void)cw;
    if (w->scroll_horizontal_only) {
        *x = -UI_SCROLL_W;
        *y = *h = 0;
        return;
    }
    *x = w->x + w->w - UI_FRAME - UI_SCROLL_W;
    /* The lower rule of an info strip or fixed header is the top edge. */
    if (w->has_info || w->fixed_top > 0) {
        *y = cy - 1;
        *h = ch + 1;
    } else {
        *y = cy;
        *h = ch;
    }
    /* The grow box already sits under a footer that is at least as tall. */
    if (w->scroll_vertical_only && w->has_grow && w->fixed_bottom < UI_GROWBOX) {
        *h -= UI_GROWBOX - (w->fixed_bottom > 0 ? w->fixed_bottom : 0);
    }
}

static int
bar_scroll(const UiWindow *w, int vert, int real)
{
    UiState *ui;

    if (!g_hold || g_hold_vert != vert || w == NULL) {
        return real;
    }
    ui = ui_get();
    if ((int)(w - ui->windows) != g_hold_win) {
        return real;
    }
    return g_hold_pos;
}

void
ui_draw_growbox(const UiWindow *w)
{
    int gx, gy;

    if (w == NULL || !w->has_grow) {
        return;
    }
    gx = w->x + w->w - UI_FRAME - UI_GROWBOX;
    gy = w->y + w->h - UI_FRAME - UI_GROWBOX;
    ui_fill_white(gx, gy, gx + UI_GROWBOX, gy + UI_GROWBOX);
    GrBox(gx, gy, gx + UI_GROWBOX, gy + UI_GROWBOX, GrBlack());
    GrLine(gx + 4, gy + UI_GROWBOX - 3, gx + UI_GROWBOX - 3, gy + 4, GrBlack());
    GrLine(gx + 8, gy + UI_GROWBOX - 3, gx + UI_GROWBOX - 3, gy + 8, GrBlack());
}

/* The track can share a footer. Its width is independent of the body
 * width used to calculate the scroll range and thumb proportions. */
static int
horizontal_width(const UiWindow *w)
{
    return w->w - 2 * UI_FRAME - UI_SCROLL_W - w->footer_scroll_left;
}

void
ui_draw_scrollbars(UiWindow *w)
{
    int cx, cy, cw, ch;
    int vx, vy, vh;
    int hx, hy, hw, hh;
    int track, thumb, pos;

    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    ui_vscroll_rect(w, &vx, &vy, &vh);
    if (!w->scroll_horizontal_only) {
        int pressed;
        pressed = 0;
        if (arrow_on(w) && (g_arrow_dir == 1 || g_arrow_dir == 2)) {
            pressed = g_arrow_dir;
        }
        ui_draw_window_vscroll(w, vx, vy, vh, bar_scroll(w, 1, w->scroll_y), ch,
                               w->content_h, pressed);
    }

    if (w->scroll_vertical_only) {
        ui_draw_growbox(w);
        return;
    }

    hx = cx + w->footer_scroll_left;
    hy = w->y + w->h - UI_FRAME - UI_SCROLL_W;
    hw = horizontal_width(w);
    hh = UI_SCROLL_W;

    /* horizontal */
    {
        GrColor lc, rc;
        int left = w->footer_scroll_left ? hx : w->x;
        int right = hx + hw - 1 + (w->has_grow ? 1 : 0);
        int held = arrow_on(w);

        GrBox(left, hy, right, hy + hh, GrBlack());
        ui_fill_white(left + 1, hy + 1, right - 1, hy + hh - 1);
        fill_arrow(left, hy, hx + UI_ARROW - 1, hy + hh, held && g_arrow_dir == 3, &lc);
        fill_arrow(hx + hw - UI_ARROW, hy, right, hy + hh, held && g_arrow_dir == 4,
                   &rc);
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
            ui_fill_scroll(hx + UI_ARROW, hy + 1, hx + hw - UI_ARROW - 1, hy + hh - 1);
            pos = ui_thumb_pos(track, thumb, bar_scroll(w, 0, w->scroll_x), cw,
                               w->content_w);
            draw_thumb(hx + UI_ARROW + pos - (pos == 0), hy,
                       hx + UI_ARROW + pos + thumb - 1 + (pos + thumb == track),
                       hy + hh);
        }
    }

    ui_draw_growbox(w);
}

static void
clamp_scroll(UiWindow *w)
{
    int cx, cy, cw, ch;
    int maxs;
    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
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
vertical_page(UiWindow *w, int direction, int page)
{
    if (w->step_vertical) {
        w->step_vertical(w, direction, 1);
    } else {
        w->scroll_y += direction * page;
    }
}

static int
scroll_by_dir(UiWindow *w, int dir)
{
    int ox = w->scroll_x, oy = w->scroll_y;

    if (dir <= 2 && w->step_vertical) {
        return w->step_vertical(w, dir == 1 ? -1 : 1, 0);
    } else if (dir == 1) {
        w->scroll_y -= 16;
    } else if (dir == 2) {
        w->scroll_y += 16;
    } else if (dir == 3) {
        w->scroll_x -= 16;
    } else if (dir == 4) {
        w->scroll_x += 16;
    }
    clamp_scroll(w);
    return w->scroll_x != ox || w->scroll_y != oy;
}

int
ui_input_scroll_key(UiWindow *w, const UiInputEvent *ev)
{
    int cx, cy, cw, ch, page, x, y;

    if (ev->type != UI_INPUT_KEY || !ui_window_has_scroll(w)
        || (ev->modifiers & (GRKBS_CTRL | GRKBS_ALT))) {
        return 0;
    }
    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    page = ch > 32 ? ch - 16 : 16;
    x = w->scroll_x;
    y = w->scroll_y;
    switch (ev->key) {
    case GrKey_Up:
        scroll_by_dir(w, 1);
        break;
    case GrKey_Down:
        scroll_by_dir(w, 2);
        break;
    case GrKey_Left:
        if (w->scroll_vertical_only) return 0;
        scroll_by_dir(w, 3);
        break;
    case GrKey_Right:
        if (w->scroll_vertical_only) return 0;
        scroll_by_dir(w, 4);
        break;
    case GrKey_PageUp:
        vertical_page(w, -1, page);
        break;
    case GrKey_PageDown:
        vertical_page(w, +1, page);
        break;
    case GrKey_Home:
        w->scroll_x = w->scroll_y = 0;
        break;
    case GrKey_End:
        w->scroll_y = w->content_h;
        break;
    default:
        return 0;
    }
    clamp_scroll(w);
    if (x != w->scroll_x || y != w->scroll_y) {
        ui_invalidate_window(w);
    }
    return 1;
}

int
ui_scroll_key(UiWindow *w, GrEvent *ev)
{
    UiInputEvent input = ui_input_from_event(ev);

    return ui_input_scroll_key(w, &input);
}

static int
arrow_step(void)
{
    UiWindow *w;

    if (g_arrow_win < 0 || g_arrow_win >= UI_MAX_WINDOWS) {
        return 0;
    }
    w = &ui_get()->windows[g_arrow_win];
    if (!w->in_use) {
        g_arrow_dir = 0;
        g_arrow_live = 0;
        return 0;
    }
    return scroll_by_dir(w, g_arrow_dir);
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

static void
begin_hold(UiWindow *w, int vert)
{
    UiState *ui;

    if (ui_live_scroll()) {
        return;
    }
    if (!ui_window_has_scroll(w)) return;
    ui = ui_get();
    g_hold = 1;
    g_hold_win = (int)(w - ui->windows);
    g_hold_vert = vert;
    if (vert) {
        g_hold_pos = w->scroll_y;
    } else {
        g_hold_pos = w->scroll_x;
    }
}

static int
thumb_scroll(int mouse, int origin, int grab, int track, int thumb, int visible,
             int content, int *out)
{
    int range, maxs, pos;

    range = track - thumb;
    maxs = content - visible;
    if (range <= 0 || maxs <= 0 || thumb <= 0) {
        return 0;
    }
    pos = mouse - origin - grab;
    pos = plat_clamp_int(pos, 0, range);
    *out = plat_clamp_int((int)(((long long)pos * maxs) / (long)range), 0, maxs);
    return 1;
}

static void
inval_thumb_bar(UiWindow *w, int vert)
{
    int x, y, h, cx, cy, cw, ch;

    if (vert) {
        ui_vscroll_rect(w, &x, &y, &h);
        ui_invalidate(x, y, UI_SCROLL_W, h);
        return;
    }
    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    (void)ch;
    y = w->y + w->h - UI_FRAME - UI_SCROLL_W;
    ui_invalidate(cx, y, cw, UI_SCROLL_W);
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
    g_hold = 0;
    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    ui_vscroll_rect(w, &vx, &vy, &vh);
    (void)cy;
    hx = cx + w->footer_scroll_left;
    hy = w->y + w->h - UI_FRAME - UI_SCROLL_W;
    hw = horizontal_width(w);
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
            vertical_page(w, -1, page);
        } else if (thumb > 0 && my > vy + UI_ARROW + pos + thumb) {
            vertical_page(w, +1, page);
        } else {
            ui->tracking = UI_TRACK_SCROLL_V;
            ui->track_win = (int)(w - ui->windows);
            ui->track_wy = my - (vy + UI_ARROW + pos);
            begin_hold(w, 1);
        }
    } else if (w->scroll_vertical_only) {
        return;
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
            begin_hold(w, 0);
        }
    }
    clamp_scroll(w);
    if (!g_hold) {
        ui_invalidate_window(w);
    }
}

void
ui_scroll_move(int mx, int my)
{
    UiState *ui;
    UiWindow *w;
    int cx, cy, cw, ch;
    int vx, vy, vh;
    int track, thumb, pos;

    ui = ui_get();
    if (ui->track_win < 0 || ui->track_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &ui->windows[ui->track_win];
    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    (void)cy;
    if (ui->tracking == UI_TRACK_SCROLL_V) {
        ui_vscroll_rect(w, &vx, &vy, &vh);
        (void)vx;
        track = vh - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, ch, w->content_h);
        if (!thumb_scroll(my, vy + UI_ARROW, ui->track_wy, track, thumb, ch,
                          w->content_h, &pos)) {
            return;
        }
        if (g_hold) {
            if (pos != g_hold_pos) {
                g_hold_pos = pos;
                inval_thumb_bar(w, 1);
            }
            return;
        }
        w->scroll_y = pos;
    } else if (ui->tracking == UI_TRACK_SCROLL_H) {
        track = horizontal_width(w) - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, cw, w->content_w);
        if (!thumb_scroll(mx, cx + w->footer_scroll_left + UI_ARROW, ui->track_wx,
                          track, thumb, cw, w->content_w, &pos)) {
            return;
        }
        if (g_hold) {
            if (pos != g_hold_pos) {
                g_hold_pos = pos;
                inval_thumb_bar(w, 0);
            }
            return;
        }
        w->scroll_x = pos;
    }
    clamp_scroll(w);
    ui_invalidate_window(w);
}

void
ui_scroll_release(void)
{
    UiState *ui;
    UiWindow *w;
    int changed;

    ui = ui_get();
    if (g_hold && g_hold_win >= 0 && g_hold_win < UI_MAX_WINDOWS) {
        w = &ui->windows[g_hold_win];
        changed = 0;
        if (w->in_use && g_hold_vert && w->scroll_y != g_hold_pos) {
            w->scroll_y = g_hold_pos;
            changed = 1;
        } else if (w->in_use && !g_hold_vert && w->scroll_x != g_hold_pos) {
            w->scroll_x = g_hold_pos;
            changed = 1;
        }
        if (changed) {
            clamp_scroll(w);
            ui_invalidate_window(w);
        }
    }
    g_hold = 0;
    ui->tracking = UI_TRACK_NONE;
}
