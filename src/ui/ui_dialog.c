#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "fs/fs.h"
#include "platform/plat.h"

static int g_field_drag;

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
    return fs_valid_83(d->field);
}

static void
layout_dialog(UiDialog *d, int h)
{
    d->w = UI_DIALOG_W - 2 * UI_DIALOG_FRAME;
    d->h = h - 2 * UI_DIALOG_FRAME;
    d->x = (UI_SCREEN_W - UI_DIALOG_W) / 2 + UI_DIALOG_FRAME;
    d->y = (UI_SCREEN_H - h) / 2 + UI_DIALOG_FRAME;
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

void
ui_draw_dialog(void)
{
    UiState *ui;
    UiDialog *d;
    int ox, oy, ow, oh;
    int bx, by, bw, bh;
    int wrap_w, line_y, i, n, start, col, ch;
    char line[64];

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
    GrBox(ox + 2, oy + 2, ox + ow - 3, oy + oh - 3, GrBlack());
    ui_fill_white(d->x, d->y, d->x + d->w - 1, d->y + d->h - 1);

    if (d->icon) {
        ui_icon_blit(d->x + UI_DIALOG_ICON_X, d->y + UI_DIALOG_TEXT_Y, d->icon, 0);
    }

    wrap_w = d->w - UI_DIALOG_TEXT_X - 16;
    line_y = d->y + UI_DIALOG_TEXT_Y;
    n = (int)strlen(d->message);
    start = 0;
    col = 0;
    i = 0;
    while (start < n) {
        ch = d->message[i];
        if (ch == '\0' || ch == '\n' || ui_text_width(d->message + start) > wrap_w) {
            int len;
            if (ch == '\0' || ch == '\n') {
                len = i - start;
            } else {
                len = col > 0 ? col : 1;
                i = start + len;
            }
            if (len > 63) {
                len = 63;
            }
            memcpy(line, d->message + start, (size_t)len);
            line[len] = '\0';
            ui_text(d->x + UI_DIALOG_TEXT_X, line_y, line, GrBlack(), GrWhite());
            line_y += ui_text_height();
            if (ch == '\n') {
                i++;
            }
            start = i;
            col = 0;
            if (ch == '\0') {
                break;
            }
            continue;
        }
        i++;
        col++;
        if (d->message[i] == '\0') {
            int len = i - start;
            if (len > 63) {
                len = 63;
            }
            memcpy(line, d->message + start, (size_t)len);
            line[len] = '\0';
            ui_text(d->x + UI_DIALOG_TEXT_X, line_y, line, GrBlack(), GrWhite());
            break;
        }
    }

    if (d->has_field) {
        int fx, fy, fw, fh;
        prompt_field_rect(d, &fx, &fy, &fw, &fh);
        ui_field_draw(fx, fy, fw, fh, d->field, &d->edit);
    }

    if (d->btn_left[0]) {
        btn_rect(d, 1, &bx, &by, &bw, &bh);
        ui_draw_button(bx, by, bw, bh, d->btn_left, ui->btn_press == 1, 0);
    }
    if (d->btn_midleft[0]) {
        btn_rect(d, 4, &bx, &by, &bw, &bh);
        ui_draw_button(bx, by, bw, bh, d->btn_midleft, ui->btn_press == 4, 0);
    }
    if (d->btn_mid[0]) {
        btn_rect(d, 3, &bx, &by, &bw, &bh);
        ui_draw_button(bx, by, bw, bh, d->btn_mid, ui->btn_press == 3, 0);
    }
    if (d->btn_right[0]) {
        btn_rect(d, 2, &bx, &by, &bw, &bh);
        ui_draw_button(bx, by, bw, bh, d->btn_right, ui->btn_press == 2,
                       d->default_right);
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
            ui_field_press(d->field, &d->edit, mx, my, ui_field_text_x(fx),
                           time, shift);
            g_field_drag = 1;
            ui->btn_press = 0;
            ui->tracking = UI_TRACK_NONE;
            return;
        }
    }
    g_field_drag = 0;
    hit = hit_btn(d, mx, my);
    ui->btn_press = hit;
    ui->tracking = (hit ? UI_TRACK_BTN : UI_TRACK_NONE);
    ui_mark_dirty();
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
    ui_mark_dirty();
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
    ui_mark_dirty();
}

int
ui_dialog_handle_key(GrEvent *ev)
{
    UiState *ui;
    UiDialog *d;
    long k;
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
        ui_mark_dirty();
        return 1;
    }
    if (k == GrKey_Return || k == '\n' || k == '\r') {
        if (!field_ready(d)) {
            plat_beep();
            return 1;
        }
        ui->dialog.result = ui->dialog.default_right ? 2 : 1;
        ui->dialog_open = 0;
        ui_mark_dirty();
        return 1;
    }
    if (d->has_field) {
        int extend;
        if (ev->p2 != GRKEY_KEYCODE && ev->p2 > 1) {
            /* UTF-8 text. The field is 8.3 bytes, not composed characters. */
            return 1;
        }
        extend = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
        k = ui_field_map_nav(k, &extend);
        if (ui_field_key(d->field, &d->edit, k, extend)) {
            ui_mark_dirty();
            return 1;
        }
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
    ui_mark_dirty();
    ui_frame();
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    while (ui->dialog_open) {
        GrEventWait(&ev);
        ui_dispatch(&ev);
        if (ui->dirty || ui->tracking != UI_TRACK_NONE) {
            ui_frame();
        }
    }
    g_field_drag = 0;
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
}

void
ui_alert(const char *msg)
{
    UiState *ui;
    ui = ui_get();
    memset(&ui->dialog, 0, sizeof(ui->dialog));
    layout_dialog(&ui->dialog, UI_DIALOG_H_ALERT);
    ui->dialog.icon = icon_alert();
    strncpy(ui->dialog.message, msg ? msg : "", UI_MSG_N - 1);
    strcpy(ui->dialog.btn_right, "OK");
    ui->dialog.default_right = 1;
    ui->dialog.result = 0;
    ui->dialog_open = 1;
    modal_run();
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

int
ui_prompt(const char *msg, const char *ok, const char *def, char *out, int n)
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
    ui_field_set(ui->dialog.field, &ui->dialog.edit, def, 1);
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
