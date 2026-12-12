#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ui/finderui.h"

#undef UI_SCREEN_W
#undef UI_SCREEN_H
#define UI_SCREEN_W 640
#define UI_SCREEN_H 480
#include "../src/ui/ui_dialog.c"

static UiState state;
UiState *
ui_get(void)
{
    return &state;
}
int
ui_text_width(const char *s)
{
    return (int)strlen(s) * 8;
}
int
ui_in_rect(int x, int y, int bx, int by, int w, int h)
{
    return x >= bx && y >= by && x < bx + w && y < by + h;
}
void
ui_invalidate(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    assert(w > 0 && h > 0);
}
void
plat_beep(void)
{
    assert(0);
}
int
ui_field_event(char *text, UiTextField *f, const GrEvent *ev)
{
    (void)text;
    (void)f;
    (void)ev;
    assert(0);
    return 0;
}

static void
check_row(UiDialog *d, const int *expected, int n, int minimum)
{
    int ids[4], i, x, y, w, h, previous;

    fit_buttons(d);
    assert(dialog_button_ids(d, ids) == n);
    previous = d->x;
    for (i = 0; i < n; i++) {
        assert(ids[i] == expected[i]);
        btn_rect(d, ids[i], &x, &y, &w, &h);
        assert(x >= previous && x + w <= d->x + d->w - 12);
        assert(w >= minimum && w >= ui_text_width(button_label(d, ids[i])) + 16);
        assert(h == UI_BTN_H);
        assert(hit_btn(d, x + w - 1, y + h - 1) == ids[i]);
        assert(hit_btn(d, x + w, y + h - 1) == 0);
        previous = x + w + 8;
        state.tracking = UI_TRACK_BTN;
        state.btn_press = ids[i];
        state.dialog_open = 1;
        ui_dialog_release(x + w - 1, y + h - 1);
        assert(!state.dialog_open && d->result == ids[i]);
    }
    focus_initial(d);
    assert(d->focus_btn == 2);
    focus_move(d, 1, 0);
    assert(d->focus_btn == expected[0]);
    focus_move(d, -1, 0);
    assert(d->focus_btn == 2);
}

static void
check_key(UiDialog *d, long key, int result)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = key;
    state.dialog_open = 1;
    assert(ui_dialog_handle_key(&ev));
    assert(!state.dialog_open && d->result == result);
}

int
main(void)
{
    UiDialog *d;
    static const int two[] = {1, 2};
    static const int three[] = {3, 1, 2};
    static const int four[] = {1, 4, 3, 2};
    static const int one[] = {2};

    d = &state.dialog;
    layout_dialog(d, UI_DIALOG_H_CONFIRM);
    strcpy(d->btn_left, "Cancel");
    strcpy(d->btn_right, "Quit");
    d->default_right = 1;
    check_row(d, two, 2, UI_BTN_W);
    check_key(d, GrKey_Return, 2);
    check_key(d, GrKey_Escape, 1);

    strcpy(d->btn_left, "Don't Save");
    strcpy(d->btn_mid, "Cancel");
    strcpy(d->btn_right, "Save");
    check_row(d, three, 3, 90);
    check_key(d, GrKey_Escape, 3);
    d->focus_btn = 1;
    check_key(d, GrKey_Return, 1);

    strcpy(d->btn_left, "Cancel");
    strcpy(d->btn_midleft, "No to all");
    strcpy(d->btn_mid, "Yes to all");
    strcpy(d->btn_right, "OK");
    d->esc_result = 1;
    check_row(d, four, 4, UI_BTN_W);
    check_key(d, GrKey_Escape, 1);
    /* A wide row grows the frame instead of overlapping buttons. */
    strcpy(d->btn_left, "123456789012345");
    strcpy(d->btn_midleft, d->btn_left);
    strcpy(d->btn_mid, d->btn_left);
    strcpy(d->btn_right, d->btn_left);
    check_row(d, four, 4, UI_BTN_W);
    assert(d->x - UI_DIALOG_FRAME >= 0);
    assert(d->x + d->w + UI_DIALOG_FRAME <= UI_SCREEN_W);

    memset(d, 0, sizeof(*d));
    layout_dialog(d, UI_DIALOG_H_ALERT);
    strcpy(d->btn_right, "OK");
    d->default_right = 1;
    check_row(d, one, 1, UI_BTN_W);
    layout_dialog(d, UI_DIALOG_H_PROMPT);
    strcpy(d->btn_left, "Cancel");
    strcpy(d->btn_right, "OK");
    d->default_right = 1;
    d->has_field = 1;
    focus_initial(d);
    assert(d->focus_btn == 0 && d->edit.focused);
    {
        GrEvent ev;

        memset(&ev, 0, sizeof(ev));
        ev.type = GREV_KEY;
        ev.p1 = GrKey_Tab;
        assert(ui_dialog_handle_key(&ev) && d->focus_btn == 1 && !d->edit.focused);
        assert(ui_dialog_handle_key(&ev) && d->focus_btn == 2);
        assert(ui_dialog_handle_key(&ev) && d->focus_btn == 0 && d->edit.focused);
        ev.kbstat = GRKBS_SHIFT;
        assert(ui_dialog_handle_key(&ev) && d->focus_btn == 2);
    }
    puts("Dialog order, label sizing, hit testing, focus, and results passed");
    return 0;
}
