#include "res/resources.h"
#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "platform/perf.h"
#include "platform/plat.h"

static int g_field_drag;
enum { PASSWORD_FOCUS = 5 };
static struct {
    UiTextField edit;
    char password[UI_FIELD_N];
} auth;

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
    if (d->has_field == 1) {
        *y += d->h + 2 * UI_DIALOG_FRAME - UI_DIALOG_H_PROMPT;
    } else if (d->has_field == 2) {
        *x += 80;
        *w -= 80;
        *y = d->y + d->h - 96;
    }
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
    return ui_in_rect(x, y, fx, fy, fw, fh)
           || (d->has_field == 2 && ui_in_rect(x, y, fx, fy + 26, fw, fh));
}

static int
field_ready(const UiDialog *d)
{
    if (d->has_field != 1) {
        return 1;
    }
    if (!d->allow_empty && d->field[0] == '\0') {
        return 0;
    }
    return (int)strlen(d->field) <= d->edit.maxlen
           && (!d->validate || d->validate(d->validate_ctx, d->field));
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

/* Result identities stay stable even when Cancel moves ahead of an alternate. */
static int
dialog_button_ids(const UiDialog *d, int *ids)
{
    int n;

    n = 0;
    if (d->btn_mid[0] && !d->btn_midleft[0]) {
        ids[n++] = 3;
    }
    if (d->btn_left[0]) {
        ids[n++] = 1;
    }
    if (d->btn_midleft[0]) {
        ids[n++] = 4;
    }
    if (d->btn_mid[0] && d->btn_midleft[0]) {
        ids[n++] = 3;
    }
    if (d->btn_right[0]) {
        ids[n++] = 2;
    }
    return n;
}

static const char *
button_label(const UiDialog *d, int id)
{
    if (id == 1) return d->btn_left;
    if (id == 4) return d->btn_midleft;
    if (id == 3) return d->btn_mid;
    return d->btn_right;
}

static int
button_width(const UiDialog *d, int id)
{
    int width, minimum;

    minimum = d->btn_mid[0] && !d->btn_midleft[0] ? 90 : UI_BTN_W;
    width = ui_text_width(button_label(d, id)) + 16;
    return width > minimum ? width : minimum;
}

static void
fit_buttons(UiDialog *d)
{
    int ids[4], i, n, width;

    n = dialog_button_ids(d, ids);
    width = 24 + (n - 1) * 12;
    for (i = 0; i < n; i++) {
        width += button_width(d, ids[i]);
    }
    if (width > d->w) {
        d->w = width;
        d->x = (UI_SCREEN_W - d->w) / 2;
    }
}

static void
btn_rect(const UiDialog *d, int which, int *x, int *y, int *w, int *h)
{
    int ids[4], widths[4], i, n, total, gap, cursor;

    n = dialog_button_ids(d, ids);
    total = 0;
    for (i = 0; i < n; i++) {
        widths[i] = button_width(d, ids[i]);
        total += widths[i];
    }
    gap = n > 1 ? (d->w - 24 - total) / (n - 1) : 0;
    cursor = n == 1 ? d->x + d->w - 12 - total : d->x + 12;
    *y = d->y + d->h - UI_DIALOG_BTN_Y_OFF;
    *h = UI_BTN_H;
    *x = cursor;
    *w = UI_BTN_W;
    for (i = 0; i < n; i++) {
        if (ids[i] == which) {
            *x = cursor;
            *w = widths[i];
            return;
        }
        cursor += widths[i] + gap;
    }
}

/* The prompt field is focus 0. Otherwise the ring sits on the default. */
static void
focus_initial(UiDialog *d)
{
    if (d->has_field) {
        auth.edit.focused = d->has_field == 2 && d->field[0] != 0;
        d->focus_btn = auth.edit.focused ? PASSWORD_FOCUS : 0;
        d->edit.focused = !auth.edit.focused;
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
    if (id == 0 || id == PASSWORD_FOCUS) {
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
focus_move(UiDialog *d, int dir, int include_field)
{
    int ids[5];
    int n;

    if (d->has_field == 2 && include_field) {
        static const int order[] = {0, PASSWORD_FOCUS, 1, 2};

        d->focus_btn = ui_focus_next(order, 4, d->focus_btn, dir);
        d->edit.focused = d->focus_btn == 0;
        auth.edit.focused = d->focus_btn == PASSWORD_FOCUS;
        return;
    }
    n = dialog_button_ids(d, ids + 1);
    if (d->has_field && include_field) {
        ids[0] = 0;
        d->focus_btn = ui_focus_next(ids, n + 1, d->focus_btn, dir);
    } else {
        d->focus_btn = ui_focus_next(ids + 1, n, d->focus_btn, dir);
    }
    d->edit.focused = d->has_field && d->focus_btn == 0;
}

static int
key_is_next(long k)
{
    return k == GrKey_Right || k == GrKey_Down;
}

static int
key_is_prev(long k)
{
    return k == GrKey_Left || k == GrKey_Up;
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

    ui_draw_modal_frame(ox, oy, ow, oh);

    if (d->icon) {
        ui_icon_blit(d->x + UI_DIALOG_ICON_X, d->y + UI_DIALOG_TEXT_Y, d->icon, 0);
    }

    draw_message(d);

    if (d->has_field) {
        int fx, fy, fw, fh;
        prompt_field_rect(d, &fx, &fy, &fw, &fh);
        ui_field_draw(fx, fy, fw, fh, d->field, &d->edit);
        if (d->has_field == 2) {
            ui_text(fx - 80, fy + 1, "Username", GrBlack(), GrWhite());
            ui_text(fx - 80, fy + 27, "Password", GrBlack(), GrWhite());
            ui_field_draw(fx, fy + 26, fw, fh, auth.password, &auth.edit);
        }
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
        if (d->has_field == 2 && ui_in_rect(mx, my, fx, fy + 26, fw, fh)) {
            d->focus_btn = PASSWORD_FOCUS;
            d->edit.focused = 0;
            ui_field_press(auth.password, &auth.edit, mx, my, ui_field_text_x(fx), time,
                           shift);
            g_field_drag = 1;
            ui->btn_press = 0;
            ui->tracking = UI_TRACK_NONE;
            dialog_inval();
            return;
        }
        if (ui_in_rect(mx, my, fx, fy, fw, fh)) {
            auth.edit.focused = 0;
            d->focus_btn = 0;
            ui_field_press(d->field, &d->edit, mx, my, ui_field_text_x(fx), time,
                           shift);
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
        auth.edit.focused = 0;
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
        if (d->focus_btn == PASSWORD_FOCUS) {
            ui_field_drag(auth.password, &auth.edit, mx, ui_field_text_x(fx));
        } else {
            ui_field_drag(d->field, &d->edit, mx, ui_field_text_x(fx));
        }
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
    if (which == 0 || which == PASSWORD_FOCUS) {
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
    int nbtn, ids[4], step;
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
    if (k == GrKey_Return || k == '\n' || k == '\r'
        || (k == ' ' && d->focus_btn != 0 && d->focus_btn != PASSWORD_FOCUS)) {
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
        /* This control edits single-byte text, not composed characters. */
        return 1;
    }
    step = ui_tab_direction(ev);
    if (step != 0) {
        focus_move(d, step, 1);
        dialog_inval();
        return 1;
    }
    if (d->has_field == 2 && d->focus_btn == PASSWORD_FOCUS) {
        if (ui_field_event(auth.password, &auth.edit, ev)) {
            dialog_inval();
        }
        return 1;
    }
    if (d->has_field && d->focus_btn == 0) {
        d->edit.focused = 1;
        if (ui_field_event(d->field, &d->edit, ev)) {
            dialog_inval();
        }
        return 1;
    }
    nbtn = dialog_button_ids(d, ids);
    if (nbtn > 1 && key_is_next(k)) {
        focus_move(d, 1, 0);
        dialog_inval();
        return 1;
    }
    if (nbtn > 1 && key_is_prev(k)) {
        focus_move(d, -1, 0);
        dialog_inval();
        return 1;
    }
    if (key_is_next(k) || key_is_prev(k)) {
        return 1;
    }
    return 0;
}

static void
modal_run(int (*keep_open)(void *), void *ctx)
{
    UiState *ui;
    GrEvent ev;
    ui = ui_get();
    g_field_drag = 0;
    fit_buttons(&ui->dialog);
    focus_initial(&ui->dialog);
    dialog_inval();
    ui_frame();
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    while (ui->dialog_open) {
        perf_loop_begin();
        ui_idle_tick();
        if (!ui->dialog_open || (keep_open && !keep_open(ctx))) {
            ui->dialog_open = 0;
            ui->tracking = UI_TRACK_NONE;
            ui->btn_press = 0;
            dialog_inval();
        } else {
            ui_wait_event(
                &ev, ui_idle_wake(keep_open ? GrMsecTime() + 40 : ui_clock_wake_ms()));
        }
        if (ui->dialog_open && ev.type != GREV_NULL) {
            ui_dispatch(&ev);
        }
        ui_frame();
        perf_loop_end();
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
    modal_run(NULL, NULL);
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

#ifndef FINDER_INSTALL
int
ui_question_checked(const char *message, int cancel, char *value, int capacity,
                    int (*keep_open)(void *), void *ctx)
{
    UiState *ui = ui_get();
    UiDialog *d = &ui->dialog;
    int start = 0, end, lines = 0, n, h, extra, accepted;

    if (ui->dialog_open || !message || (value && capacity < 1)) return 0;
    memset(d, 0, sizeof(*d));
    snprintf(d->message, sizeof(d->message), "%s", message);
    h = value ? UI_DIALOG_H_PROMPT : UI_DIALOG_H_CONFIRM;
    layout_dialog(d, h);
    n = strlen(d->message);
    while (start < n) {
        start = message_break(d->message, n, start, d->w - UI_DIALOG_TEXT_X - 16, &end);
        lines++;
    }
    d->icon = cancel ? icon_alert() : icon_info();
    if (cancel) {
        strcpy(d->btn_left, "Cancel");
    }
    strcpy(d->btn_right, "OK");
    d->default_right = 1;
    if (value) {
        d->has_field = d->allow_empty = 1;
        ui_field_set(d->field, &d->edit, value, 1, capacity);
    }
    extra = d->y + UI_DIALOG_TEXT_Y + lines * ui_text_height() - message_limit_y(d);
    if (extra > 0) {
        h += extra;
        layout_dialog(d, h < UI_SCREEN_H - 48 ? h : UI_SCREEN_H - 48);
    }
    ui->dialog_open = 1;
    modal_run(keep_open, ctx);
    accepted = d->result == 2;
    if (accepted && value) {
        strcpy(value, d->field);
    }
    memset(d, 0, sizeof(*d));
    return accepted;
}

int
ui_authenticate(const char *title, const char *description, const char *initial_user,
                char *user, int user_n, char *password, int password_n,
                int (*keep_open)(void *), void *ctx)
{
    UiState *ui = ui_get();
    UiDialog *d = &ui->dialog;
    int accepted, lines = 0, start = 0, end, n;
    volatile unsigned char *p;
    size_t i;

    if (!user || !password || user_n < 1 || password_n < 1 || ui->dialog_open) return 0;
    memset(d, 0, sizeof(*d));
    snprintf(d->message, sizeof(d->message), "%s\n%s", title ? title : "",
             description ? description : "");
    layout_dialog(d, 208);
    n = strlen(d->message);
    while (start < n && lines < 16) {
        start = message_break(d->message, n, start, d->w - UI_DIALOG_TEXT_X - 16, &end);
        lines++;
    }
    layout_dialog(d, 154 + (lines < 3 ? 3 : lines) * ui_text_height());
    d->icon = icon_key();
    strcpy(d->btn_left, "Cancel");
    strcpy(d->btn_right, "Login");
    d->default_right = 1;
    d->has_field = 2;
    ui_field_set(d->field, &d->edit, initial_user, 1, user_n);
    user[0] = password[0] = 0;
    ui_field_set(auth.password, &auth.edit, "", 0, password_n);
    auth.edit.masked = 1;
    ui->dialog_open = 1;
    modal_run(keep_open, ctx);
    accepted = d->result == 2;
    if (accepted) {
        strcpy(user, d->field);
        strcpy(password, auth.password);
    }
    p = (volatile unsigned char *)d;
    for (i = 0; i < sizeof(*d); i++) {
        p[i] = 0;
    }
    p = (volatile unsigned char *)&auth;
    for (i = 0; i < sizeof(auth); i++) {
        p[i] = 0;
    }
    return accepted;
}
#endif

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
    modal_run(NULL, NULL);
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
    modal_run(NULL, NULL);
    return ui->dialog.result;
}

int
ui_confirm4(const char *msg, const char *b0, const char *b1, const char *b2,
            const char *b3)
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
    modal_run(NULL, NULL);
    return ui->dialog.result;
}

int
ui_prompt_field(const char *msg, const char *ok, const char *def, char *out, int n,
                const UiTextField *options, int (*validate)(void *, const char *),
                void *ctx)
{
    UiState *ui;
    volatile char *secret;
    int accepted, i;
    ui = ui_get();
    memset(&ui->dialog, 0, sizeof(ui->dialog));
    layout_dialog(&ui->dialog, UI_DIALOG_H_PROMPT);
    ui->dialog.icon = icon_alert();
    strncpy(ui->dialog.message, msg ? msg : "", UI_MSG_N - 1);
    strcpy(ui->dialog.btn_left, "Cancel");
    strncpy(ui->dialog.btn_right, ok ? ok : "OK", 15);
    ui->dialog.default_right = 1;
    ui->dialog.has_field = 1;
    ui_field_set(ui->dialog.field, &ui->dialog.edit, def, 1, n);
    if (options) {
        if (options->maxlen < ui->dialog.edit.maxlen) {
            ui->dialog.edit.maxlen = options->maxlen;
        }
        ui->dialog.edit.accept = options->accept;
        ui->dialog.edit.accept_ctx = options->accept_ctx;
        ui->dialog.edit.byte_max = options->byte_max;
        ui->dialog.edit.masked = options->masked;
    }
    ui->dialog.validate = validate;
    ui->dialog.validate_ctx = ctx;
    ui->dialog.result = 0;
    ui->dialog_open = 1;
    modal_run(NULL, NULL);
    accepted = ui->dialog.result == 2 && out && n > 0;
    if (accepted) {
        strncpy(out, ui->dialog.field, (size_t)n - 1);
        out[n - 1] = '\0';
    }
    if (options && options->masked) {
        secret = ui->dialog.field;
        for (i = 0; i < UI_FIELD_N; i++) {
            secret[i] = '\0';
        }
        ui_field_clear_history(&ui->dialog.edit);
    }
    return accepted;
}

int
ui_prompt(const char *msg, const char *ok, const char *def, char *out, int n)
{
    return ui_prompt_field(msg, ok, def, out, n, NULL, NULL, NULL);
}
