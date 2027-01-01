#include <string.h>
#include "ui/finderui.h"
#include "ui/input_backend.h"
#include "ui/damage.h"
#include "platform/plat.h"

static UiInputHandler g_pointer_input[UI_MAX_WINDOWS];
static UiInputHandler g_window_input[UI_MAX_WINDOWS];
static UiInputHandler g_window_key_input[UI_MAX_WINDOWS];

static int
window_input(UiWindow *w, GrEvent *raw)
{
    UiInputEvent event = ui_input_from_event(raw);
    UiInputHandler callback = g_window_input[w - ui_get()->windows];

    return callback && callback(w, &event);
}

static int
window_key_input(UiWindow *w, GrEvent *raw)
{
    UiInputEvent event = ui_input_from_event(raw);
    UiInputHandler callback = g_window_key_input[w - ui_get()->windows];

    return callback && callback(w, &event);
}

void
ui_window_set_pointer_input(UiWindow *w, UiInputHandler callback)
{
    g_pointer_input[w - ui_get()->windows] = callback;
}

int
ui_window_pointer_event(const GrEvent *event)
{
    UiState *ui = ui_get();
    int slot = ui->active_win;
    UiInputEvent input;
    UiWindow *w;

    if (slot < 0 || slot >= UI_MAX_WINDOWS || !g_pointer_input[slot]
        || ui->menu_open >= 0 || ui->dialog_open || ui->progress_open
        || !ui_window_input_allowed(slot)) {
        return 0;
    }
    w = &ui->windows[slot];
    if (!w->in_use || w->pop_open) return 0;
    input = ui_input_from_event(event);
    if (ui->tracking == UI_TRACK_NONE) {
        if (ui_window_at(input.x, input.y) != slot) return 0;
    } else if (ui->tracking != UI_TRACK_BTN || ui->track_win != slot) {
        return 0;
    }
    return g_pointer_input[slot](w, &input);
}

void
ui_window_set_input(UiWindow *w, UiInputHandler callback)
{
    g_window_input[w - ui_get()->windows] = callback;
    w->event_content = callback ? window_input : NULL;
}

void
ui_window_set_key_input(UiWindow *w, UiInputHandler callback)
{
    g_window_key_input[w - ui_get()->windows] = callback;
    w->capture_key = callback ? window_key_input : NULL;
}

/* Open menus and modal dialogs retain their normal keyboard priority. */
int
ui_window_capture_key(GrEvent *ev)
{
    UiState *ui;
    UiWindow *w;
    int front;

    ui = ui_get();
    front = ui->active_win;
    if (ev->type != GREV_KEY || ui->dialog_open || ui->menu_open >= 0 || front < 0
        || front >= UI_MAX_WINDOWS || !ui_window_input_allowed(front)) {
        return 0;
    }
    w = &ui->windows[front];
    return w->in_use && w->capture_key && w->capture_key(w, ev);
}

int
ui_window_has_scroll(const UiWindow *w)
{
    return w != NULL && w->has_scroll;
}

void
ui_window_content_rect(const UiWindow *w, int *cx, int *cy, int *cw, int *ch)
{
    int info, scroll;
    info = w->has_info ? UI_INFOSTRIP_H : 0;
    scroll = ui_window_has_scroll(w) ? UI_SCROLL_W : 0;
    *cx = w->x + UI_FRAME;
    *cy = w->y + UI_FRAME + UI_TITLEBAR_H + info;
    *cw = w->w - 2 * UI_FRAME - (w->scroll_horizontal_only ? 0 : scroll);
    *ch = w->h - 2 * UI_FRAME - UI_TITLEBAR_H - info;
    if (!w->scroll_vertical_only && !w->footer_scroll_left) {
        *ch -= scroll;
    }
    if (*cw < 1) {
        *cw = 1;
    }
    if (*ch < 1) {
        *ch = 1;
    }
}

void
ui_window_scroll_rect(const UiWindow *w, int *cx, int *cy, int *cw, int *ch)
{
    int top, bottom;

    ui_window_content_rect(w, cx, cy, cw, ch);
    top = w->fixed_top;
    if (top < 0) {
        top = 0;
    }
    if (top >= *ch) {
        top = *ch - 1;
    }
    *cy += top;
    *ch -= top;
    bottom = w->fixed_bottom;
    if (bottom < 0) {
        bottom = 0;
    }
    if (bottom >= *ch) {
        bottom = *ch > 1 ? *ch - 1 : 0;
    }
    *ch -= bottom;
    if (*ch < 1) {
        *ch = 1;
    }
}

int
ui_hit_closebox(const UiWindow *w, int x, int y)
{
    int bx, by;
    bx = w->x + UI_FRAME + UI_CLOSEBOX_INSET;
    by = w->y + UI_FRAME + 3;
    return ui_in_rect(x, y, bx, by, UI_CLOSEBOX, UI_CLOSEBOX);
}

int
ui_hit_zoombox(const UiWindow *w, int x, int y)
{
    int bx, by;
    if (w == NULL || !w->has_zoom) {
        return 0;
    }
    bx = w->x + w->w - UI_FRAME - UI_ZOOMBOX_INSET - UI_ZOOMBOX;
    by = w->y + UI_FRAME + 3;
    return ui_in_rect(x, y, bx, by, UI_ZOOMBOX, UI_ZOOMBOX);
}

int
ui_hit_growbox(const UiWindow *w, int x, int y)
{
    int gx, gy;
    if (!w->has_grow) {
        return 0;
    }
    gx = w->x + w->w - UI_FRAME - UI_GROWBOX;
    gy = w->y + w->h - UI_FRAME - UI_GROWBOX;
    return ui_in_rect(x, y, gx, gy, UI_GROWBOX, UI_GROWBOX);
}

int
ui_hit_title(const UiWindow *w, int x, int y)
{
    return ui_in_rect(x, y, w->x, w->y, w->w, UI_FRAME + UI_TITLEBAR_H)
           && !ui_hit_closebox(w, x, y) && !ui_hit_zoombox(w, x, y);
}

static void
apply_zoomed_rect(UiWindow *w)
{
    int full_w, full_h, zw, zh;

    full_w = UI_SCREEN_W - 2 * UI_ZOOM_MARGIN;
    full_h = UI_SCREEN_H - UI_MENUBAR_H - 2 * UI_ZOOM_MARGIN;
    if (full_w < 1) {
        full_w = 1;
    }
    if (full_h < 1) {
        full_h = 1;
    }
    zw = full_w;
    zh = full_h;
    if (w->max_w > 0 && w->max_w < zw) {
        zw = w->max_w;
    }
    if (w->max_h > 0 && w->max_h < zh) {
        zh = w->max_h;
    }
    if (zw < w->min_w) {
        zw = w->min_w;
    }
    if (zh < w->min_h) {
        zh = w->min_h;
    }
    /* An axis that still fills the screen keeps the zoom margin.
     * A shorter axis stays where the window already is. */
    if (zw >= full_w) {
        w->x = UI_ZOOM_MARGIN;
        w->w = full_w;
    } else {
        w->w = zw;
        if (w->x + w->w > UI_SCREEN_W) {
            w->x = UI_SCREEN_W - w->w;
        }
        if (w->x < 0) {
            w->x = 0;
        }
    }
    if (zh >= full_h) {
        w->y = UI_MENUBAR_H + UI_ZOOM_MARGIN;
        w->h = full_h;
    } else {
        w->h = zh;
        if (w->y + w->h > UI_SCREEN_H) {
            w->y = UI_SCREEN_H - w->h;
        }
        if (w->y < UI_MENUBAR_H) {
            w->y = UI_MENUBAR_H;
        }
    }
}

static void
clamp_window_scroll(UiWindow *w)
{
    int cx, cy, cw, ch, maxs;

    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    maxs = w->content_h - ch;
    if (maxs < 0) {
        maxs = 0;
    }
    if (w->scroll_y > maxs) {
        w->scroll_y = maxs;
    }
    if (w->scroll_y < 0) {
        w->scroll_y = 0;
    }
    maxs = w->content_w - cw;
    if (maxs < 0) {
        maxs = 0;
    }
    if (w->scroll_x > maxs) {
        w->scroll_x = maxs;
    }
    if (w->scroll_x < 0) {
        w->scroll_x = 0;
    }
}

void
ui_window_fit_aspect(const UiWindow *w, int *nw, int *nh)
{
    int info, scroll, cw, ch, dw, dh, fw, fh;
    int aw, ah;

    if (w == NULL || nw == NULL || nh == NULL) {
        return;
    }
    if (w->aspect_w < 1 || w->aspect_h < 1) {
        return;
    }
    aw = w->aspect_w;
    ah = w->aspect_h;
    info = w->has_info ? UI_INFOSTRIP_H : 0;
    scroll = w->has_scroll ? UI_SCROLL_W : 0;
    cw = *nw - 2 * UI_FRAME - (w->scroll_horizontal_only ? 0 : scroll);
    ch = *nh - 2 * UI_FRAME - UI_TITLEBAR_H - info;
    if (!w->scroll_vertical_only && !w->footer_scroll_left) {
        ch -= scroll;
    }
    if (cw < 1) {
        cw = 1;
    }
    if (ch < 1) {
        ch = 1;
    }
    /* Whole picture inside the content. The ratio matches fit_size. */
    if ((long)cw * ah <= (long)ch * aw) {
        dw = cw;
        dh = (int)(((long)ah * cw + aw / 2) / aw);
        if (dh > ch) {
            dh = ch;
        }
    } else {
        dh = ch;
        dw = (int)(((long)aw * ch + ah / 2) / ah);
        if (dw > cw) {
            dw = cw;
        }
    }
    if (dw < 1) {
        dw = 1;
    }
    if (dh < 1) {
        dh = 1;
    }
    fw = dw + 2 * UI_FRAME + scroll;
    fh = dh + 2 * UI_FRAME + UI_TITLEBAR_H + info + scroll;
    if (fw < *nw) {
        *nw = fw;
    }
    if (fh < *nh) {
        *nh = fh;
    }
}

void
ui_window_set_frame(UiWindow *w, int x, int y, int width, int height)
{
    int resized;

    ui_window_fit_aspect(w, &width, &height);
    if (width < w->min_w) {
        width = w->min_w;
    }
    if (height < w->min_h) {
        height = w->min_h;
    }
    if (w->x == x && w->y == y && w->w == width && w->h == height) {
        return;
    }
    resized = w->w != width || w->h != height;
    ui_invalidate_window(w);
    w->x = x;
    w->y = y;
    w->w = width;
    w->h = height;
    if (resized) {
        clamp_window_scroll(w);
    }
    ui_invalidate_window(w);
}

void
ui_window_zoom_toggle(UiWindow *w)
{
    int ox, oy, ow, oh;

    if (w == NULL || !w->in_use || !w->has_zoom) {
        return;
    }
    ox = w->x;
    oy = w->y;
    ow = w->w;
    oh = w->h;
    if (w->zoomed) {
        w->x = w->rest_x;
        w->y = w->rest_y;
        w->w = w->rest_w;
        w->h = w->rest_h;
        w->zoomed = 0;
    } else {
        w->rest_x = w->x;
        w->rest_y = w->y;
        w->rest_w = w->w;
        w->rest_h = w->h;
        apply_zoomed_rect(w);
        w->zoomed = 1;
    }
    clamp_window_scroll(w);
    ui_clamp_windows();
    ui_invalidate(ox, oy, ow + UI_SHADOW, oh + UI_SHADOW);
    ui_invalidate_window(w);
}

void
ui_window_unzoom_for_drag(UiWindow *w, int mx, int my)
{
    int old_w, rel, nx, ny;
    int ox, oy, ow, oh;

    if (w == NULL || !w->in_use || !w->zoomed || !w->has_zoom) {
        return;
    }
    ox = w->x;
    oy = w->y;
    ow = w->w;
    oh = w->h;
    old_w = w->w;
    rel = mx - w->x;
    if (rel < 0) {
        rel = 0;
    }
    if (rel > old_w) {
        rel = old_w;
    }
    if (old_w < 1) {
        old_w = 1;
    }
    w->w = w->rest_w;
    w->h = w->rest_h;
    w->zoomed = 0;
    nx = mx - (rel * w->w) / old_w;
    ny = my - (UI_FRAME + UI_TITLEBAR_H / 2);
    if (ny < UI_MENUBAR_H) {
        ny = UI_MENUBAR_H;
    }
    w->x = nx;
    w->y = ny;
    clamp_window_scroll(w);
    ui_clamp_windows();
    ui_invalidate(ox, oy, ow + UI_SHADOW, oh + UI_SHADOW);
    ui_invalidate_window(w);
}

int
ui_count_kind(UiWindowKind kind)
{
    UiState *ui;
    int i, n;
    ui = ui_get();
    n = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == kind) {
            n++;
        }
    }
    return n;
}

static int
modal_child(const UiState *ui, int owner)
{
    int i, best;

    best = -1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].modal_owner == &ui->windows[owner]
            && (best < 0 || ui->windows[i].z > ui->windows[best].z)) {
            best = i;
        }
    }
    return best;
}

int
ui_window_front(void)
{
    UiState *ui;
    int i, best, z;
    ui = ui_get();
    if (ui->active_win >= 0 && ui->active_win < UI_MAX_WINDOWS
        && ui->windows[ui->active_win].in_use) {
        if (!ui_window_input_allowed(ui->active_win)) {
            ui_window_raise(ui->active_win);
        }
        return ui->active_win;
    }
    /* Desktop focus. A click on the desktop sets this to -1 while a
       document can still be the top z-order window. Leave it alone so
       the menu bar and keys follow the desktop. */
    if (ui->active_win < 0) {
        return -1;
    }
    best = -1;
    z = -1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].z >= z) {
            z = ui->windows[i].z;
            best = i;
        }
    }
    ui->active_win = best;
    return best;
}

void
ui_window_end_fullscreen(void)
{
    UiState *ui;

    ui = ui_get();
    if (ui->fullscreen != NULL) {
        ui->fullscreen = NULL;
        ui->fullscreen_pointer_idle_ms = 0;
        ui_mark_dirty();
    }
}

void
ui_window_raise(int idx)
{
    UiState *ui;
    int prev, child;

    ui = ui_get();
    if (idx < 0 || idx >= UI_MAX_WINDOWS || !ui->windows[idx].in_use) {
        return;
    }
    while ((child = modal_child(ui, idx)) >= 0) {
        idx = child;
    }
    prev = ui->active_win;
    ui->zseq++;
    ui->windows[idx].z = ui->zseq;
    ui->active_win = idx;
    if (prev == idx) {
        return;
    }
    ui_window_end_fullscreen();
    /* The old front loses its stripes. The raised window covers the overlap. */
    if (prev >= 0 && prev < UI_MAX_WINDOWS && ui->windows[prev].in_use) {
        if (ui->windows[prev].deactivate) {
            ui->windows[prev].deactivate(&ui->windows[prev]);
        }
        ui_invalidate_window(&ui->windows[prev]);
    }
    ui_invalidate_window(&ui->windows[idx]);
}

int
ui_window_input_allowed(int idx)
{
    return idx < 0 || idx >= UI_MAX_WINDOWS || modal_child(ui_get(), idx) < 0;
}

int
ui_window_at(int x, int y)
{
    UiState *ui;
    int i, best, z;
    ui = ui_get();
    best = -1;
    z = -1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use) {
            continue;
        }
        if (ui_in_rect(x, y, ui->windows[i].x, ui->windows[i].y, ui->windows[i].w,
                       ui->windows[i].h)
            && ui->windows[i].z >= z) {
            z = ui->windows[i].z;
            best = i;
        }
    }
    return best;
}

int
ui_window_create(UiWindowKind kind, const char *title, int x, int y, int w, int h)
{
    UiState *ui;
    int i, slot, prev;
    ui = ui_get();

    slot = -1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        return -1;
    }

    g_pointer_input[slot] = NULL;
    g_window_input[slot] = NULL;
    g_window_key_input[slot] = NULL;
    memset(&ui->windows[slot], 0, sizeof(ui->windows[slot]));
    ui->windows[slot].in_use = 1;
    ui->windows[slot].context_tag = -1;
    ui->windows[slot].kind = kind;
    if (title) {
        strncpy(ui->windows[slot].title, title, UI_TITLE_N - 1);
        ui->windows[slot].title[UI_TITLE_N - 1] = '\0';
    }
    ui->windows[slot].x = x;
    ui->windows[slot].y = y;
    ui->windows[slot].w = w;
    ui->windows[slot].h = h;
    ui->windows[slot].min_w = UI_WINDOW_MIN_W;
    ui->windows[slot].min_h = UI_WINDOW_MIN_H;
    ui->windows[slot].has_close = 1;
    ui->zseq++;
    ui->windows[slot].z = ui->zseq;
    prev = ui->active_win;
    ui_window_end_fullscreen();
    ui->active_win = slot;
    /* The old front loses its stripes. The new window covers the overlap. */
    if (prev >= 0 && prev < UI_MAX_WINDOWS && prev != slot
        && ui->windows[prev].in_use) {
        if (ui->windows[prev].deactivate) {
            ui->windows[prev].deactivate(&ui->windows[prev]);
        }
        ui_invalidate_window(&ui->windows[prev]);
    }
    ui_invalidate_window(&ui->windows[slot]);
    return slot;
}

void
ui_popup_invalidate(const UiWindow *w)
{
    if (w != NULL && w->pop_w > 0 && w->pop_h > 0) {
        ui_invalidate(w->pop_x, w->pop_y, w->pop_w + UI_SHADOW, w->pop_h + UI_SHADOW);
    }
}

void
ui_dismiss_popups(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use || !ui->windows[i].pop_open) {
            continue;
        }
        if (ui->windows[i].pop_dismiss != NULL) {
            ui->windows[i].pop_dismiss(&ui->windows[i]);
        } else {
            ui->windows[i].pop_open = 0;
        }
    }
}

void
ui_window_clamp_frame(UiWindow *w)
{
    int maxw, maxh;

    if (w == NULL || !w->in_use) {
        return;
    }
    if (w->zoomed && w->has_zoom) {
        apply_zoomed_rect(w);
        clamp_window_scroll(w);
        return;
    }
    maxw = UI_SCREEN_W;
    maxh = UI_SCREEN_H;
    if (w->max_w > 0 && w->w > w->max_w) {
        w->w = w->max_w;
    }
    if (w->max_h > 0 && w->h > w->max_h) {
        w->h = w->max_h;
    }
    if (w->w > maxw) {
        w->w = maxw;
    }
    if (w->h > maxh - UI_MENUBAR_H) {
        w->h = maxh - UI_MENUBAR_H;
    }
    ui_window_fit_aspect(w, &w->w, &w->h);
    if (w->w < w->min_w) {
        w->w = w->min_w;
    }
    if (w->h < w->min_h) {
        w->h = w->min_h;
    }
    if (w->x + w->w > maxw) {
        w->x = maxw - w->w;
    }
    if (w->y + w->h > maxh) {
        w->y = maxh - w->h;
    }
    if (w->x < 0) {
        w->x = 0;
    }
    if (w->y < UI_MENUBAR_H) {
        w->y = UI_MENUBAR_H;
    }
}

void
ui_clamp_windows(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        ui_window_clamp_frame(&ui->windows[i]);
    }
}

void
ui_window_destroy(int idx)
{
    UiState *ui;
    UiWindow *owner;
    int i, ox, oy, ow, oh;

    ui = ui_get();
    if (idx < 0 || idx >= UI_MAX_WINDOWS || !ui->windows[idx].in_use) {
        return;
    }
    if (ui->fullscreen == &ui->windows[idx]) {
        ui_window_end_fullscreen();
    }
    ox = ui->windows[idx].x;
    oy = ui->windows[idx].y;
    ow = ui->windows[idx].w;
    oh = ui->windows[idx].h;
    if (ui->windows[idx].pop_w > 0 && ui->windows[idx].pop_h > 0) {
        ui_invalidate(ui->windows[idx].pop_x, ui->windows[idx].pop_y,
                      ui->windows[idx].pop_w + UI_SHADOW,
                      ui->windows[idx].pop_h + UI_SHADOW);
    }
    owner = ui->windows[idx].modal_owner;
    g_pointer_input[idx] = NULL;
    g_window_input[idx] = NULL;
    g_window_key_input[idx] = NULL;
    ui->windows[idx].in_use = 0;
    if (ui->handlers.window_destroyed) {
        ui->handlers.window_destroyed(idx);
    }
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].modal_owner == &ui->windows[idx]) {
            ui->windows[i].modal_owner = NULL;
        }
    }
    if (ui->active_win == idx) {
        if (owner != NULL && owner->in_use) {
            ui_window_raise((int)(owner - ui->windows));
        } else {
            ui_window_front();
        }
    }
    ui_invalidate(ox, oy, ow + UI_SHADOW, oh + UI_SHADOW);
    if (ui->active_win >= 0 && ui->active_win < UI_MAX_WINDOWS
        && ui->windows[ui->active_win].in_use) {
        ui_invalidate_window(&ui->windows[ui->active_win]);
    }
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
}

static void
draw_title_truncated(UiWindow *w, int loz_x, int loz_y, int loz_w, int active)
{
    char buf[UI_TITLE_N];
    int n, tw, maxw;
    GrColor fg, bg;

    fg = GrBlack();
    bg = GrWhite();
    strncpy(buf, w->title, UI_TITLE_N - 1);
    buf[UI_TITLE_N - 1] = '\0';
    maxw = loz_w - 8;
    if (maxw < 16) {
        maxw = 16;
    }
    n = (int)strlen(buf);
    tw = ui_text_width(buf);
    while (n > 1 && tw > maxw) {
        n--;
        buf[n] = '\0';
        if (n > 3) {
            buf[n - 3] = '.';
            buf[n - 2] = '.';
            buf[n - 1] = '.';
        }
        tw = ui_text_width(buf);
    }
    (void)active;
    ui_text_center(loz_x + loz_w / 2, loz_y + 2, buf, fg, bg);
}

static void
title_hline(int x1, int x2, int y)
{
    if (x1 <= x2) {
        GrLine(x1, y, x2, y, GrBlack());
    }
}

static int
info_font_width(const char *s)
{
    if (s == NULL || s[0] == '\0') {
        return 0;
    }
    return GrFontStringWidth(&GrFont_PC6x8, s, (int)strlen(s), GR_BYTE_TEXT);
}

static void
copy_span(char *dst, int n, const char *s, int len)
{
    if (n < 1) {
        return;
    }
    if (len < 0) {
        len = 0;
    }
    if (len >= n) {
        len = n - 1;
    }
    if (len > 0) {
        memcpy(dst, s, (size_t)len);
    }
    dst[len] = '\0';
}

/* "left" alone, or "left\tcenter\tright" for the folder counts. */
static int
split_info(const char *src, char *left, char *mid, char *right, int n)
{
    const char *t1;
    const char *t2;

    left[0] = '\0';
    mid[0] = '\0';
    right[0] = '\0';
    if (src == NULL || src[0] == '\0') {
        return 0;
    }
    t1 = strchr(src, '\t');
    if (t1 == NULL) {
        copy_span(left, n, src, (int)strlen(src));
        return 1;
    }
    t2 = strchr(t1 + 1, '\t');
    if (t2 == NULL) {
        copy_span(left, n, src, (int)strlen(src));
        return 1;
    }
    copy_span(left, n, src, (int)(t1 - src));
    copy_span(mid, n, t1 + 1, (int)(t2 - (t1 + 1)));
    copy_span(right, n, t2 + 1, (int)strlen(t2 + 1));
    return 3;
}

static void
draw_info_text(int x, int y, int x1, int y1, int x2, int y2, const char *s)
{
    if (s == NULL || s[0] == '\0' || x1 > x2 || y1 > y2) {
        return;
    }
    ui_clip_push(x1, y1, x2, y2);
    ui_text_font(&GrFont_PC6x8, x, y, s, GrBlack(), GrWhite());
    ui_clip_pop();
}

/*
 * Three text columns sit in the white band: leading, centered, trailing.
 * An optional mark precedes the leading text. Two 1 px rules with a 1 px gap close
 * the band.
 */
static void
draw_info_strip(UiWindow *w, int tx1, int tx2, int info_y)
{
    char left[80];
    char mid[80];
    char right[80];
    int band, ty, lw, mw, rw, lx, mx, rx;
    int rule_a, rule_b;
    int pad, gap, c1, c2, rclip, lock_span;

    pad = 8;
    gap = 4;
    band = UI_INFOSTRIP_H - 3;
    ui_fill_white(tx1 + 1, info_y, tx2 - 1, info_y + UI_INFOSTRIP_H - 1);
    rule_a = info_y + band;
    rule_b = info_y + UI_INFOSTRIP_H - 1;
    GrLine(tx1, rule_a, tx2, rule_a, GrBlack());
    GrLine(tx1, rule_b, tx2, rule_b, GrBlack());

    if (split_info(w->info_text, left, mid, right, 80) == 0) {
        return;
    }
    /* PC6x8 ink is 7 px inside an 8 px cell. Five px under the title
     * rule matches Files Window.png. */
    ty = info_y + 5;
    if (ty + 8 > info_y + band) {
        ty = info_y + band - 8;
    }
    if (ty < info_y) {
        ty = info_y;
    }
    lw = info_font_width(left);
    mw = info_font_width(mid);
    rw = info_font_width(right);
    lx = tx1 + pad;
    rx = tx2 - pad - rw + 1;
    mx = tx1 + (w->w - mw) / 2;
    rclip = tx2 - 1;
    if (right[0] != '\0' && rx - gap > lx) {
        rclip = rx - gap;
    }
    /* Optional leading mark. */
    lock_span = 0;
    if (w->info_mark.draw != NULL && left[0] != '\0') {
        lock_span = w->info_mark.w + gap;
    }
    if (lock_span > 0) {
        int gy;

        /* A short mark stays on the text. A taller mark is centered
         * in the white band so it clears both rules. */
        if (w->info_mark.h <= 8) {
            gy = ty + (8 - w->info_mark.h) / 2;
        } else {
            gy = info_y + (band - w->info_mark.h) / 2;
        }
        if (gy < info_y) {
            gy = info_y;
        }
        ui_clip_push(tx1 + 1, info_y, rclip, info_y + band - 1);
        w->info_mark.draw(lx, gy, 0);
        ui_clip_pop();
    }
    draw_info_text(lx + lock_span, ty, tx1 + 1, info_y, rclip, info_y + band - 1, left);
    draw_info_text(rx, ty, rx, info_y, tx2 - 1, info_y + band - 1, right);
    c1 = lx + lock_span + lw + gap;
    c2 = (right[0] != '\0') ? (rx - gap) : (tx2 - pad);
    if (left[0] == '\0') {
        c1 = tx1 + 1;
    }
    if (c1 <= c2) {
        draw_info_text(mx, ty, c1, info_y, c2, info_y + band - 1, mid);
    }
}

/*
 * Active title pinstripes from Multiple Files Window.png.
 * Six 1 px lines, one white pixel apart, the first on the close-box top
 * and the last on its bottom. A 6 px ear sits beside each box, with a
 * 1 px gap on both sides of the box. Lines are window-aligned: a
 * screen-aligned pattern shifts when the window moves and merges with
 * the frame. The title lozenge is painted later and covers the center.
 */
static void
draw_title_lines(int x1, int x2, int box_y, int has_zoom)
{
    int i, y, left, right, box_l, box_r;

    box_l = x1 + UI_FRAME + UI_CLOSEBOX_INSET;
    left = box_l + UI_CLOSEBOX + 1;
    box_r = 0;
    right = x2 - UI_FRAME - 1;
    if (has_zoom) {
        box_r = x2 - UI_FRAME - UI_ZOOMBOX_INSET;
        right = box_r - UI_ZOOMBOX - 1;
    }
    for (i = 0; i < 6; i++) {
        y = box_y + 2 * i;
        title_hline(x1 + UI_FRAME + 1, box_l - 2, y);
        title_hline(left, right, y);
        if (has_zoom) {
            title_hline(box_r + 2, x2 - UI_FRAME - 1, y);
        }
    }
}

/* Pressed close and zoom boxes. # is black, . is white. The border is the
 * frame. The center row and column stop for a 3x3 white gap. Each corner
 * of the interior has a two-pixel diagonal tick. */
static const unsigned short k_pressed_box[11] = {
    0x7FF, /* ########### */
    0x421, /* #....#....# */
    0x525, /* #.#..#..#.# */
    0x4A9, /* #..#.#.#..# */
    0x401, /* #.........# */
    0x78F, /* ####...#### */
    0x401, /* #.........# */
    0x4A9, /* #..#.#.#..# */
    0x525, /* #.#..#..#.# */
    0x421, /* #....#....# */
    0x7FF  /* ########### */
};

static void
draw_pressed_box(int x, int y)
{
    int r, c;
    unsigned short row;

    for (r = 0; r < 11; r++) {
        row = k_pressed_box[r];
        for (c = 0; c < 11; c++) {
            if (row & (unsigned short)(1u << (10 - c))) {
                GrPlot(x + c, y + r, GrBlack());
            } else {
                GrPlot(x + c, y + r, GrWhite());
            }
        }
    }
}

static int
chrome_pressed(const UiWindow *w, int zoom)
{
    UiState *ui;

    ui = ui_get();
    if (ui->track_win < 0 || ui->track_win >= UI_MAX_WINDOWS) {
        return 0;
    }
    if (w != &ui->windows[ui->track_win]) {
        return 0;
    }
    if (zoom) {
        return ui->tracking == UI_TRACK_ZOOMBOX
               && ui_hit_zoombox(w, ui->mouse_x, ui->mouse_y);
    }
    return ui->tracking == UI_TRACK_CLOSEBOX
           && ui_hit_closebox(w, ui->mouse_x, ui->mouse_y);
}

static void
draw_content_area(UiWindow *w, int cx, int cy, int cw, int ch)
{
    ui_fill_white(cx, cy, cx + cw - 1, cy + ch - 1);
    ui_clip_push(cx, cy, cx + cw - 1, cy + ch - 1);
    if (w->draw_content) {
        w->draw_content(w);
    }
    ui_clip_pop();
}

void
ui_draw_window_chrome(UiWindow *w, int active)
{
    int bx, by, zx, zy, tx1, ty1, tx2, ty2;
    int loz_w, loz_x, tw, loz_pad;
    int cx, cy, cw, ch;
    int info_y, sx, sy, sw, sh, header_h, header_w;

    /* An interior clip on a plain window needs only one white fill
     * and its content. Keep grow boxes and fixed strips on the full path. */
    if (!w->has_grow && !ui_window_has_scroll(w) && !w->fixed_top && !w->fixed_bottom) {
        int left, top, right, bottom;

        ui_window_content_rect(w, &cx, &cy, &cw, &ch);
        ui_clip_get(&left, &top, &right, &bottom);
        if (left >= cx && top >= cy && right < cx + cw && bottom < cy + ch) {
            draw_content_area(w, cx, cy, cw, ch);
            return;
        }
    }

    tx1 = w->x;
    ty1 = w->y;
    tx2 = w->x + w->w - 1;
    ty2 = w->y + w->h - 1;
    ui_drop_shadow(w->x, w->y, w->w, w->h);
    GrBox(tx1, ty1, tx2, ty2, GrBlack());
    ui_fill_white(tx1 + 1, ty1 + 1, tx2 - 1, ty2 - 1);

    /* title bar: white band, then six pinstripes when this window is front */
    GrBox(tx1, ty1, tx2, ty1 + UI_TITLEBAR_H, GrBlack());

    /* Close and zoom are only drawn on the front window. */
    bx = tx1 + UI_FRAME + UI_CLOSEBOX_INSET;
    by = ty1 + UI_FRAME + 3;
    if (active) {
        draw_title_lines(tx1, tx2, by, w->has_zoom);
        if (chrome_pressed(w, 0)) {
            draw_pressed_box(bx, by);
        } else {
            ui_fill_white(bx, by, bx + UI_CLOSEBOX - 1, by + UI_CLOSEBOX - 1);
            GrBox(bx, by, bx + UI_CLOSEBOX - 1, by + UI_CLOSEBOX - 1, GrBlack());
        }
        /* zoom box (Files Window.png): 11×11 outer, 7×7 inner sharing top-left */
        if (w->has_zoom) {
            zx = tx2 - UI_FRAME - UI_ZOOMBOX_INSET - UI_ZOOMBOX + 1;
            zy = ty1 + UI_FRAME + 3;
            if (chrome_pressed(w, 1)) {
                draw_pressed_box(zx, zy);
            } else {
                ui_fill_white(zx, zy, zx + UI_ZOOMBOX - 1, zy + UI_ZOOMBOX - 1);
                GrBox(zx, zy, zx + UI_ZOOMBOX - 1, zy + UI_ZOOMBOX - 1, GrBlack());
                GrBox(zx, zy, zx + UI_ZOOMBOX_INNER_W - 1, zy + UI_ZOOMBOX_INNER_H - 1,
                      GrBlack());
            }
        }
    }

    tw = ui_text_width(w->title) + 12;
    loz_w = tw;
    if (loz_w < 40) {
        loz_w = 40;
    }
    /* Boxes sit 4 px further in than a 4 px inset, so the title stays clear. */
    loz_pad = w->has_zoom ? 64 : 48;
    if (loz_w > w->w - loz_pad) {
        loz_w = w->w - loz_pad;
    }
    loz_x = tx1 + (w->w - loz_w) / 2;
    ui_fill_white(loz_x, ty1 + 2, loz_x + loz_w - 1, ty1 + UI_TITLEBAR_H - 2);
    draw_title_truncated(w, loz_x, ty1 + 2, loz_w, active);

    if (w->has_info) {
        info_y = ty1 + UI_FRAME + UI_TITLEBAR_H;
        draw_info_strip(w, tx1, tx2, info_y);
    }

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    ui_window_scroll_rect(w, &sx, &sy, &sw, &sh);
    header_h = sy - cy;
    header_w = w->w - 2 * UI_FRAME;
    if (header_h > 0 && ui_clip_hits(cx, cy, cx + header_w - 1, sy - 1)) {
        ui_fill_white(cx, cy, cx + header_w - 1, sy - 1);
        ui_clip_push(cx, cy, cx + header_w - 1, sy - 1);
        if (w->draw_header) {
            w->draw_header(w);
        }
        ui_clip_pop();
        if (header_h >= 3 && w->fixed_top_rule == UI_HEADER_DOUBLE) {
            GrLine(tx1, sy - 3, tx2, sy - 3, GrBlack());
        }
        if (w->fixed_top_rule != UI_HEADER_CUSTOM) {
            GrLine(tx1, sy - 1, tx2, sy - 1, GrBlack());
        }
    }
    cx = sx;
    cy = sy;
    cw = sw;
    ch = sh;
    /* A scrollbar-only update must not walk the content. */
    if (cw > 0 && ch > 0 && ui_clip_hits(cx, cy, cx + cw - 1, cy + ch - 1)) {
        draw_content_area(w, cx, cy, cw, ch);
    }

    if (w->fixed_bottom > 0) {
        int fx, fy, fw, fh, content_b;

        ui_window_content_rect(w, &cx, &cy, &cw, &ch);
        ui_window_scroll_rect(w, &sx, &sy, &sw, &sh);
        fx = sx;
        fy = sy + sh;
        fw = sw;
        content_b = cy + ch;
        fh = content_b - fy;
        if (fw > 0 && fh > 0 && ui_clip_hits(fx, fy, fx + fw - 1, fy + fh - 1)) {
            ui_fill_white(fx, fy, fx + fw - 1, fy + fh - 1);
            GrLine(fx, fy, fx + fw - 1, fy, GrBlack());
            ui_clip_push(fx, fy, fx + fw - 1, fy + fh - 1);
            if (w->draw_footer) {
                w->draw_footer(w);
            }
            ui_clip_pop();
        }
    }

    if (ui_window_has_scroll(w)) {
        ui_draw_scrollbars(w);
    } else if (w->has_grow) {
        ui_draw_growbox(w);
    }
}

static int
popup_live(const UiWindow *w)
{
    return w->pop_open && w->draw_popup != NULL && w->pop_w > 0 && w->pop_h > 0;
}

static int
popup_overlap(const UiWindow *w, int x, int y, int rw, int rh)
{
    if (!popup_live(w)) {
        return 0;
    }
    return ui_damage_overlap(w->pop_x, w->pop_y, w->pop_w + UI_SHADOW,
                             w->pop_h + UI_SHADOW, x, y, rw, rh);
}

static void
draw_window_popup(UiWindow *w)
{
    /* Not the content clip. The list can hang past the frame and
     * still be drawn. A later window paints over it. */
    ui_clip_push(w->pop_x, w->pop_y, w->pop_x + w->pop_w + UI_SHADOW - 1,
                 w->pop_y + w->pop_h + UI_SHADOW - 1);
    w->draw_popup(w);
    ui_clip_pop();
}

/* Subtract opaque rectangles recursively. Only leaf regions use the toolkit
 * clip stack, so fragmentation cannot overflow that stack or a rect list. */
static void
draw_visible(UiWindow *win, int active, int popup, const UiDamage *r,
             const UiDamage *cover, int n)
{
    UiDamage part;
    int i, x1, y1, x2, y2, right, bottom;

    right = r->x + r->w;
    bottom = r->y + r->h;
    for (i = 0; i < n; i++) {
        if (!ui_damage_overlap(r->x, r->y, r->w, r->h, cover[i].x, cover[i].y,
                               cover[i].w, cover[i].h)) {
            continue;
        }
        x1 = r->x > cover[i].x ? r->x : cover[i].x;
        y1 = r->y > cover[i].y ? r->y : cover[i].y;
        x2 = right < cover[i].x + cover[i].w ? right : cover[i].x + cover[i].w;
        y2 = bottom < cover[i].y + cover[i].h ? bottom : cover[i].y + cover[i].h;
        if (r->y < y1) {
            part.x = r->x;
            part.y = r->y;
            part.w = r->w;
            part.h = y1 - r->y;
            draw_visible(win, active, popup, &part, cover + i + 1, n - i - 1);
        }
        if (y2 < bottom) {
            part.x = r->x;
            part.y = y2;
            part.w = r->w;
            part.h = bottom - y2;
            draw_visible(win, active, popup, &part, cover + i + 1, n - i - 1);
        }
        if (r->x < x1) {
            part.x = r->x;
            part.y = y1;
            part.w = x1 - r->x;
            part.h = y2 - y1;
            draw_visible(win, active, popup, &part, cover + i + 1, n - i - 1);
        }
        if (x2 < right) {
            part.x = x2;
            part.y = y1;
            part.w = right - x2;
            part.h = y2 - y1;
            draw_visible(win, active, popup, &part, cover + i + 1, n - i - 1);
        }
        return;
    }
    /* The two empty corners of our own shadow bounds contain no pixels. */
    if (!popup
        && !ui_damage_overlap(r->x, r->y, r->w, r->h, win->x, win->y, win->w, win->h)
        && !ui_damage_overlap(r->x, r->y, r->w, r->h, win->x + UI_SHADOW,
                              win->y + UI_SHADOW, win->w, win->h)) {
        return;
    }
    ui_clip_push(r->x, r->y, right - 1, bottom - 1);
    if (popup) {
        draw_window_popup(win);
    } else {
        ui_draw_window_chrome(win, active);
    }
    ui_clip_pop();
}

/* Intersect the layer extent with both the damage and any enclosing clip. */
static void
draw_visible_layer(UiWindow *win, int active, int popup, int x, int y, int w, int h,
                   const UiDamage *cover, int n)
{
    UiDamage r;
    int x1, y1, x2, y2, right, bottom;

    GrGetClipBox(&x1, &y1, &x2, &y2);
    right = x + w;
    bottom = y + h;
    if (x < x1) {
        x = x1;
    }
    if (y < y1) {
        y = y1;
    }
    if (right > x2 + 1) {
        right = x2 + 1;
    }
    if (bottom > y2 + 1) {
        bottom = y2 + 1;
    }
    r.x = popup ? win->pop_x : win->x;
    r.y = popup ? win->pop_y : win->y;
    r.w = (popup ? win->pop_w : win->w) + UI_SHADOW;
    r.h = (popup ? win->pop_h : win->h) + UI_SHADOW;
    if (right > r.x + r.w) {
        right = r.x + r.w;
    }
    if (bottom > r.y + r.h) {
        bottom = r.y + r.h;
    }
    if (x < r.x) {
        x = r.x;
    }
    if (y < r.y) {
        y = r.y;
    }
    if (x >= right || y >= bottom) return;
    r.x = x;
    r.y = y;
    r.w = right - x;
    r.h = bottom - y;
    draw_visible(win, active, popup, &r, cover, n);
}

void
ui_draw_windows_in(int x, int y, int w, int h)
{
    UiState *ui;
    UiWindow *win, *upper;
    UiDamage cover[2 * UI_MAX_WINDOWS];
    int order[UI_MAX_WINDOWS];
    int n, i, j, tmp, front, count;

    ui = ui_get();
    n = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use) {
            order[n++] = i;
        }
    }
    /* sort by z ascending (back to front) */
    for (i = 0; i < n; i++) {
        for (j = i + 1; j < n; j++) {
            if (ui->windows[order[j]].z < ui->windows[order[i]].z) {
                tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }
    /* Focus, not z-order. Desktop focus leaves every title inactive. */
    front = ui->active_win;
    if (front < 0 || front >= UI_MAX_WINDOWS || !ui->windows[front].in_use) {
        front = -1;
    }
    for (i = 0; i < n; i++) {
        win = &ui->windows[order[i]];
        count = 0;
        for (j = i + 1; j < n; j++) {
            upper = &ui->windows[order[j]];
            /* Bodies and offset shadows are opaque. Their bounding box has
             * two transparent corners, so subtract the two actual boxes. */
            cover[count].x = upper->x;
            cover[count].y = upper->y;
            cover[count].w = upper->w;
            cover[count++].h = upper->h;
            cover[count] = cover[count - 1];
            cover[count].x += UI_SHADOW;
            cover[count++].y += UI_SHADOW;
        }
        draw_visible_layer(win, order[i] == front, 0, x, y, w, h, cover, count);
        if (popup_overlap(win, x, y, w, h)) {
            draw_visible_layer(win, order[i] == front, 1, x, y, w, h, cover, count);
        }
    }
}

void
ui_draw_windows(void)
{
    ui_draw_windows_in(0, 0, UI_SCREEN_W, UI_SCREEN_H);
}

/* Repaint the focused application overlay after modal chrome. */
void
ui_draw_overlay(void)
{
    UiState *ui;
    UiWindow *w;
    int idx;
    ui = ui_get();
    idx = ui->overlay_win;
    if (!ui->modal.open || ui->dialog_open || ui->progress_open) return;
    if (idx < 0 || idx >= UI_MAX_WINDOWS || idx != ui->active_win) return;
    w = &ui->windows[idx];
    if (!w->in_use) return;
    ui_draw_window_chrome(w, 1);
    if (popup_live(w)) {
        draw_window_popup(w);
    }
}
