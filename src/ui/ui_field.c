#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "ui/input_backend.h"
#include "text/word.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"

/* Standard single-line text cell (PC8x14). */
#define FIELD_CHW 8
#define FIELD_CHH 14

static int
field_lo(const UiTextField *f)
{
    return f->sel_a < f->sel_b ? f->sel_a : f->sel_b;
}

static int
field_hi(const UiTextField *f)
{
    return f->sel_a < f->sel_b ? f->sel_b : f->sel_a;
}

static void
field_clamp(char *text, UiTextField *f)
{
    int n;

    n = (int)strlen(text);
    if (f->caret < 0) {
        f->caret = 0;
    }
    if (f->caret > n) {
        f->caret = n;
    }
    if (f->sel_a < 0) {
        f->sel_a = 0;
    }
    if (f->sel_b < 0) {
        f->sel_b = 0;
    }
    if (f->sel_a > n) {
        f->sel_a = n;
    }
    if (f->sel_b > n) {
        f->sel_b = n;
    }
}

enum {
    FIELD_EDIT_STEP,
    FIELD_EDIT_TYPE,
    FIELD_EDIT_SPACE,
    FIELD_EDIT_BACKSPACE,
    FIELD_EDIT_DELETE
};

static void
erase_snapshot(UiTextField *f, int index)
{
    volatile unsigned char *bytes;
    unsigned i;
    UiFieldSnapshot *snapshot = &f->history[index];

    if (f->area_history) {
        memset(f->area_history[index], 0, UI_AREA_N);
    }
    if (f->long_history) {
        bytes = (volatile unsigned char *)f->long_history->text[index];
        for (i = 0; i < UI_LONG_FIELD_N; i++) {
            bytes[i] = 0;
        }
    }
    bytes = (volatile unsigned char *)snapshot;
    for (i = 0; i < sizeof(*snapshot); i++) {
        bytes[i] = 0;
    }
}

void
ui_field_clear_history(UiTextField *f)
{
    int i;

    for (i = 0; i < UI_FIELD_HISTORY; i++) {
        erase_snapshot(f, i);
    }
    f->undo_count = f->undo_pos = 0;
    f->undo_group = FIELD_EDIT_STEP;
}

static void
snapshot_field(UiTextField *f, int index, const char *text)
{
    UiFieldSnapshot *snapshot = &f->history[index];

    strcpy(f->area_history   ? f->area_history[index]
           : f->long_history ? f->long_history->text[index]
                             : snapshot->text,
           text);
    snapshot->caret = f->caret;
    snapshot->sel_a = f->sel_a;
    snapshot->sel_b = f->sel_b;
}

static void
remember_edit(const char *text, UiTextField *f, int kind, int next_caret)
{
    int can_merge, i;

    can_merge = kind != FIELD_EDIT_STEP && f->undo_pos > 0
                && f->undo_pos == f->undo_count && f->caret == f->undo_caret
                && f->sel_a == f->sel_b
                && (kind == f->undo_group
                    || (kind == FIELD_EDIT_SPACE && f->undo_group == FIELD_EDIT_TYPE));
    if (!can_merge) {
        for (i = f->undo_pos; i < f->undo_count; i++) {
            erase_snapshot(f, i);
        }
        f->undo_count = f->undo_pos;
        if (f->undo_pos == UI_FIELD_HISTORY) {
            memmove(f->history, f->history + 1,
                    (UI_FIELD_HISTORY - 1) * sizeof(f->history[0]));
            if (f->area_history) {
                memmove(f->area_history, f->area_history + 1,
                        (UI_FIELD_HISTORY - 1) * UI_AREA_N);
            }
            if (f->long_history) {
                memmove(f->long_history->text, f->long_history->text + 1,
                        (UI_FIELD_HISTORY - 1) * UI_LONG_FIELD_N);
            }
            f->undo_pos--;
        }
        erase_snapshot(f, f->undo_pos);
        snapshot_field(f, f->undo_pos++, text);
        f->undo_count = f->undo_pos;
    }
    f->undo_caret = next_caret;
    f->undo_group = kind == FIELD_EDIT_SPACE ? FIELD_EDIT_STEP : kind;
}

static void
restore_edit(char *text, UiTextField *f, int redo)
{
    UiFieldSnapshot *target;
    char current[UI_AREA_N], *saved;
    int caret, a, b;
    int index, length;

    f->undo_group = FIELD_EDIT_STEP;
    index = redo ? f->undo_pos : f->undo_pos - 1;
    if (index < 0 || index >= f->undo_count) return;
    target = &f->history[index];
    saved = f->area_history   ? f->area_history[index]
            : f->long_history ? f->long_history->text[index]
                              : target->text;
    length = (int)strlen(saved);
    if (length > f->maxlen || (f->accept && !f->accept(f->accept_ctx, saved))) {
        plat_beep();
        return;
    }
    strcpy(current, saved);
    caret = target->caret;
    a = target->sel_a;
    b = target->sel_b;
    snapshot_field(f, index, text);
    strcpy(text, current);
    f->caret = caret;
    f->sel_a = a;
    f->sel_b = b;
    if (f->masked) {
        volatile char *bytes = current;

        while (length > 0) {
            bytes[--length] = 0;
        }
    }
    f->undo_pos += redo ? 1 : -1;
}

void
ui_field_set(char *text, UiTextField *f, const char *name, int select_all, int capacity)
{
    ui_field_set_long(text, f, name, select_all, capacity, NULL);
}

void
ui_field_set_long(char *text, UiTextField *f, const char *name, int select_all,
                  int capacity, UiLongHistory *history)
{
    int n, limit = history ? UI_LONG_FIELD_N : UI_FIELD_N;

    if (text == NULL || f == NULL) {
        return;
    }
    if (name == NULL) {
        name = "";
    }
    if (capacity < 1) return;
    f->area_history = NULL;
    f->readonly = 0;
    f->long_history = history;
    if (capacity > limit) {
        capacity = limit;
    }
    ui_field_clear_history(f);
    memmove(text, name,
            strlen(name) < (size_t)capacity ? strlen(name) + 1 : (size_t)capacity);
    text[capacity - 1] = '\0';
    n = (int)strlen(text);
    if (select_all && n > 0) {
        f->sel_a = 0;
        f->sel_b = n;
        f->caret = n;
    } else {
        f->caret = n;
        f->sel_a = n;
        f->sel_b = n;
    }
    f->focused = 1;
    f->maxlen = capacity - 1;
    f->accept = NULL;
    f->accept_ctx = NULL;
    f->byte_max = 255;
    f->scroll = 0;
    f->columns = 0;
}

/* Record the old text only after the caller-supplied filter accepts the edit. */
static int
field_apply(char *text, UiTextField *f, int a, int b, const char *ins, int kind)
{
    char tmp[UI_AREA_N];
    int n, L, insl;

    L = (int)strlen(text);
    insl = (ins != NULL) ? (int)strlen(ins) : 0;
    n = a + insl + (L - b);
    if (n >= (int)sizeof(tmp) || n > f->maxlen) {
        return 0;
    }
    memcpy(tmp, text, (size_t)a);
    if (insl > 0) {
        memcpy(tmp + a, ins, (size_t)insl);
    }
    memcpy(tmp + a + insl, text + b, (size_t)(L - b));
    tmp[n] = '\0';
    if (f->accept && !f->accept(f->accept_ctx, tmp)) return 0;
    if (strcmp(text, tmp) != 0) {
        remember_edit(text, f, kind, a + insl);
    } else {
        f->undo_group = FIELD_EDIT_STEP;
    }
    memcpy(text, tmp, (size_t)n + 1);
    f->caret = a + insl;
    f->sel_a = f->caret;
    f->sel_b = f->caret;
    return 1;
}

int
ui_field_replace_all(char *text, UiTextField *f, const char *value)
{
    field_clamp(text, f);
    return field_apply(text, f, 0, (int)strlen(text), value, FIELD_EDIT_STEP);
}

static void
field_move(char *text, UiTextField *f, int pos, int extend)
{
    int n;

    f->undo_group = FIELD_EDIT_STEP;
    n = (int)strlen(text);
    if (pos < 0) {
        pos = 0;
    }
    if (pos > n) {
        pos = n;
    }
    f->caret = pos;
    if (extend) {
        f->sel_b = pos;
    } else {
        f->sel_a = pos;
        f->sel_b = pos;
    }
}

static void
field_select_word(char *text, UiTextField *f)
{
    int a, b, n;

    field_clamp(text, f);
    n = (int)strlen(text);
    a = f->caret;
    b = a;
    while (a > 0 && text_word_byte((unsigned char)text[a - 1])) {
        a--;
    }
    while (b < n && text_word_byte((unsigned char)text[b])) {
        b++;
    }
    f->sel_a = a;
    f->sel_b = b;
    f->caret = b;
}

static int
field_chw(const UiTextField *f)
{
    if (f != NULL && f->cell_w > 0) {
        return f->cell_w;
    }
    return FIELD_CHW;
}

static int
field_chh(const UiTextField *f)
{
    if (f != NULL && f->cell_h > 0) {
        return f->cell_h;
    }
    return FIELD_CHH;
}

static GrFont *
field_face(const UiTextField *f)
{
    if (f != NULL && f->face != NULL) {
        return f->face;
    }
    return &GrFont_PC8x14;
}

static int
field_col(int mx, int text_x, int len, int chw)
{
    int col;

    if (chw < 1) {
        chw = FIELD_CHW;
    }
    if (mx < text_x) {
        return 0;
    }
    col = (mx - text_x) / chw;
    if (col < 0) {
        col = 0;
    }
    if (col > len) {
        col = len;
    }
    return col;
}

int
ui_field_text_x(int box_x)
{
    return box_x + 2;
}

int
ui_field_text_y(int box_y, int box_h)
{
    return box_y + (box_h - FIELD_CHH) / 2;
}

static void
field_copy(char *text, UiTextField *f)
{
    int a, b;

    field_clamp(text, f);
    a = field_lo(f);
    b = field_hi(f);
    if (b <= a) {
        plat_beep();
        return;
    }
    plat_clip_put(text + a, b - a);
}

static void
field_cut(char *text, UiTextField *f)
{
    int a, b;

    field_clamp(text, f);
    a = field_lo(f);
    b = field_hi(f);
    if (b <= a) {
        plat_beep();
        return;
    }
    plat_clip_put(text + a, b - a);
    if (!field_apply(text, f, a, b, "", FIELD_EDIT_STEP)) {
        plat_beep();
    }
}

static void
field_paste(char *text, UiTextField *f)
{
    char raw[UI_AREA_N + 1];
    int n, i, o;

    n = plat_clip_get(raw, f->area_history   ? UI_AREA_N
                           : f->long_history ? UI_LONG_FIELD_N
                                             : UI_FIELD_N - 1);
    if (n <= 0 || n >= UI_AREA_N) {
        plat_beep();
        return;
    }
    o = 0;
    for (i = 0; i < n && o < UI_AREA_N; i++) {
        if (f->area_history && (raw[i] == '\r' || raw[i] == '\n')) {
            if (raw[i] == '\r' && i + 1 < n && raw[i + 1] == '\n') i++;
            raw[o++] = '\n';
            continue;
        }
        if (raw[i] == '\0' || raw[i] == '\r' || raw[i] == '\n') {
            break;
        }
        if ((unsigned char)raw[i] < 0x20) {
            continue;
        }
        raw[o++] = raw[i];
    }
    raw[o] = '\0';
    if (o == 0
        || !field_apply(text, f, field_lo(f), field_hi(f), raw, FIELD_EDIT_STEP)) {
        plat_beep();
    }
}

/* Linux reports Shift+arrows as GrKey_Shift_*; DOS keeps the plain
 * key and sets GRKBS_SHIFT. Both should extend the selection. */
long
ui_field_map_nav(long k, int *extend)
{
    switch (k) {
    case GrKey_Shift_Left:
        *extend = 1;
        return GrKey_Left;
    case GrKey_Shift_Right:
        *extend = 1;
        return GrKey_Right;
    case GrKey_Shift_Up:
        *extend = 1;
        return GrKey_Up;
    case GrKey_Shift_Down:
        *extend = 1;
        return GrKey_Down;
    case GrKey_Shift_Home:
        *extend = 1;
        return GrKey_Home;
    case GrKey_Shift_End:
        *extend = 1;
        return GrKey_End;
    case GrKey_Shift_PageUp:
        *extend = 1;
        return GrKey_PageUp;
    case GrKey_Shift_PageDown:
        *extend = 1;
        return GrKey_PageDown;
    default:
        return k;
    }
}

int
ui_field_input(char *text, UiTextField *field, const UiInputEvent *ev)
{
    long key;
    int extend;

    if (ev->type != UI_INPUT_KEY || (ev->modifiers & GRKBS_ALT)) return 0;
    if (ev->key_bytes > 1) return 1;
    key = ev->key;
    extend = (ev->modifiers & GRKBS_SHIFT) != 0;
    key = ui_field_map_nav(key, &extend);
    if (ev->modifiers & GRKBS_CTRL) {
        if (key == GrKey_Left) {
            key = GrKey_Control_Left;
        }
        if (key == GrKey_Right) {
            key = GrKey_Control_Right;
        }
        if (key == GrKey_Home) {
            key = GrKey_Control_Home;
        }
        if (key == GrKey_End) {
            key = GrKey_Control_End;
        }
        if (key != GrKey_Control_A && key != GrKey_Control_C && key != GrKey_Control_X
            && key != GrKey_Control_V && key != GrKey_Control_Z
            && key != GrKey_Control_Y && key != GrKey_Control_Left
            && key != GrKey_Control_Right && key != GrKey_Control_Home
            && key != GrKey_Control_End && key != GrKey_Control_Backspace
            && key != GrKey_Delete && key != 0x7F) {
            return 0;
        }
    }
    return ui_field_key(text, field, key, extend);
}

int
ui_field_event(char *text, UiTextField *field, const GrEvent *ev)
{
    UiInputEvent input = ui_input_from_event(ev);

    return ui_field_input(text, field, &input);
}

/* 1 if the field consumed the key. Up and Down return 0.
 * Save keeps those keys in the field. The installer uses Down
 * to leave for the drive list. */
int
ui_field_key(char *text, UiTextField *f, long k, int extend)
{
    int n, a, b, kind;
    char ch[2];

    if (text == NULL || f == NULL) {
        return 0;
    }
    field_clamp(text, f);
    n = (int)strlen(text);
    if (k == GrKey_Left) {
        field_move(text, f, f->caret - 1, extend);
        return 1;
    }
    if (k == GrKey_Right) {
        field_move(text, f, f->caret + 1, extend);
        return 1;
    }
    if (k == GrKey_Control_Left) {
        field_move(text, f, text_word_prev(text, f->caret), extend);
        return 1;
    }
    if (k == GrKey_Control_Right) {
        field_move(text, f, text_word_next(text, n, f->caret), extend);
        return 1;
    }
    if (k == GrKey_Home || k == GrKey_Control_Home) {
        field_move(text, f, 0, extend);
        return 1;
    }
    if (k == GrKey_End || k == GrKey_Control_End) {
        field_move(text, f, n, extend);
        return 1;
    }
    if (f->readonly && k != GrKey_Control_A && k != GrKey_Control_C) {
        return k == GrKey_Delete || k == GrKey_Control_Backspace || k == GrKey_BackSpace
               || (k >= 0 && k <= 255);
    }
    if (k == GrKey_Control_Z || k == GrKey_Control_Y) {
        restore_edit(text, f, k == GrKey_Control_Y || extend);
        return 1;
    }
    a = field_lo(f);
    b = field_hi(f);
    if (a == b) {
        a = b = f->caret;
    }
    if (k == GrKey_BackSpace || k == 8) {
        kind = a == b ? FIELD_EDIT_BACKSPACE : FIELD_EDIT_STEP;
        if (a == b && a > 0) {
            a--;
        }
        if (a != b && !field_apply(text, f, a, b, "", kind)) {
            plat_beep();
        }
        return 1;
    }
    /* Linux Delete is often ASCII 0x7F (p2 == 1). DOS Delete is GrKey_Delete. */
    if (k == GrKey_Delete || k == 0x7F || k == GrKey_Control_Backspace) {
        kind = a == b ? FIELD_EDIT_DELETE : FIELD_EDIT_STEP;
        if (a == b && b < n) {
            b++;
        }
        if (a != b && !field_apply(text, f, a, b, "", kind)) {
            plat_beep();
        }
        return 1;
    }
    if (k == GrKey_Control_A) {
        f->undo_group = FIELD_EDIT_STEP;
        f->sel_a = 0;
        f->sel_b = n;
        f->caret = n;
        return 1;
    }
    if (k == GrKey_Control_C) {
        f->undo_group = FIELD_EDIT_STEP;
        if (!f->masked) {
            field_copy(text, f);
        }
        return 1;
    }
    if (k == GrKey_Control_X) {
        if (!f->masked) {
            field_cut(text, f);
        } else if (b > a) {
            field_apply(text, f, a, b, "", FIELD_EDIT_STEP);
        }
        return 1;
    }
    if (k == GrKey_Control_V) {
        field_paste(text, f);
        return 1;
    }
    if (k >= 0x20 && k <= (f->byte_max > 0 ? f->byte_max : 255) && k != 0x7F) {
        ch[0] = (char)k;
        ch[1] = '\0';
        kind = k == ' ' ? FIELD_EDIT_SPACE : FIELD_EDIT_TYPE;
        if (!field_apply(text, f, a, b, ch, kind)) {
            plat_beep();
        }
        return 1;
    }
    return 0;
}

int
ui_field_scroll(UiTextField *f, int width)
{
    int columns;

    columns = (width - 5) / field_chw(f);
    if (columns < 1) {
        columns = 1;
    }
    f->columns = columns;
    if (f->caret < f->scroll) {
        f->scroll = f->caret;
    }
    if (f->caret > f->scroll + columns) {
        f->scroll = f->caret - columns;
    }
    return f->scroll;
}

void
ui_field_draw(int x, int y, int w, int h, const char *text, UiTextField *f)
{
    int i, n, tx, ty, lo, hi, selected, caret, focused, start, columns;
    int chw, chh;
    char chs[2];
    GrColor fg, bg;
    GrFont *face;

    ui_fill_white(x, y, x + w - 1, y + h - 1);
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
    if (text == NULL) {
        text = "";
    }
    n = (int)strlen(text);
    lo = 0;
    hi = 0;
    caret = 0;
    focused = 0;
    if (f != NULL) {
        lo = field_lo(f);
        hi = field_hi(f);
        caret = f->caret;
        focused = f->focused;
    }
    if (lo < 0) {
        lo = 0;
    }
    if (hi > n) {
        hi = n;
    }
    if (caret < 0) {
        caret = 0;
    }
    if (caret > n) {
        caret = n;
    }
    chw = field_chw(f);
    chh = field_chh(f);
    face = field_face(f);
    start = f != NULL ? ui_field_scroll(f, w) : 0;
    columns = f != NULL ? f->columns : (w - 5) / chw;
    tx = ui_field_text_x(x);
    ty = y + (h - chh) / 2;
    chs[1] = '\0';
    for (i = start; i < n && i < start + columns; i++) {
        selected = (focused && hi > lo && i >= lo && i < hi);
        fg = selected ? GrWhite() : GrBlack();
        bg = selected ? GrBlack() : GrWhite();
        if (selected) {
            ui_fill_black(tx, ty, tx + chw - 1, ty + chh - 1);
        }
        chs[0] = f && f->masked ? '*' : text[i];
        ui_text_font(face, tx, ty, chs, fg, bg);
        tx += chw;
    }
    if (focused && lo == hi) {
        tx = ui_field_text_x(x) + (caret - start) * chw;
        if (ui_caret_visible(f, tx, ty, chh - 1)) {
            GrVLine(tx, ty, ty + chh - 2, GrBlack());
        }
    }
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
}

/* Route repainting through the field owner, including custom modals.
 * A field that stores its rectangle repaints only that box. The owner
 * still invalidates a focus ring that sits outside the box. */
static void
field_inval(const UiTextField *f)
{
    UiState *ui;
    UiDialog *d;

    ui = ui_get();
    if (ui->dialog_open) {
        d = &ui->dialog;
        ui_invalidate(d->x - UI_DIALOG_FRAME, d->y - UI_DIALOG_FRAME,
                      d->w + 2 * UI_DIALOG_FRAME + UI_SHADOW,
                      d->h + 2 * UI_DIALOG_FRAME + UI_SHADOW);
        return;
    }
    if (ui->modal.open) {
        if (ui->modal.invalidate != NULL) {
            ui->modal.invalidate();
            return;
        }
        ui_mark_dirty();
        return;
    }
    if (f != NULL && f->w > 0 && f->h > 0) {
        ui_invalidate(f->x, f->y, f->w, f->h);
        return;
    }
    if (ui->active_win >= 0 && ui->active_win < UI_MAX_WINDOWS
        && ui->windows[ui->active_win].in_use) {
        ui_invalidate_window(&ui->windows[ui->active_win]);
        return;
    }
    ui_mark_dirty();
}

void
ui_field_press(char *text, UiTextField *f, int mx, int my, int text_x, long time,
               int shift)
{
    UiState *ui;
    int idx, n;

    if (text == NULL || f == NULL) {
        return;
    }
    f->focused = 1;
    f->undo_group = FIELD_EDIT_STEP;
    ui = ui_get();
    n = (int)strlen(text);
    idx = field_col(mx, text_x - f->scroll * field_chw(f), n, field_chw(f));
    if (time - ui->last_click_time < (long)ui_dblclick_ms() && mx - ui->last_click_x < 4
        && mx - ui->last_click_x > -4 && my - ui->last_click_y < 4
        && my - ui->last_click_y > -4) {
        f->caret = idx;
        field_select_word(text, f);
    } else if (shift) {
        f->sel_b = idx;
        f->caret = idx;
    } else {
        f->caret = idx;
        f->sel_a = idx;
        f->sel_b = idx;
    }
    ui->last_click_time = time;
    ui->last_click_x = mx;
    ui->last_click_y = my;
    field_inval(f);
}

void
ui_field_drag(char *text, UiTextField *f, int mx, int text_x)
{
    int idx;

    if (text == NULL || f == NULL) {
        return;
    }
    idx = field_col(mx, text_x - f->scroll * field_chw(f), (int)strlen(text),
                    field_chw(f));
    f->caret = idx;
    f->sel_b = idx;
    field_inval(f);
}

/* A compact multiline field shares selection, undo, word movement and
 * clipboard operations with single-line fields. Only LF is stored. */
typedef struct {
    int cols, visible, rows, caret_row, caret_col;
} AreaLayout;

static int
area_next(const char *text, int start, int cols)
{
    int p = start;

    while (text[p] && text[p] != '\n' && p - start < cols) {
        p++;
    }
    if (text[p] == '\n') {
        return p + 1;
    }
    return text[p] ? p : -1;
}

static AreaLayout
area_layout(UiTextArea *a, UiBox b)
{
    AreaLayout l = {0};
    int pos, pass;

    l.visible = (b.h - 4) / 10;
    if (l.visible < 1) {
        l.visible = 1;
    }
    for (pass = 0; pass < 2; pass++) {
        l.cols = (b.w - 5 - pass * UI_SCROLL_W) / 6;
        if (l.cols < 1) {
            l.cols = 1;
        }
        l.rows = 0;
        for (pos = 0; pos >= 0; pos = area_next(a->text, pos, l.cols)) {
            if (pos <= a->field.caret) {
                l.caret_row = l.rows;
                l.caret_col = a->field.caret - pos;
            }
            l.rows++;
        }
        if (l.rows <= l.visible) {
            break;
        }
    }
    if (a->top > l.rows - l.visible) {
        a->top = l.rows - l.visible;
    }
    if (a->top < 0) {
        a->top = 0;
    }
    return l;
}

static int
area_index(const char *text, AreaLayout l, int row, int col)
{
    int start = 0, next;

    if (row >= l.rows) {
        return (int)strlen(text);
    }
    while (row-- > 0) {
        start = area_next(text, start, l.cols);
    }
    next = area_next(text, start, l.cols);
    if (col < 0) {
        col = 0;
    }
    if (next < 0) {
        next = (int)strlen(text) + 1;
    }
    return start + col >= next ? next - 1 : start + col;
}

void
ui_area_set(UiTextArea *a, const char *text, int readonly)
{
    memset(a, 0, sizeof(*a));
    snprintf(a->text, sizeof(a->text), "%s", text);
    a->field.maxlen = UI_AREA_N - 1;
    a->field.area_history = a->history;
    a->field.readonly = readonly;
    a->field.cell_w = 6;
    a->field.cell_h = 8;
}

void
ui_area_draw(UiTextArea *a, UiBox b, int focus)
{
    AreaLayout l = area_layout(a, b);
    UiTextField *f = &a->field;
    int row, pos, col, x, y, selected;
    char ch[2] = {0};

    f->focused = focus;
    ui_fill_white(b.x, b.y, b.x + b.w - 1, b.y + b.h - 1);
    GrBox(b.x, b.y, b.x + b.w - 1, b.y + b.h - 1, GrBlack());
    if (l.rows > l.visible) {
        ui_draw_vscroll(b.x + b.w - UI_SCROLL_W, b.y, b.h, a->top, l.visible, l.rows,
                        0);
    }
    pos = area_index(a->text, l, a->top, 0);
    for (row = 0; row < l.visible && pos >= 0; row++) {
        y = b.y + 3 + 10 * row;
        for (col = 0; col < l.cols && a->text[pos + col]; col++) {
            int i = pos + col;

            x = b.x + 2 + 6 * col;
            selected = focus && i >= field_lo(f) && i < field_hi(f);
            if (selected) {
                ui_fill_black(x, y, x + 5, y + 7);
            }
            ch[0] = a->text[i];
            if (ch[0] == '\n') {
                break;
            }
            ui_text_font(&GrFont_PC6x8, x, y, ch, selected ? GrWhite() : GrBlack(),
                         selected ? GrBlack() : GrWhite());
        }
        if (focus && !f->readonly && f->sel_a == f->sel_b
            && row + a->top == l.caret_row) {
            x = b.x + 2 + 6 * l.caret_col;
            if (ui_caret_visible(f, x, y, 8)) {
                GrVLine(x, y, y + 7, GrBlack());
            }
        }
        pos = area_next(a->text, pos, l.cols);
    }
}

static int
area_key(UiTextArea *a, UiBox b, AreaLayout l, GrEvent *ev)
{
    UiTextField *f = &a->field;
    int extend = (ev->kbstat & GRKBS_SHIFT) != 0;
    long k = ui_field_map_nav(ev->p1, &extend);
    int row = l.caret_row, col = l.caret_col;

    if (ev->kbstat & GRKBS_ALT) {
        return 0;
    }
    if (k == GrKey_Up || k == GrKey_Down || k == GrKey_PageUp || k == GrKey_PageDown
        || ((k == GrKey_Home || k == GrKey_End) && !(ev->kbstat & GRKBS_CTRL))) {
        if (k == GrKey_Up) {
            row--;
        }
        if (k == GrKey_Down) {
            row++;
        }
        if (k == GrKey_PageUp) {
            row -= l.visible;
        }
        if (k == GrKey_PageDown) {
            row += l.visible;
        }
        if (k == GrKey_Home) {
            col = 0;
        }
        if (k == GrKey_End) {
            col = l.cols;
        }
        field_move(a->text, f, area_index(a->text, l, row, col), extend);
    } else if (k == GrKey_Return || k == '\r') {
        if (!f->readonly
            && !field_apply(a->text, f, field_lo(f), field_hi(f), "\n",
                            FIELD_EDIT_STEP)) {
            plat_beep();
        }
    } else if (!ui_field_event(a->text, f, ev)) {
        return 0;
    }
    l = area_layout(a, b);
    if (l.caret_row < a->top) {
        a->top = l.caret_row;
    }
    if (l.caret_row >= a->top + l.visible) {
        a->top = l.caret_row - l.visible + 1;
    }
    return 1;
}

int
ui_area_ibeam(UiTextArea *a, UiBox b, int x, int y)
{
    AreaLayout l = area_layout(a, b);

    return !a->field.readonly && x >= b.x
           && x < b.x + b.w - (l.rows > l.visible ? UI_SCROLL_W : 0) && y >= b.y
           && y < b.y + b.h;
}

int
ui_area_wheel(UiTextArea *a, UiBox b, int dy)
{
    AreaLayout l = area_layout(a, b);

    a->top = ui_wheel_rows(a->top, l.rows, l.visible, dy, 1);
    return 1;
}

int
ui_area_event(UiTextArea *a, UiBox b, GrEvent *ev)
{
    AreaLayout l = area_layout(a, b);
    UiTextField *f = &a->field;
    int x = ev->p2, y = ev->p3, index, row;
    int press = ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED;

    if (ev->type == GREV_KEY) {
        return area_key(a, b, l, ev);
    }
    if (press) {
        if (x < b.x || x >= b.x + b.w || y < b.y || y >= b.y + b.h) {
            return 0;
        }
        a->dragging = l.rows > l.visible && x >= b.x + b.w - UI_SCROLL_W ? 2 : 1;
    } else if (!a->dragging) {
        return 0;
    } else if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        a->dragging = 0;
        return 1;
    } else if (ev->type != GREV_MMOVE) {
        return 0;
    }
    if (a->dragging == 2) {
        int track = b.h - 2 * UI_ARROW;

        if (y < b.y + UI_ARROW) {
            a->top--;
        } else if (y >= b.y + b.h - UI_ARROW) {
            a->top++;
        } else if (track > 0) {
            a->top = (y - b.y - UI_ARROW) * (l.rows - l.visible) / track;
        }
        area_layout(a, b);
        return 1;
    }
    if (y < b.y && a->top > 0) {
        a->top--;
    }
    if (y >= b.y + b.h && a->top + l.visible < l.rows) {
        a->top++;
    }
    row = (y - b.y - 2) / 10;
    if (row < 0) {
        row = 0;
    }
    if (row >= l.visible) {
        row = l.visible - 1;
    }
    index = area_index(a->text, l, a->top + row, (x - b.x - 2) / 6);
    if (press) {
        ui_field_press(a->text, f, x, y, x - index * 6, ev->time,
                       (ev->kbstat & GRKBS_SHIFT) != 0);
    } else {
        ui_field_drag(a->text, f, x, x - index * 6);
    }
    return 1;
}
