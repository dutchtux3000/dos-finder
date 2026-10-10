#include "ui/finderui.h"
#include "platform/plat.h"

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

void
ui_draw_vscroll(int x, int y, int h, int scroll, int visible, int content)
{
    int track, thumb, pos;

    if (h < 2) {
        return;
    }
    GrBox(x, y, x + UI_SCROLL_W - 1, y + h - 1, GrBlack());
    ui_fill_white(x + 1, y + 1, x + UI_SCROLL_W - 2, y + h - 2);
    if (h < 2 * UI_ARROW) {
        return;
    }
    GrBox(x, y, x + UI_SCROLL_W - 1, y + UI_ARROW - 1, GrBlack());
    GrBox(x, y + h - UI_ARROW, x + UI_SCROLL_W - 1, y + h - 1, GrBlack());
    /* up caret: peak at top */
    GrLine(x + UI_SCROLL_W / 2, y + 4, x + 4, y + UI_ARROW - 5, GrBlack());
    GrLine(x + UI_SCROLL_W / 2, y + 4, x + UI_SCROLL_W - 5, y + UI_ARROW - 5, GrBlack());
    GrLine(x + 4, y + UI_ARROW - 5, x + UI_SCROLL_W - 5, y + UI_ARROW - 5, GrBlack());
    /* down caret: peak at bottom */
    GrLine(x + UI_SCROLL_W / 2, y + h - 5, x + 4, y + h - UI_ARROW + 4, GrBlack());
    GrLine(x + UI_SCROLL_W / 2, y + h - 5, x + UI_SCROLL_W - 5, y + h - UI_ARROW + 4, GrBlack());
    GrLine(x + 4, y + h - UI_ARROW + 4, x + UI_SCROLL_W - 5, y + h - UI_ARROW + 4, GrBlack());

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
    ui_draw_vscroll(vx, vy, vh, w->scroll_y, ch, w->content_h);

    hx = cx;
    hy = w->y + w->h - UI_FRAME - UI_SCROLL_W;
    hw = cw;
    hh = UI_SCROLL_W;

    /* horizontal */
    GrBox(hx, hy, hx + hw - 1, hy + hh - 1, GrBlack());
    ui_fill_white(hx + 1, hy + 1, hx + hw - 2, hy + hh - 2);
    GrBox(hx, hy, hx + UI_ARROW - 1, hy + hh - 1, GrBlack());
    GrBox(hx + hw - UI_ARROW, hy, hx + hw - 1, hy + hh - 1, GrBlack());
    GrLine(hx + 4, hy + hh / 2, hx + UI_ARROW - 5, hy + 4, GrBlack());
    GrLine(hx + 4, hy + hh / 2, hx + UI_ARROW - 5, hy + hh - 5, GrBlack());
    GrLine(hx + UI_ARROW - 5, hy + 4, hx + UI_ARROW - 5, hy + hh - 5, GrBlack());
    GrLine(hx + hw - 4, hy + hh / 2, hx + hw - UI_ARROW + 4, hy + 4, GrBlack());
    GrLine(hx + hw - 4, hy + hh / 2, hx + hw - UI_ARROW + 4, hy + hh - 5, GrBlack());
    GrLine(hx + hw - UI_ARROW + 4, hy + 4, hx + hw - UI_ARROW + 4, hy + hh - 5, GrBlack());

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
        w->scroll_y -= 16;
    } else if (ui_in_rect(mx, my, vx, vy + vh - UI_ARROW, UI_SCROLL_W, UI_ARROW)) {
        w->scroll_y += 16;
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
        w->scroll_x -= 16;
    } else if (ui_in_rect(mx, my, hx + hw - UI_ARROW, hy, UI_ARROW, UI_SCROLL_W)) {
        w->scroll_x += 16;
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
    ui_mark_dirty();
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
    ui_mark_dirty();
}

void
ui_scroll_release(void)
{
    UiState *ui;
    ui = ui_get();
    ui->tracking = UI_TRACK_NONE;
    ui_mark_dirty();
}
