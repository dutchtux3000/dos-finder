#include <string.h>
#include <mgrxkeys.h>
#include "apps/editor/editor.h"
#include "apps/editor/view.h"
#include "platform/plat.h"
#include "shell/window.h"

/* Same 20 px band as a folder info strip. Controls are 12 px so a
 * 2 px focus outline stays inside the white band above the double rule. */
#define FIND_CTRL_H 12
#define FIND_PAD    8
#define FIND_GAP    4
#define FIND_GROUP  8

enum {
    FIND_DOC = 0,
    FIND_FIELD,
    FIND_PREV,
    FIND_NEXT,
    FIND_CASE,
    FIND_WORD
};

typedef struct {
    int x, y, w;
    int ctrl_y, ctrl_h;
    int field_x, field_w;
    int prev_x, prev_w;
    int next_x, next_w;
    int case_x, case_w;
    int word_x, word_w;
    int label_y;
} FindLay;

static const int g_find_order[] = {
    FIND_FIELD, FIND_PREV, FIND_NEXT, FIND_CASE, FIND_WORD
};

static EditorDoc *
find_doc(const UiWindow *w)
{
    if (w == NULL || w->kind != UI_WK_DOCUMENT) {
        return NULL;
    }
    return (EditorDoc *)w->model;
}

static int
find_shown(const UiWindow *w)
{
    return w != NULL && w->fixed_top > 0;
}

static int
find_active(const UiWindow *w)
{
    UiState *ui;
    int front;

    ui = ui_get();
    front = ui->active_win;
    return front >= 0 && front < UI_MAX_WINDOWS && &ui->windows[front] == w;
}

static int
pc6_width(const char *s)
{
    if (s == NULL || s[0] == '\0') {
        return 0;
    }
    return GrFontStringWidth(&GrFont_PC6x8, s, (int)strlen(s), GR_BYTE_TEXT);
}

static void
find_metrics(UiTextField *f)
{
    f->face = &GrFont_PC6x8;
    f->cell_w = 6;
    f->cell_h = 8;
    if (f->maxlen < 1) {
        f->maxlen = UI_FIELD_N - 1;
    }
    if (f->byte_max < 1) {
        f->byte_max = 255;
    }
}

static void
find_layout(const UiWindow *w, FindLay *L)
{
    int cx, cy, cw, ch, left, right, span;
    int prev_w, next_w, case_w, word_w, cluster, field_w;

    memset(L, 0, sizeof(*L));
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    L->x = cx;
    L->y = cy;
    L->w = cw + (w->has_scroll ? UI_SCROLL_W : 0);
    L->ctrl_h = FIND_CTRL_H;
    /* PC6x8 sits 5 px under the title rule, the same row as a folder strip. */
    L->ctrl_y = cy + 3;
    L->label_y = L->ctrl_y + (FIND_CTRL_H - 8) / 2;
    left = w->x + FIND_PAD;
    right = w->x + w->w - FIND_PAD;
    prev_w = pc6_width("Previous") + 12;
    next_w = pc6_width("Next") + 12;
    case_w = UI_CHECKBOX_SIZE + FIND_GAP + pc6_width("Match case");
    word_w = UI_CHECKBOX_SIZE + FIND_GAP + pc6_width("Whole word");
    cluster = prev_w + FIND_GAP + next_w + FIND_GROUP + case_w
        + FIND_GROUP + word_w;
    span = right - left;
    if (cluster > span) {
        cluster = span;
    }
    L->word_w = word_w;
    L->word_x = right - word_w;
    L->case_w = case_w;
    L->case_x = L->word_x - FIND_GROUP - case_w;
    L->next_w = next_w;
    L->next_x = L->case_x - FIND_GROUP - next_w;
    L->prev_w = prev_w;
    L->prev_x = L->next_x - FIND_GAP - prev_w;
    L->field_x = left;
    field_w = L->prev_x - FIND_GAP - left;
    if (field_w < 1) {
        field_w = 1;
    }
    L->field_w = field_w;
}

static UiWindow *
find_window(EditorDoc *d)
{
    UiState *ui;
    int i;

    if (d == NULL) {
        return NULL;
    }
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].model == (void *)d) {
            return &ui->windows[i];
        }
    }
    return NULL;
}

static int
find_in_header(const UiWindow *w, int mx, int my)
{
    int cx, cy, cw, ch, sx, sy, sw, sh, hw;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    ui_window_scroll_rect(w, &sx, &sy, &sw, &sh);
    (void)ch;
    (void)sw;
    (void)sh;
    if (my < cy || my >= sy) {
        return 0;
    }
    hw = cw + (w->has_scroll ? UI_SCROLL_W : 0);
    return mx >= cx && mx < cx + hw;
}

static int
find_hit(const UiWindow *w, int mx, int my)
{
    FindLay L;

    find_layout(w, &L);
    if (ui_in_rect(mx, my, L.word_x, L.ctrl_y, L.word_w, L.ctrl_h)) {
        return FIND_WORD;
    }
    if (ui_in_rect(mx, my, L.case_x, L.ctrl_y, L.case_w, L.ctrl_h)) {
        return FIND_CASE;
    }
    if (ui_in_rect(mx, my, L.next_x, L.ctrl_y, L.next_w, L.ctrl_h)) {
        return FIND_NEXT;
    }
    if (ui_in_rect(mx, my, L.prev_x, L.ctrl_y, L.prev_w, L.ctrl_h)) {
        return FIND_PREV;
    }
    if (L.field_w > 0
        && ui_in_rect(mx, my, L.field_x, L.ctrl_y, L.field_w, L.ctrl_h)) {
        return FIND_FIELD;
    }
    return FIND_DOC;
}

static void
find_focus_set(EditorDoc *d, UiWindow *w, int part)
{
    d->find_focus = part;
    d->find_field.focused = part == FIND_FIELD;
    d->find_drag = 0;
    if (w != NULL) {
        ui_invalidate_window(w);
    }
}

static int
find_escape(const GrEvent *ev)
{
    if ((ev->kbstat & (GRKBS_CTRL | GRKBS_ALT)) != 0) {
        return 0;
    }
    return ev->p1 == GrKey_Escape || ev->p1 == 27;
}

static void
find_hide(EditorDoc *d, UiWindow *w)
{
    UiState *ui;
    int tracking;

    ui = ui_get();
    tracking = d->find_drag || d->find_press != 0;
    d->find_focus = FIND_DOC;
    d->find_field.focused = 0;
    d->find_drag = 0;
    d->find_press = 0;
    d->find_inside = 0;
    if (w != NULL && tracking
        && ui->track_win == (int)(w - ui->windows)
        && (ui->tracking == UI_TRACK_CARET || ui->tracking == UI_TRACK_BTN)) {
        ui->tracking = UI_TRACK_NONE;
    }
    if (w == NULL) {
        return;
    }
    w->fixed_top = 0;
    editor_update_content_size(d, w);
    editor_scroll_to_caret(d, w);
    ui_invalidate_window(w);
}

static void
find_go(EditorDoc *d, UiWindow *w, int forward)
{
    unsigned origin, at, n;
    int has;

    if (d->find_query[0] == '\0') {
        plat_beep();
        return;
    }
    has = editor_buffer_sel_hi(&d->text) > editor_buffer_sel_lo(&d->text);
    if (forward) {
        origin = has ? editor_buffer_sel_hi(&d->text) : d->text.caret;
    } else {
        origin = has ? editor_buffer_sel_lo(&d->text) : d->text.caret;
    }
    if (!editor_buffer_find(&d->text, d->find_query, origin, forward,
                            d->find_case, d->find_word, &at, &n)) {
        plat_beep();
        return;
    }
    d->text.sel_a = at;
    d->text.sel_b = at + n;
    d->text.caret = at + n;
    d->text.caret_end = 0;
    if (w != NULL) {
        editor_scroll_to_caret(d, w);
        ui_invalidate_window(w);
    }
}

static void
find_activate(EditorDoc *d, UiWindow *w, int part)
{
    if (part == FIND_PREV) {
        find_go(d, w, 0);
    } else if (part == FIND_NEXT) {
        find_go(d, w, 1);
    } else if (part == FIND_CASE) {
        d->find_case = !d->find_case;
        ui_invalidate_window(w);
    } else if (part == FIND_WORD) {
        d->find_word = !d->find_word;
        ui_invalidate_window(w);
    }
}

static int
find_arrow(long key)
{
    if (key == GrKey_Left || key == GrKey_Up
        || key == GrKey_Shift_Left || key == GrKey_Shift_Up) {
        return -1;
    }
    if (key == GrKey_Right || key == GrKey_Down
        || key == GrKey_Shift_Right || key == GrKey_Shift_Down) {
        return 1;
    }
    return 0;
}

static int
find_page(long key)
{
    return key == GrKey_PageUp || key == GrKey_PageDown
        || key == GrKey_Shift_PageUp || key == GrKey_Shift_PageDown;
}

static void
find_move(EditorDoc *d, UiWindow *w, int step)
{
    int next;

    next = ui_focus_next(g_find_order,
                         (int)(sizeof(g_find_order) / sizeof(g_find_order[0])),
                         d->find_focus, step);
    find_focus_set(d, w, next);
}

static int
one_line_selection(const EditorDoc *d, char *out, int cap)
{
    unsigned lo, hi, n, i;

    lo = editor_buffer_sel_lo(&d->text);
    hi = editor_buffer_sel_hi(&d->text);
    if (hi <= lo || d->text.buf == NULL || cap < 2) {
        return 0;
    }
    n = hi - lo;
    if (n >= (unsigned)cap) {
        return 0;
    }
    for (i = lo; i < hi; i++) {
        if (d->text.buf[i] == '\n' || d->text.buf[i] == '\r') {
            return 0;
        }
    }
    memcpy(out, d->text.buf + lo, (size_t)n);
    out[n] = '\0';
    return 1;
}

static void
editor_find_draw(UiWindow *w)
{
    EditorDoc *d;
    FindLay L;
    UiTextField *f;
    int focused, active, show_focus;

    d = find_doc(w);
    if (d == NULL || !find_shown(w)) {
        return;
    }
    find_metrics(&d->find_field);
    find_layout(w, &L);
    active = find_active(w);
    f = &d->find_field;
    show_focus = f->focused;
    if (!active) {
        f->focused = 0;
    }
    ui_field_draw(L.field_x, L.ctrl_y, L.field_w, L.ctrl_h, d->find_query, f);
    f->focused = show_focus;
    focused = active ? d->find_focus : FIND_DOC;
    ui_draw_button_font(L.prev_x, L.ctrl_y, L.prev_w, L.ctrl_h, "Previous",
                        d->find_press == FIND_PREV && d->find_inside, 0,
                        &GrFont_PC6x8);
    ui_draw_button_font(L.next_x, L.ctrl_y, L.next_w, L.ctrl_h, "Next",
                        d->find_press == FIND_NEXT && d->find_inside, 0,
                        &GrFont_PC6x8);
    ui_draw_checkbox(L.case_x, L.ctrl_y, UI_CHECKBOX_SIZE, d->find_case,
                     d->find_press == FIND_CASE && d->find_inside);
    ui_text_font(&GrFont_PC6x8, L.case_x + UI_CHECKBOX_SIZE + FIND_GAP,
                 L.label_y, "Match case", GrBlack(), GrWhite());
    ui_draw_checkbox(L.word_x, L.ctrl_y, UI_CHECKBOX_SIZE, d->find_word,
                     d->find_press == FIND_WORD && d->find_inside);
    ui_text_font(&GrFont_PC6x8, L.word_x + UI_CHECKBOX_SIZE + FIND_GAP,
                 L.label_y, "Whole word", GrBlack(), GrWhite());
    if (focused == FIND_PREV) {
        ui_draw_focus_outline(L.prev_x, L.ctrl_y, L.prev_w, L.ctrl_h, 2);
    } else if (focused == FIND_NEXT) {
        ui_draw_focus_outline(L.next_x, L.ctrl_y, L.next_w, L.ctrl_h, 2);
    } else if (focused == FIND_CASE) {
        ui_draw_focus_outline(L.case_x, L.ctrl_y, L.case_w, L.ctrl_h, 2);
    } else if (focused == FIND_WORD) {
        ui_draw_focus_outline(L.word_x, L.ctrl_y, L.word_w, L.ctrl_h, 2);
    }
}

static const UiTextField *
editor_find_edit_field(const UiWindow *w)
{
    EditorDoc *d;

    d = find_doc(w);
    if (d == NULL || !find_shown(w) || d->find_focus != FIND_FIELD) {
        return NULL;
    }
    return &d->find_field;
}

static int
editor_find_ibeam(UiWindow *w, int x, int y)
{
    EditorDoc *d;
    FindLay L;
    int cx, cy, cw, ch;

    d = find_doc(w);
    if (d == NULL) {
        return 0;
    }
    if (find_shown(w)) {
        find_layout(w, &L);
        if (L.field_w > 0
            && ui_in_rect(x, y, L.field_x, L.ctrl_y, L.field_w, L.ctrl_h)) {
            return 1;
        }
    }
    editor_text_rect(w, &cx, &cy, &cw, &ch);
    return ui_in_rect(x, y, cx, cy, cw, ch);
}

static int
editor_find_capture(UiWindow *w, GrEvent *ev)
{
    EditorDoc *d;
    long key;
    int step;

    d = find_doc(w);
    if (d == NULL || !find_shown(w) || ev->type != GREV_KEY) {
        return 0;
    }
    if (find_escape(ev)) {
        find_hide(d, w);
        return 1;
    }
    if (d->find_focus == FIND_DOC) {
        return 0;
    }
    key = ev->p1;
    step = ui_tab_direction(ev);
    if (step != 0) {
        find_move(d, w, step);
        return 1;
    }
    if (d->find_focus == FIND_FIELD) {
        if (find_arrow(key) != 0 && key != GrKey_Left && key != GrKey_Right
            && key != GrKey_Shift_Left && key != GrKey_Shift_Right) {
            find_move(d, w, find_arrow(key));
            return 1;
        }
        if (key == GrKey_Return || key == '\r' || key == '\n') {
            find_go(d, w, (ev->kbstat & GRKBS_SHIFT) ? 0 : 1);
            return 1;
        }
        if (ui_field_event(d->find_query, &d->find_field, ev)) {
            ui_invalidate_window(w);
            return 1;
        }
        if (find_page(key)) {
            return 1;
        }
        return 0;
    }
    if (key == GrKey_Return || key == '\r' || key == '\n'
        || key == ' ' || key == GrKey_Space) {
        find_activate(d, w, d->find_focus);
        return 1;
    }
    if (find_arrow(key) != 0) {
        find_move(d, w, find_arrow(key));
        return 1;
    }
    if (find_page(key)) {
        return 1;
    }
    if (ev->kbstat & (GRKBS_CTRL | GRKBS_ALT)) {
        return 0;
    }
    return 1;
}

static void
find_press(EditorDoc *d, UiWindow *w, int part, int mx, int my, GrEvent *ev)
{
    UiState *ui;
    FindLay L;

    ui = ui_get();
    find_layout(w, &L);
    d->find_drag = 0;
    d->find_press = 0;
    d->find_inside = 0;
    if (part == FIND_FIELD) {
        find_metrics(&d->find_field);
        find_focus_set(d, w, FIND_FIELD);
        d->find_drag = 1;
        ui_field_press(d->find_query, &d->find_field, mx, my,
                       ui_field_text_x(L.field_x), ev->time,
                       (ev->kbstat & GRKBS_SHIFT) ? 1 : 0);
        ui->tracking = UI_TRACK_CARET;
        ui->track_win = (int)(w - ui->windows);
        return;
    }
    find_focus_set(d, w, part);
    d->find_press = part;
    d->find_inside = 1;
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = (int)(w - ui->windows);
    ui_invalidate_window(w);
}

int
editor_find_event(UiWindow *w, GrEvent *ev)
{
    EditorDoc *d;
    UiState *ui;
    FindLay L;
    int mx, my, part, inside;

    d = find_doc(w);
    if (d == NULL || !find_shown(w)) {
        return 0;
    }
    ui = ui_get();
    if (ev->type == GREV_MMOVE && ui->tracking == UI_TRACK_CARET && d->find_drag) {
        find_layout(w, &L);
        ui_field_drag(d->find_query, &d->find_field, (int)ev->p2,
                      ui_field_text_x(L.field_x));
        return 1;
    }
    if (ev->type == GREV_MMOVE && ui->tracking == UI_TRACK_BTN && d->find_press != 0) {
        inside = find_hit(w, (int)ev->p2, (int)ev->p3) == d->find_press;
        if (inside != d->find_inside) {
            d->find_inside = inside;
            ui_invalidate_window(w);
        }
        return 1;
    }
    if (ev->type != GREV_MOUSE) {
        return 0;
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    if (ev->p1 == GRMOUSE_LB_RELEASED) {
        part = d->find_press;
        if (part == 0) {
            return 0;
        }
        d->find_press = 0;
        if (d->find_inside) {
            d->find_inside = 0;
            find_activate(d, w, part);
        } else {
            d->find_inside = 0;
            ui_invalidate_window(w);
        }
        return 1;
    }
    if (ev->p1 != GRMOUSE_LB_PRESSED) {
        return 0;
    }
    if (!find_in_header(w, mx, my)) {
        if (d->find_focus != FIND_DOC || d->find_field.focused || d->find_drag) {
            d->find_focus = FIND_DOC;
            d->find_field.focused = 0;
            d->find_drag = 0;
            ui_invalidate_window(w);
        }
        return 0;
    }
    part = find_hit(w, mx, my);
    if (part == FIND_DOC) {
        return 1;
    }
    find_press(d, w, part, mx, my, ev);
    return 1;
}

void
editor_find_mount(UiWindow *w)
{
    EditorDoc *d;

    if (w == NULL) {
        return;
    }
    w->draw_header = editor_find_draw;
    w->capture_key = editor_find_capture;
    w->edit_field = editor_find_edit_field;
    w->ibeam_at = editor_find_ibeam;
    d = find_doc(w);
    if (d != NULL) {
        find_metrics(&d->find_field);
    }
}

void
editor_find_open(void)
{
    EditorDoc *d;
    UiWindow *w;
    char seeded[UI_FIELD_N];

    d = editor_front();
    if (d == NULL) {
        return;
    }
    w = find_window(d);
    if (one_line_selection(d, seeded, UI_FIELD_N)) {
        memcpy(d->find_query, seeded, strlen(seeded) + 1);
    }
    ui_field_set(d->find_query, &d->find_field, d->find_query, 1, UI_FIELD_N);
    find_metrics(&d->find_field);
    d->find_focus = FIND_FIELD;
    d->find_field.focused = 1;
    d->find_drag = 0;
    d->find_press = 0;
    if (w != NULL) {
        if (w->fixed_top < UI_INFOSTRIP_H) {
            w->fixed_top = UI_INFOSTRIP_H;
            editor_scroll_to_caret(d, w);
        }
        ui_invalidate_window(w);
    }
}
