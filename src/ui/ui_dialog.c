#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "fs/fs.h"
#include "platform/plat.h"

static int g_field_drag;

static void
dialog_inval(void)
{
    UiDialog *d;

    d = &ui_get()->dialog;
    ui_invalidate(d->x - UI_DIALOG_FRAME, d->y - UI_DIALOG_FRAME,
                  d->w + 2 * UI_DIALOG_FRAME + UI_SHADOW,
                  d->h + 2 * UI_DIALOG_FRAME + UI_SHADOW);
}

static void
prompt_field_rect(const UiDialog *d, int *x, int *y, int *w, int *h)
{
    *x = d->x + UI_DIALOG_TEXT_X;
    *y = d->y + UI_DIALOG_TEXT_Y + ui_text_height() + 8;
    *w = d->w - UI_DIALOG_TEXT_X - 16;
    if (*w < 8) {
        *w = 8;
    }
    *h = UI_FIELD_H;
}

int
ui_dialog_ibeam(int x, int y)
{
    UiState *ui;
    UiDialog *d;
    int fx, fy, fw, fh;

    ui = ui_get();
    d = &ui->dialog;
    if (!ui->dialog_open || !d->has_field) {
        return 0;
    }
    if (g_field_drag) {
        return 1;
    }
    prompt_field_rect(d, &fx, &fy, &fw, &fh);
    return ui_in_rect(x, y, fx, fy, fw, fh);
}

static int
field_ready(const UiDialog *d)
{
    if (!d->has_field) {
        return 1;
    }
    if (d->field[0] == '\0') {
        return 0;
    }
    if (d->edit.name_mode == 3) return fs_valid_volume_label(d->field);
    return (int)strlen(d->field) <= d->edit.maxlen
        && (d->edit.name_mode == 1 ? fs_valid_component(d->field)
                                  : fs_valid_83(d->field));
}

static void
layout_dialog(UiDialog *d, int h)
{
    d->w = UI_DIALOG_W - 2 * UI_DIALOG_FRAME;
    d->h = h - 2 * UI_DIALOG_FRAME;
    d->x = (UI_SCREEN_W - UI_DIALOG_W) / 2 + UI_DIALOG_FRAME;
    d->y = (UI_SCREEN_H - h) / 2 + UI_DIALOG_FRAME;
}

/* Width of s[0, n). Later bytes belong to the next line. */
static int
span_width(const char *s, int n)
{
    char tmp[UI_MSG_N];

    if (s == NULL || n <= 0) {
        return 0;
    }
    if (n >= UI_MSG_N) {
        n = UI_MSG_N - 1;
    }
    memcpy(tmp, s, (size_t)n);
    tmp[n] = '\0';
    return ui_text_width(tmp);
}

/* Break msg[start..) into one visual line. *end is the exclusive draw end.
 * The return value is where the next line starts. */
static int
message_break(const char *msg, int n, int start, int wrap_w, int *end)
{
    int i, last_sp;

    last_sp = -1;
    for (i = start; i < n; i++) {
        if (msg[i] == '\n') {
            *end = i;
            return i + 1;
        }
        if (span_width(msg + start, i - start + 1) > wrap_w) {
            if (msg[i] == ' ') {
                *end = i;
                return i + 1;
            }
            if (last_sp > start) {
                *end = last_sp;
                return last_sp + 1;
            }
            if (i > start) {
                *end = i;
                return i;
            }
            *end = start + 1;
            return *end;
        }
        if (msg[i] == ' ') {
            last_sp = i;
        }
    }
    *end = n;
    return n;
}

static int
message_limit_y(const UiDialog *d)
{
    int limit, fx, fy, fw, fh;

    limit = d->y + d->h - UI_DIALOG_BTN_Y_OFF - 4;
    if (d->has_field) {
        prompt_field_rect(d, &fx, &fy, &fw, &fh);
        if (fy - 4 < limit) {
            limit = fy - 4;
        }
    }
    return limit;
}

static void
draw_message(const UiDialog *d)
{
    int wrap_w, line_y, limit_y, n, start, end, next, len, x;
    char line[UI_MSG_N];

    wrap_w = d->w - UI_DIALOG_TEXT_X - 16;
    if (wrap_w < 8) {
        wrap_w = 8;
    }
    x = d->x + UI_DIALOG_TEXT_X;
    line_y = d->y + UI_DIALOG_TEXT_Y;
    limit_y = message_limit_y(d);
    n = (int)strlen(d->message);
    start = 0;
    while (start < n && line_y + ui_text_height() <= limit_y) {
        next = message_break(d->message, n, start, wrap_w, &end);
        len = end - start;
        if (len >= UI_MSG_N) {
            len = UI_MSG_N - 1;
        }
        if (len > 0) {
            memcpy(line, d->message + start, (size_t)len);
            line[len] = '\0';
            ui_text(x, line_y, line, GrBlack(), GrWhite());
        }
        line_y += ui_text_height();
        if (next <= start) {
            break;
        }
        start = next;
    }
}

static int
label_btn_w(const char *label)
{
    int w;
    w = ui_text_width(label) + 16;
    if (w < UI_BTN_W) {
        w = UI_BTN_W;
    }
    return w;
}

static void
btn_rect(const UiDialog *d, int which, int *x, int *y, int *w, int *h)
{
    const char *labs[4];
    int ids[4], ws[4];
    int by, i, n, gap, total, avail, cursor;

    by = d->y + d->h - UI_DIALOG_BTN_Y_OFF;
    *h = UI_BTN_H;
    *y = by;
    *w = d->btn_mid[0] ? 90 : UI_BTN_W;
    *x = d->x + 12;
    if (!d->btn_midleft[0]) {
        if (which == 1) {
            *x = d->x + 12;
        } else if (which == 3) {
            *x = d->x + (d->w - *w) / 2;
        } else {
            *x = d->x + d->w - 12 - *w;
        }
        return;
    }

    n = 0;
    if (d->btn_left[0]) {
        labs[n] = d->btn_left;
        ids[n] = 1;
        n++;
    }
    labs[n] = d->btn_midleft;
    ids[n] = 4;
    n++;
    if (d->btn_mid[0]) {
        labs[n] = d->btn_mid;
        ids[n] = 3;
        n++;
    }
    if (d->btn_right[0]) {
        labs[n] = d->btn_right;
        ids[n] = 2;
        n++;
    }
    total = 0;
    for (i = 0; i < n; i++) {
        ws[i] = label_btn_w(labs[i]);
        total += ws[i];
    }
    avail = d->w - 24;
    gap = 8;
    if (n > 1 && total + gap * (n - 1) < avail) {
        gap = (avail - total) / (n - 1);
    }
    cursor = d->x + 12;
    for (i = 0; i < n; i++) {
        if (ids[i] == which) {
            *x = cursor;
            *w = ws[i];
            return;
        }
        cursor += ws[i] + gap;
    }
}

/* Left to right. ids holds button results: 1, 4, 3, 2. */
static int
dialog_button_ids(const UiDialog *d, int *ids)
{
    int n;

    n = 0;
    if (d->btn_left[0]) {
        ids[n++] = 1;
    }
    if (d->btn_midleft[0]) {
        ids[n++] = 4;
    }
    if (d->btn_mid[0]) {
        ids[n++] = 3;
    }
    if (d->btn_right[0]) {
        ids[n++] = 2;
    }
    return n;
}

/* The prompt field is focus 0. Otherwise the ring sits on the default. */
static void
focus_initial(UiDialog *d)
{
    if (d->has_field) {
        d->focus_btn = 0;
        d->edit.focused = 1;
        return;
    }
    if (d->default_right && d->btn_right[0]) {
        d->focus_btn = 2;
    } else if (d->btn_left[0]) {
        d->focus_btn = 1;
    } else if (d->btn_mid[0]) {
        d->focus_btn = 3;
    } else if (d->btn_midleft[0]) {
        d->focus_btn = 4;
    } else {
        d->focus_btn = 2;
    }
}

/* While the field is focused, the ring stays on the button Return uses. */
static int
button_ring(const UiDialog *d, int which)
{
    int id;

    id = d->focus_btn;
    if (id == 0) {
        if (d->default_right && d->btn_right[0]) {
            id = 2;
        } else if (d->btn_left[0]) {
            id = 1;
        } else if (d->btn_mid[0]) {
            id = 3;
        } else if (d->btn_midleft[0]) {
            id = 4;
        }
    }
    return id == which;
}

static void
focus_move(UiDialog *d, int dir)
{
    int ids[4];
    int n, i, cur;

    n = dialog_button_ids(d, ids);
    if (n < 2) {
        return;
    }
    cur = -1;
    for (i = 0; i < n; i++) {
        if (ids[i] == d->focus_btn) {
            cur = i;
            break;
        }
    }
    if (cur < 0) {
        cur = (dir > 0) ? -1 : 0;
    }
    cur += dir;
    if (cur < 0) {
        cur = n - 1;
    }
    if (cur >= n) {
        cur = 0;
    }
    d->focus_btn = ids[cur];
    if (d->has_field) {
        d->edit.focused = 0;
    }
}

static int
key_is_tab(long k)
{
    return k == '\t' || k == GrKey_Tab;
}

static int
key_is_backtab(long k)
{
    return k == GrKey_BackTab;
}

static int
key_is_next(long k)
{
    return key_is_tab(k) || k == GrKey_Right || k == GrKey_Down;
}

static int
key_is_prev(long k)
{
    return key_is_backtab(k) || k == GrKey_Left || k == GrKey_Up;
}

void
ui_draw_dialog(void)
{
    UiState *ui;
    UiDialog *d;
    int ox, oy, ow, oh;
    int bx, by, bw, bh;

    ui = ui_get();
    if (!ui->dialog_open) {
        return;
    }
    d = &ui->dialog;
    ox = d->x - UI_DIALOG_FRAME;
    oy = d->y - UI_DIALOG_FRAME;
    ow = d->w + 2 * UI_DIALOG_FRAME;
    oh = d->h + 2 * UI_DIALOG_FRAME;

    ui_drop_shadow(ox, oy, ow, oh);
    ui_fill_black(ox, oy, ox + ow - 1, oy + oh - 1);
    ui_fill_white(ox + 1, oy + 1, ox + ow - 2, oy + oh - 2);
    /* 1 px outer line, 2 px white gap, 2 px inner line. */
    ui_fill_black(ox + 3, oy + 3, ox + ow - 4, oy + oh - 4);
    ui_fill_white(d->x, d->y, d->x + d->w - 1, d->y + d->h - 1);

    if (d->icon) {
        ui_icon_blit(d->x + UI_DIALOG_ICON_X, d->y + UI_DIALOG_TEXT_Y, d->icon, 0);
    }

    draw_message(d);

    if (d->has_field) {
        int fx, fy, fw, fh;
        prompt_field_rect(d, &fx, &fy, &fw, &fh);
        ui_field_draw(fx, fy, fw, fh, d->field, &d->edit);
    }

    if (d->btn_left[0]) {
        btn_rect(d, 1, &bx, &by, &bw, &bh);
        ui_draw_button(bx, by, bw, bh, d->btn_left, ui->btn_press == 1,
                       button_ring(d, 1));
    }
    if (d->btn_midleft[0]) {
        btn_rect(d, 4, &bx, &by, &bw, &bh);
        ui_draw_button(bx, by, bw, bh, d->btn_midleft, ui->btn_press == 4,
                       button_ring(d, 4));
    }
    if (d->btn_mid[0]) {
        btn_rect(d, 3, &bx, &by, &bw, &bh);
        ui_draw_button(bx, by, bw, bh, d->btn_mid, ui->btn_press == 3,
                       button_ring(d, 3));
    }
    if (d->btn_right[0]) {
        btn_rect(d, 2, &bx, &by, &bw, &bh);
        ui_draw_button(bx, by, bw, bh, d->btn_right, ui->btn_press == 2,
                       button_ring(d, 2));
    }
}

static int
hit_btn(const UiDialog *d, int mx, int my)
{
    int bx, by, bw, bh;
    if (d->btn_left[0]) {
        btn_rect(d, 1, &bx, &by, &bw, &bh);
        if (ui_in_rect(mx, my, bx, by, bw, bh)) {
            return 1;
        }
    }
    if (d->btn_midleft[0]) {
        btn_rect(d, 4, &bx, &by, &bw, &bh);
        if (ui_in_rect(mx, my, bx, by, bw, bh)) {
            return 4;
        }
    }
    if (d->btn_mid[0]) {
        btn_rect(d, 3, &bx, &by, &bw, &bh);
        if (ui_in_rect(mx, my, bx, by, bw, bh)) {
            return 3;
        }
    }
    if (d->btn_right[0]) {
        btn_rect(d, 2, &bx, &by, &bw, &bh);
        if (ui_in_rect(mx, my, bx, by, bw, bh)) {
            return 2;
        }
    }
    return 0;
}

void
ui_dialog_press(int mx, int my, long time, int shift)
{
    UiState *ui;
    UiDialog *d;
    int ox, oy, ow, oh;
    int hit;
    int fx, fy, fw, fh;

    ui = ui_get();
    d = &ui->dialog;
    ox = d->x - UI_DIALOG_FRAME;
    oy = d->y - UI_DIALOG_FRAME;
    ow = d->w + 2 * UI_DIALOG_FRAME;
    oh = d->h + 2 * UI_DIALOG_FRAME;
    if (!ui_in_rect(mx, my, ox, oy, ow, oh)) {
        g_field_drag = 0;
        plat_beep();
        return;
    }
    if (d->has_field) {
        prompt_field_rect(d, &fx, &fy, &fw, &fh);
        if (ui_in_rect(mx, my, fx, fy, fw, fh)) {
            d->focus_btn = 0;
            ui_field_press(d->field, &d->edit, mx, my, ui_field_text_x(fx),
                           time, shift);
            g_field_drag = 1;
            ui->btn_press = 0;
            ui->tracking = UI_TRACK_NONE;
            dialog_inval();
            return;
        }
    }
    g_field_drag = 0;
    hit = hit_btn(d, mx, my);
    if (hit != 0) {
        d->focus_btn = hit;
        if (d->has_field) {
            d->edit.focused = 0;
        }
    }
    ui->btn_press = hit;
    ui->tracking = (hit ? UI_TRACK_BTN : UI_TRACK_NONE);
    dialog_inval();
}

void
ui_dialog_move(int mx, int my)
{
    UiState *ui;
    UiDialog *d;
    int hit;
    int fx, fy, fw, fh;

    ui = ui_get();
    d = &ui->dialog;
    if (g_field_drag && d->has_field) {
        prompt_field_rect(d, &fx, &fy, &fw, &fh);
        ui_field_drag(d->field, &d->edit, mx, ui_field_text_x(fx));
        return;
    }
    if (ui->tracking != UI_TRACK_BTN) {
        return;
    }
    hit = hit_btn(&ui->dialog, mx, my);
    if (hit != ui->btn_press && ui->btn_press != 0) {
        /* keep original press id; visual press only if still over it */
        (void)hit;
    }
    dialog_inval();
}

void
ui_dialog_release(int mx, int my)
{
    UiState *ui;
    int hit;
    ui = ui_get();
    hit = hit_btn(&ui->dialog, mx, my);
    if (ui->tracking == UI_TRACK_BTN && hit != 0 && hit == ui->btn_press) {
        if (hit == 2 && !field_ready(&ui->dialog)) {
            plat_beep();
        } else {
            ui->dialog.result = hit;
            ui->dialog_open = 0;
        }
    }
    g_field_drag = 0;
    ui->tracking = UI_TRACK_NONE;
    ui->btn_press = 0;
    dialog_inval();
}

static int
accept_button(const UiDialog *d)
{
    int which;

    which = d->focus_btn;
    if (which == 0) {
        which = (d->default_right && d->btn_right[0]) ? 2 : 1;
    }
    return which;
}

int
ui_dialog_handle_key(GrEvent *ev)
{
    UiState *ui;
    UiDialog *d;
    long k;
    int extend, nbtn, ids[4];
    ui = ui_get();
    d = &ui->dialog;
    k = ev->p1;
    if (k == GrKey_Escape || k == 27) {
        if (d->esc_result) {
            ui->dialog.result = d->esc_result;
        } else {
            ui->dialog.result = d->btn_mid[0] ? 3 : (d->btn_left[0] ? 1 : 2);
        }
        ui->dialog_open = 0;
        dialog_inval();
        return 1;
    }
    if (k == GrKey_Return || k == '\n' || k == '\r') {
        int which;
        which = accept_button(d);
        if (which == 2 && !field_ready(d)) {
            plat_beep();
            return 1;
        }
        ui->dialog.result = which;
        ui->dialog_open = 0;
        dialog_inval();
        return 1;
    }
    if (ev->p2 != GRKEY_KEYCODE && ev->p2 > 1) {
        /* UTF-8 text. The field is 8.3 bytes, not composed characters. */
        return 1;
    }
    extend = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
    k = ui_field_map_nav(k, &extend);
    /* The prompt field owns every key, including the arrows.
     * Tab focuses that field and does not walk the buttons. */
    if (d->has_field && d->focus_btn == 0) {
        d->edit.focused = 1;
        if (key_is_tab(k) || key_is_backtab(k)) {
            return 1;
        }
        if (ui_field_key(d->field, &d->edit, k, extend)) {
            dialog_inval();
        }
        return 1;
    }
    if (d->has_field && (key_is_tab(k) || key_is_backtab(k))) {
        d->focus_btn = 0;
        d->edit.focused = 1;
        dialog_inval();
        return 1;
    }
    nbtn = dialog_button_ids(d, ids);
    if (nbtn > 1 && key_is_next(k)) {
        focus_move(d, 1);
        dialog_inval();
        return 1;
    }
    if (nbtn > 1 && key_is_prev(k)) {
        focus_move(d, -1);
        dialog_inval();
        return 1;
    }
    if (key_is_next(k) || key_is_prev(k)) {
        return 1;
    }
    return 0;
}

static void
modal_run(void)
{
    UiState *ui;
    GrEvent ev;
    ui = ui_get();
    g_field_drag = 0;
    focus_initial(&ui->dialog);
    dialog_inval();
    ui_frame();
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    while (ui->dialog_open) {
        ui_idle_tick();
        ui_wait_event(&ev, ui_idle_wake(ui_clock_wake_ms()));
        if (ev.type != GREV_NULL) {
            ui_dispatch(&ev);
        }
        ui_frame();
        ui_clock_refresh();
    }
    g_field_drag = 0;
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
}

static void
ok_dialog(const char *msg, const UiIcon *icon)
{
    UiState *ui;
    ui = ui_get();
    memset(&ui->dialog, 0, sizeof(ui->dialog));
    layout_dialog(&ui->dialog, UI_DIALOG_H_ALERT);
    ui->dialog.icon = icon;
    strncpy(ui->dialog.message, msg ? msg : "", UI_MSG_N - 1);
    strcpy(ui->dialog.btn_right, "OK");
    ui->dialog.default_right = 1;
    ui->dialog.result = 0;
    ui->dialog_open = 1;
    modal_run();
}

void
ui_alert(const char *msg)
{
    ok_dialog(msg, icon_info());
}

void
ui_error(const char *msg)
{
    ok_dialog(msg, icon_error());
}

int
ui_confirm(const char *msg, const char *cancel, const char *ok)
{
    UiState *ui;
    ui = ui_get();
    memset(&ui->dialog, 0, sizeof(ui->dialog));
    layout_dialog(&ui->dialog, UI_DIALOG_H_CONFIRM);
    ui->dialog.icon = icon_alert();
    strncpy(ui->dialog.message, msg ? msg : "", UI_MSG_N - 1);
    strncpy(ui->dialog.btn_left, cancel ? cancel : "Cancel", 15);
    strncpy(ui->dialog.btn_right, ok ? ok : "OK", 15);
    ui->dialog.default_right = 1;
    ui->dialog.result = 0;
    ui->dialog_open = 1;
    modal_run();
    return ui->dialog.result;
}

int
ui_confirm3(const char *msg, const char *left, const char *mid, const char *right)
{
    UiState *ui;
    ui = ui_get();
    memset(&ui->dialog, 0, sizeof(ui->dialog));
    layout_dialog(&ui->dialog, UI_DIALOG_H_CONFIRM);
    ui->dialog.icon = icon_alert();
    strncpy(ui->dialog.message, msg ? msg : "", UI_MSG_N - 1);
    strncpy(ui->dialog.btn_left, left ? left : "No", 15);
    strncpy(ui->dialog.btn_mid, mid ? mid : "Cancel", 15);
    strncpy(ui->dialog.btn_right, right ? right : "Yes", 15);
    ui->dialog.default_right = 1;
    ui->dialog.result = 0;
    ui->dialog_open = 1;
    modal_run();
    return ui->dialog.result;
}

int
ui_confirm4(const char *msg, const char *b0, const char *b1,
            const char *b2, const char *b3)
{
    UiState *ui;
    ui = ui_get();
    memset(&ui->dialog, 0, sizeof(ui->dialog));
    layout_dialog(&ui->dialog, UI_DIALOG_H_CONFIRM);
    ui->dialog.icon = icon_alert();
    strncpy(ui->dialog.message, msg ? msg : "", UI_MSG_N - 1);
    strncpy(ui->dialog.btn_left, b0 ? b0 : "Cancel", 15);
    strncpy(ui->dialog.btn_midleft, b1 ? b1 : "No to all", 15);
    strncpy(ui->dialog.btn_mid, b2 ? b2 : "Yes to all", 15);
    strncpy(ui->dialog.btn_right, b3 ? b3 : "OK", 15);
    ui->dialog.default_right = 1;
    ui->dialog.esc_result = 1;
    ui->dialog.result = 0;
    ui->dialog_open = 1;
    modal_run();
    return ui->dialog.result;
}

static int
prompt_name(const char *msg, const char *ok, const char *def, char *out, int n,
            const char *dir, int volume)
{
    UiState *ui;
    ui = ui_get();
    memset(&ui->dialog, 0, sizeof(ui->dialog));
    layout_dialog(&ui->dialog, UI_DIALOG_H_PROMPT);
    ui->dialog.icon = icon_alert();
    strncpy(ui->dialog.message, msg ? msg : "", UI_MSG_N - 1);
    strcpy(ui->dialog.btn_left, "Cancel");
    strncpy(ui->dialog.btn_right, ok ? ok : "OK", 15);
    ui->dialog.default_right = 1;
    ui->dialog.has_field = 1;
    /* Whole name selected, same box as the save dialog. */
    if (dir != NULL) {
        ui_field_name_set(ui->dialog.field, &ui->dialog.edit, def, 1, dir);
    } else {
        ui_field_set(ui->dialog.field, &ui->dialog.edit, def, 1);
    }
    if (volume) {
        ui->dialog.edit.maxlen = 11;
        ui->dialog.edit.name_mode = 3;
    }
    ui->dialog.result = 0;
    ui->dialog_open = 1;
    modal_run();
    if (ui->dialog.result == 2 && out && n > 0) {
        strncpy(out, ui->dialog.field, (size_t)n - 1);
        out[n - 1] = '\0';
        return 1;
    }
    return 0;
}

int
ui_prompt(const char *msg, const char *ok, const char *def, char *out, int n)
{
    return prompt_name(msg, ok, def, out, n, NULL, 0);
}

int
ui_prompt_name(const char *msg, const char *ok, const char *def,
                 char *out, int n, const char *dir)
{
    return prompt_name(msg, ok, def, out, n, dir, 0);
}

int
ui_prompt_volume(const char *def, char *out, int n)
{
    return prompt_name("Rename this disk (1-11 characters):", "Rename", def,
                       out, n, NULL, 1);
}
