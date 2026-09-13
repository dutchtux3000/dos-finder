#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "fs/fs.h"
#include "platform/plat.h"

static int
is_83_char(int ch)
{
    if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')
        || (ch >= '0' && ch <= '9')) {
        return 1;
    }
    return strchr("!#$%&'()-@^_`{}~", ch) != NULL;
}

static int
can_type_83(const char *cur, int ch)
{
    const char *dot;

    if (ch == '.') {
        if (cur[0] == '\0' || strchr(cur, '.') != NULL) {
            return 0;
        }
        return 1;
    }
    if (!is_83_char(ch)) {
        return 0;
    }
    dot = strchr(cur, '.');
    if (dot == NULL) {
        return (int)strlen(cur) < 8;
    }
    return (int)strlen(dot + 1) < 3;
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

static void
btn_rect(const UiDialog *d, int which, int *x, int *y, int *w, int *h)
{
    int by;
    by = d->y + d->h - UI_DIALOG_BTN_Y_OFF;
    *w = d->btn_mid[0] ? 90 : UI_BTN_W;
    *h = UI_BTN_H;
    *y = by;
    if (which == 1) {
        *x = d->x + 12;
    } else if (which == 3) {
        *x = d->x + (d->w - *w) / 2;
    } else {
        *x = d->x + d->w - 12 - *w;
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

    ui_fill_black(ox + UI_SHADOW, oy + UI_SHADOW,
                  ox + ow - 1 + UI_SHADOW, oy + oh - 1 + UI_SHADOW);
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
        fx = d->x + UI_DIALOG_TEXT_X;
        fy = d->y + UI_DIALOG_TEXT_Y + ui_text_height() + 8;
        fw = 180;
        fh = UI_FIELD_H;
        ui_fill_black(fx, fy, fx + fw - 1, fy + fh - 1);
        if (d->field[0]) {
            ui_text(fx + 2, fy + 1, d->field, GrWhite(), GrBlack());
        }
    }

    if (d->btn_left[0]) {
        btn_rect(d, 1, &bx, &by, &bw, &bh);
        ui_draw_button(bx, by, bw, bh, d->btn_left, ui->btn_press == 1, 0);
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
ui_dialog_press(int mx, int my)
{
    UiState *ui;
    UiDialog *d;
    int ox, oy, ow, oh;
    int hit;

    ui = ui_get();
    d = &ui->dialog;
    ox = d->x - UI_DIALOG_FRAME;
    oy = d->y - UI_DIALOG_FRAME;
    ow = d->w + 2 * UI_DIALOG_FRAME;
    oh = d->h + 2 * UI_DIALOG_FRAME;
    if (!ui_in_rect(mx, my, ox, oy, ow, oh)) {
        plat_beep();
        return;
    }
    hit = hit_btn(d, mx, my);
    ui->btn_press = hit;
    ui->tracking = (hit ? UI_TRACK_BTN : UI_TRACK_NONE);
    ui_mark_dirty();
}

void
ui_dialog_move(int mx, int my)
{
    UiState *ui;
    int hit;
    ui = ui_get();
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
    int L;
    ui = ui_get();
    d = &ui->dialog;
    k = ev->p1;
    if (k == GrKey_Escape || k == 27) {
        ui->dialog.result = ui->dialog.btn_mid[0] ? 3 : (ui->dialog.btn_left[0] ? 1 : 2);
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
        if (k == GrKey_BackSpace || k == 8 || k == GrKey_Delete
            || k == GrKey_Control_Backspace) {
            if (d->field_selall) {
                d->field[0] = '\0';
                d->field_selall = 0;
            } else {
                L = (int)strlen(d->field);
                if (L > 0) {
                    d->field[L - 1] = '\0';
                }
            }
            ui_mark_dirty();
            return 1;
        }
        if (k >= 0x20 && k <= 0x7E) {
            if (d->field_selall) {
                d->field[0] = '\0';
                d->field_selall = 0;
            }
            if (!can_type_83(d->field, (int)k)) {
                plat_beep();
                return 1;
            }
            L = (int)strlen(d->field);
            if (L < UI_FIELD_N - 1) {
                d->field[L] = (char)k;
                d->field[L + 1] = '\0';
                ui_mark_dirty();
            } else {
                plat_beep();
            }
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
    ui_mark_dirty();
    ui_frame();
    while (ui->dialog_open) {
        GrEventWait(&ev);
        ui_dispatch(&ev);
        if (ui->dirty || ui->tracking != UI_TRACK_NONE) {
            ui_frame();
        }
    }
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
    ui->dialog.field_selall = 1;
    if (def) {
        strncpy(ui->dialog.field, def, UI_FIELD_N - 1);
        ui->dialog.field[UI_FIELD_N - 1] = '\0';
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
