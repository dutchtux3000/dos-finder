#include <string.h>
#include "apps/editor/editor.h"
#include "apps/editor/view.h"
#include "platform/plat.h"
#include "shell/window.h"

/* Search is one 20 px band, the same height as a folder info strip.
 * Replace adds a second band. Controls are 12 px so a 2 px focus
 * outline stays inside the white area above the double rule. */
#define FIND_CTRL_H    12
#define FIND_PAD       8
#define FIND_GAP       4
#define FIND_GROUP     8
#define FIND_REPLACE_H (UI_INFOSTRIP_H * 2)

enum {
    FIND_DOC = 0,
    FIND_FIELD,
    FIND_PREV,
    FIND_NEXT,
    FIND_CASE,
    FIND_WORD,
    FIND_REPL,
    FIND_REPL_ONE,
    FIND_REPL_ALL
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
    int labeled;
    int search_x;
    int repl_x;
    int repl_y;
    int repl_label_y;
    int one_x, one_w;
    int all_x, all_w;
    int show_repl;
} FindLay;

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
    return ui_text_measure(UI_FONT_PC6X8, s, (int)strlen(s));
}

static void
find_metrics(UiTextField *f)
{
    ui_field_set_face(f, UI_FONT_PC6X8);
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
    EditorDoc *d;
    int cx, cy, cw, ch, left, right, span;
    int prev_w, next_w, case_w, word_w, cluster, field_w, field_x;
    int label_w, search_w;

    memset(L, 0, sizeof(*L));
    d = find_doc(w);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    L->x = cx;
    L->y = cy;
    L->w = cw + (w->has_scroll ? UI_SCROLL_W : 0);
    L->ctrl_h = FIND_CTRL_H;
    /* PC6x8 sits 5 px under the title rule, the same row as a folder strip. */
    L->ctrl_y = cy + 3;
    L->label_y = L->ctrl_y + (FIND_CTRL_H - 8) / 2;
    L->repl_y = cy + UI_INFOSTRIP_H + 3;
    L->repl_label_y = L->repl_y + (FIND_CTRL_H - 8) / 2;
    L->show_repl = d != NULL && d->find_replace;
    left = w->x + FIND_PAD;
    right = w->x + w->w - FIND_PAD;
    prev_w = pc6_width("Previous") + 12;
    next_w = pc6_width("Next") + 12;
    case_w = UI_CHECKBOX_SIZE + FIND_GAP + pc6_width("Match case");
    word_w = UI_CHECKBOX_SIZE + FIND_GAP + pc6_width("Whole word");
    cluster = prev_w + FIND_GAP + next_w + FIND_GROUP + case_w + FIND_GROUP + word_w;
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
    label_w = pc6_width("Replace");
    search_w = pc6_width("Search");
    field_x = left + label_w + FIND_GAP;
    field_w = L->prev_x - FIND_GAP - field_x;
    L->labeled = 1;
    if (field_w < 1) {
        field_x = left;
        field_w = L->prev_x - FIND_GAP - left;
        if (field_w < 1) {
            field_w = 1;
        }
        L->labeled = 0;
    }
    L->field_x = field_x;
    L->field_w = field_w;
    L->search_x = field_x - FIND_GAP - search_w;
    L->repl_x = field_x - FIND_GAP - label_w;
    L->one_w = label_w + 12;
    L->all_w = pc6_width("Replace All") + 12;
    L->one_x = L->prev_x;
    L->all_x = L->one_x + L->one_w + FIND_GAP;
    (void)ch;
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
    if (L.show_repl) {
        if (ui_in_rect(mx, my, L.all_x, L.repl_y, L.all_w, L.ctrl_h)) {
            return FIND_REPL_ALL;
        }
        if (ui_in_rect(mx, my, L.one_x, L.repl_y, L.one_w, L.ctrl_h)) {
            return FIND_REPL_ONE;
        }
        if (L.labeled
            && ui_in_rect(mx, my, L.repl_x, L.repl_y, L.field_x - L.repl_x, L.ctrl_h)) {
            return FIND_REPL;
        }
        if (L.field_w > 0
            && ui_in_rect(mx, my, L.field_x, L.repl_y, L.field_w, L.ctrl_h)) {
            return FIND_REPL;
        }
    }
    if (L.labeled
        && ui_in_rect(mx, my, L.repl_x, L.ctrl_y, L.field_x - L.repl_x, L.ctrl_h)) {
        return FIND_FIELD;
    }
    if (L.field_w > 0 && ui_in_rect(mx, my, L.field_x, L.ctrl_y, L.field_w, L.ctrl_h)) {
        return FIND_FIELD;
    }
    return FIND_DOC;
}

static void
find_focus_set(EditorDoc *d, UiWindow *w, int part)
{
    d->find_focus = part;
    d->find_field.focused = part == FIND_FIELD;
    d->replace_field.focused = part == FIND_REPL;
    d->find_drag = 0;
    if (w != NULL) {
        ui_invalidate_window(w);
    }
}

static int
find_escape(const UiInputEvent *ev)
{
    if ((ev->modifiers & (UI_MOD_CTRL | UI_MOD_ALT)) != 0) {
        return 0;
    }
    return ev->key == UI_KEY_ESCAPE || ev->key == 27;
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
    d->replace_field.focused = 0;
    d->find_replace = 0;
    d->find_drag = 0;
    d->find_press = 0;
    d->find_inside = 0;
    if (w != NULL && tracking && ui->track_win == (int)(w - ui->windows)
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
find_select_span(EditorDoc *d, UiWindow *w, unsigned at, unsigned n)
{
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
    if (!editor_buffer_find(&d->text, d->find_query, origin, forward, d->find_case,
                            d->find_word, &at, &n)) {
        plat_beep();
        return;
    }
    find_select_span(d, w, at, n);
}

static void
find_after_replace(EditorDoc *d, UiWindow *w)
{
    unsigned at, n;

    if (d->find_query[0] != '\0'
        && editor_buffer_find_next(&d->text, d->find_query, d->text.caret, d->find_case,
                                   d->find_word, &at, &n)) {
        find_select_span(d, w, at, n);
        return;
    }
    if (w != NULL) {
        editor_scroll_to_caret(d, w);
        ui_invalidate_window(w);
    }
}

static int
selection_is_match(const EditorDoc *d)
{
    unsigned lo, hi;

    lo = editor_buffer_sel_lo(&d->text);
    hi = editor_buffer_sel_hi(&d->text);
    if (hi <= lo) {
        return 0;
    }
    return editor_buffer_match_at(&d->text, lo, hi - lo, d->find_query, d->find_case,
                                  d->find_word);
}

static void
find_replace_one(EditorDoc *d, UiWindow *w)
{
    unsigned lo, hi, nrepl;
    int rc;

    if (d->find_query[0] == '\0') {
        plat_beep();
        return;
    }
    if (!selection_is_match(d)) {
        find_go(d, w, 1);
        return;
    }
    lo = editor_buffer_sel_lo(&d->text);
    hi = editor_buffer_sel_hi(&d->text);
    nrepl = (unsigned)strlen(d->replace_text);
    rc = editor_buffer_replace_span(&d->text, lo, hi, d->replace_text, nrepl);
    if (rc == 0) {
        plat_beep();
        return;
    }
    if (rc == 1) {
        editor_refresh_edit(d);
    }
    find_after_replace(d, w);
}

static void
find_replace_all(EditorDoc *d)
{
    int n, was_dirty, was_pos;
    unsigned was_len;

    if (d->find_query[0] == '\0') {
        plat_beep();
        return;
    }
    was_dirty = d->text.dirty;
    was_pos = d->text.undo_pos;
    was_len = d->text.len;
    n = editor_buffer_replace_all(&d->text, d->find_query, d->replace_text,
                                  d->find_case, d->find_word);
    if (n > 0 || d->text.len != was_len || d->text.undo_pos != was_pos
        || d->text.dirty != was_dirty) {
        editor_refresh_edit(d);
    }
    if (n <= 0) {
        plat_beep();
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
    } else if (part == FIND_REPL_ONE) {
        find_replace_one(d, w);
    } else if (part == FIND_REPL_ALL) {
        find_replace_all(d);
    }
}

static int
find_arrow(long key)
{
    if (key == UI_KEY_LEFT || key == UI_KEY_UP || key == UI_KEY_SHIFT_LEFT
        || key == UI_KEY_SHIFT_UP) {
        return -1;
    }
    if (key == UI_KEY_RIGHT || key == UI_KEY_DOWN || key == UI_KEY_SHIFT_RIGHT
        || key == UI_KEY_SHIFT_DOWN) {
        return 1;
    }
    return 0;
}

static int
find_page(long key)
{
    return key == UI_KEY_PAGE_UP || key == UI_KEY_PAGE_DOWN
           || key == UI_KEY_SHIFT_PAGE_UP || key == UI_KEY_SHIFT_PAGE_DOWN;
}

static int
find_order(const EditorDoc *d, int *order)
{
    int n;

    n = 0;
    order[n++] = FIND_FIELD;
    if (d->find_replace) {
        order[n++] = FIND_REPL;
    }
    order[n++] = FIND_PREV;
    order[n++] = FIND_NEXT;
    order[n++] = FIND_CASE;
    order[n++] = FIND_WORD;
    if (d->find_replace) {
        order[n++] = FIND_REPL_ONE;
        order[n++] = FIND_REPL_ALL;
    }
    return n;
}

static void
find_move(EditorDoc *d, UiWindow *w, int step)
{
    int order[8];
    int n, next;

    n = find_order(d, order);
    next = ui_focus_next(order, n, d->find_focus, step);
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
    int focused, active, show_search, show_repl;

    d = find_doc(w);
    if (d == NULL || !find_shown(w)) {
        return;
    }
    find_metrics(&d->find_field);
    find_metrics(&d->replace_field);
    find_layout(w, &L);
    active = find_active(w);
    show_search = d->find_field.focused;
    show_repl = d->replace_field.focused;
    if (!active) {
        d->find_field.focused = 0;
        d->replace_field.focused = 0;
    }
    if (L.labeled) {
        ui_text_face(UI_FONT_PC6X8, L.search_x, L.label_y, "Search", ui_color_black(),
                     ui_color_white());
    }
    ui_field_draw(L.field_x, L.ctrl_y, L.field_w, L.ctrl_h, d->find_query,
                  &d->find_field);
    if (L.show_repl) {
        if (L.labeled) {
            ui_text_face(UI_FONT_PC6X8, L.repl_x, L.repl_label_y, "Replace",
                         ui_color_black(), ui_color_white());
        }
        ui_field_draw(L.field_x, L.repl_y, L.field_w, L.ctrl_h, d->replace_text,
                      &d->replace_field);
        ui_draw_button_face(L.one_x, L.repl_y, L.one_w, L.ctrl_h, "Replace",
                            d->find_press == FIND_REPL_ONE && d->find_inside, 0,
                            UI_FONT_PC6X8);
        ui_draw_button_face(L.all_x, L.repl_y, L.all_w, L.ctrl_h, "Replace All",
                            d->find_press == FIND_REPL_ALL && d->find_inside, 0,
                            UI_FONT_PC6X8);
    }
    d->find_field.focused = show_search;
    d->replace_field.focused = show_repl;
    focused = active ? d->find_focus : FIND_DOC;
    ui_draw_button_face(L.prev_x, L.ctrl_y, L.prev_w, L.ctrl_h, "Previous",
                        d->find_press == FIND_PREV && d->find_inside, 0, UI_FONT_PC6X8);
    ui_draw_button_face(L.next_x, L.ctrl_y, L.next_w, L.ctrl_h, "Next",
                        d->find_press == FIND_NEXT && d->find_inside, 0, UI_FONT_PC6X8);
    ui_draw_checkbox(L.case_x, L.ctrl_y, UI_CHECKBOX_SIZE, d->find_case,
                     d->find_press == FIND_CASE && d->find_inside);
    ui_text_face(UI_FONT_PC6X8, L.case_x + UI_CHECKBOX_SIZE + FIND_GAP, L.label_y,
                 "Match case", ui_color_black(), ui_color_white());
    ui_draw_checkbox(L.word_x, L.ctrl_y, UI_CHECKBOX_SIZE, d->find_word,
                     d->find_press == FIND_WORD && d->find_inside);
    ui_text_face(UI_FONT_PC6X8, L.word_x + UI_CHECKBOX_SIZE + FIND_GAP, L.label_y,
                 "Whole word", ui_color_black(), ui_color_white());
    if (focused == FIND_PREV) {
        ui_draw_focus_outline(L.prev_x, L.ctrl_y, L.prev_w, L.ctrl_h, 2);
    } else if (focused == FIND_NEXT) {
        ui_draw_focus_outline(L.next_x, L.ctrl_y, L.next_w, L.ctrl_h, 2);
    } else if (focused == FIND_CASE) {
        ui_draw_focus_outline(L.case_x, L.ctrl_y, L.case_w, L.ctrl_h, 2);
    } else if (focused == FIND_WORD) {
        ui_draw_focus_outline(L.word_x, L.ctrl_y, L.word_w, L.ctrl_h, 2);
    } else if (focused == FIND_REPL_ONE) {
        ui_draw_focus_outline(L.one_x, L.repl_y, L.one_w, L.ctrl_h, 2);
    } else if (focused == FIND_REPL_ALL) {
        ui_draw_focus_outline(L.all_x, L.repl_y, L.all_w, L.ctrl_h, 2);
    }
}

static const UiTextField *
editor_find_edit_field(const UiWindow *w)
{
    EditorDoc *d;

    d = find_doc(w);
    if (d == NULL || !find_shown(w)) {
        return NULL;
    }
    if (d->find_focus == FIND_FIELD) {
        return &d->find_field;
    }
    if (d->find_focus == FIND_REPL) {
        return &d->replace_field;
    }
    return NULL;
}

static int
editor_find_ibeam(UiWindow *w, int x, int y)
{
    EditorDoc *d;
    FindLay L;
    int cx, cy, cw, ch, span;

    d = find_doc(w);
    if (d == NULL) {
        return 0;
    }
    if (find_shown(w)) {
        find_layout(w, &L);
        if (L.labeled) {
            span = L.field_x + L.field_w - L.repl_x;
            if (ui_in_rect(x, y, L.repl_x, L.ctrl_y, span, L.ctrl_h)) {
                return 1;
            }
            if (L.show_repl && ui_in_rect(x, y, L.repl_x, L.repl_y, span, L.ctrl_h)) {
                return 1;
            }
        } else if (L.field_w > 0) {
            if (ui_in_rect(x, y, L.field_x, L.ctrl_y, L.field_w, L.ctrl_h)) {
                return 1;
            }
            if (L.show_repl
                && ui_in_rect(x, y, L.field_x, L.repl_y, L.field_w, L.ctrl_h)) {
                return 1;
            }
        }
    }
    editor_text_rect(w, &cx, &cy, &cw, &ch);
    return ui_in_rect(x, y, cx, cy, cw, ch);
}

static int
editor_find_capture(UiWindow *w, const UiInputEvent *ev)
{
    EditorDoc *d;
    long key;
    int step;

    d = find_doc(w);
    if (d == NULL || !find_shown(w) || ev->type != UI_INPUT_KEY) {
        return 0;
    }
    if (find_escape(ev)) {
        find_hide(d, w);
        return 1;
    }
    if (d->find_focus == FIND_DOC) {
        return 0;
    }
    key = ev->key;
    step = ui_input_tab_direction(ev);
    if (step != 0) {
        find_move(d, w, step);
        return 1;
    }
    if (d->find_focus == FIND_FIELD || d->find_focus == FIND_REPL) {
        UiTextField *field;
        char *text;

        if (d->find_focus == FIND_REPL) {
            field = &d->replace_field;
            text = d->replace_text;
        } else {
            field = &d->find_field;
            text = d->find_query;
        }
        if (find_arrow(key) != 0 && key != UI_KEY_LEFT && key != UI_KEY_RIGHT
            && key != UI_KEY_SHIFT_LEFT && key != UI_KEY_SHIFT_RIGHT) {
            find_move(d, w, find_arrow(key));
            return 1;
        }
        if (key == UI_KEY_RETURN || key == '\r' || key == '\n') {
            if (d->find_focus == FIND_REPL) {
                find_replace_one(d, w);
            } else {
                find_go(d, w, (ev->modifiers & UI_MOD_SHIFT) ? 0 : 1);
            }
            return 1;
        }
        if (ui_field_input(text, field, ev)) {
            FindLay L;

            find_layout(w, &L);
            ui_invalidate(L.field_x, d->find_focus == FIND_REPL ? L.repl_y : L.ctrl_y,
                          L.field_w, L.ctrl_h);
            return 1;
        }
        if (find_page(key)) {
            return 1;
        }
        return 0;
    }
    if (key == UI_KEY_RETURN || key == '\r' || key == '\n' || key == ' '
        || key == UI_KEY_SPACE) {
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
    if (ev->modifiers & (UI_MOD_CTRL | UI_MOD_ALT)) {
        return 0;
    }
    return 1;
}

static void
find_press(EditorDoc *d, UiWindow *w, int part, int mx, int my, const UiInputEvent *ev)
{
    UiState *ui;
    FindLay L;
    UiTextField *field;
    char *text;
    int fx;

    ui = ui_get();
    find_layout(w, &L);
    d->find_drag = 0;
    d->find_press = 0;
    d->find_inside = 0;
    if (part == FIND_FIELD || part == FIND_REPL) {
        if (part == FIND_REPL) {
            field = &d->replace_field;
            text = d->replace_text;
            fx = L.field_x;
        } else {
            field = &d->find_field;
            text = d->find_query;
            fx = L.field_x;
        }
        find_metrics(field);
        find_focus_set(d, w, part);
        d->find_drag = 1;
        ui_field_press(text, field, mx, my, ui_field_text_x(fx), ev->time,
                       (ev->modifiers & UI_MOD_SHIFT) ? 1 : 0);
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
editor_find_event(UiWindow *w, const UiInputEvent *ev)
{
    EditorDoc *d;
    UiState *ui;
    FindLay L;
    int mx, my, part, inside;
    UiTextField *field;
    char *text;
    int fx;

    d = find_doc(w);
    if (d == NULL || !find_shown(w)) {
        return 0;
    }
    ui = ui_get();
    if (ev->type == UI_INPUT_MOTION && ui->tracking == UI_TRACK_CARET && d->find_drag) {
        find_layout(w, &L);
        if (d->find_focus == FIND_REPL) {
            field = &d->replace_field;
            text = d->replace_text;
        } else {
            field = &d->find_field;
            text = d->find_query;
        }
        fx = ui_field_text_x(L.field_x);
        ui_field_drag(text, field, (int)ev->x, fx);
        return 1;
    }
    if (ev->type == UI_INPUT_MOTION && ui->tracking == UI_TRACK_BTN
        && d->find_press != 0) {
        inside = find_hit(w, (int)ev->x, (int)ev->y) == d->find_press;
        if (inside != d->find_inside) {
            d->find_inside = inside;
            ui_invalidate_window(w);
        }
        return 1;
    }
    if (ev->type != UI_INPUT_BUTTON) {
        return 0;
    }
    mx = (int)ev->x;
    my = (int)ev->y;
    if (ev->button == UI_BUTTON_LEFT_UP) {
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
    if (ev->button != UI_BUTTON_LEFT_DOWN) {
        return 0;
    }
    if (!find_in_header(w, mx, my)) {
        if (d->find_focus != FIND_DOC || d->find_field.focused
            || d->replace_field.focused || d->find_drag) {
            d->find_focus = FIND_DOC;
            d->find_field.focused = 0;
            d->replace_field.focused = 0;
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
    ui_window_set_key_input(w, editor_find_capture);
    w->edit_field = editor_find_edit_field;
    w->ibeam_at = editor_find_ibeam;
    d = find_doc(w);
    if (d != NULL) {
        find_metrics(&d->find_field);
        find_metrics(&d->replace_field);
    }
}

static void
find_open_mode(int replace)
{
    EditorDoc *d;
    UiWindow *w;
    char seeded[UI_FIELD_N];
    int height;

    d = editor_front();
    if (d == NULL) {
        return;
    }
    w = find_window(d);
    if (one_line_selection(d, seeded, UI_FIELD_N)) {
        memcpy(d->find_query, seeded, strlen(seeded) + 1);
    }
    if (replace) {
        d->find_replace = 1;
    } else {
        d->find_replace = 0;
    }
    height = d->find_replace ? FIND_REPLACE_H : UI_INFOSTRIP_H;
    ui_field_set(d->find_query, &d->find_field, d->find_query, 1, UI_FIELD_N);
    if (replace) {
        ui_field_set(d->replace_text, &d->replace_field, d->replace_text, 1,
                     UI_FIELD_N);
    }
    find_metrics(&d->find_field);
    find_metrics(&d->replace_field);
    d->find_focus = replace ? FIND_REPL : FIND_FIELD;
    d->find_field.focused = d->find_focus == FIND_FIELD;
    d->replace_field.focused = d->find_focus == FIND_REPL;
    d->find_drag = 0;
    d->find_press = 0;
    if (w == NULL) {
        return;
    }
    if (w->fixed_top != height) {
        w->fixed_top = height;
        editor_update_content_size(d, w);
        editor_scroll_to_caret(d, w);
    }
    ui_invalidate_window(w);
}

void
editor_find_open(void)
{
    find_open_mode(0);
}

void
editor_find_replace_open(void)
{
    EditorDoc *d;
    UiWindow *w;

    d = editor_front();
    w = find_window(d);
    if (d != NULL && d->find_replace && find_shown(w)) {
        find_hide(d, w);
        return;
    }
    find_open_mode(1);
}

int
editor_find_doc_caret(const UiWindow *w)
{
    EditorDoc *d;

    if (!find_shown(w)) {
        return 1;
    }
    d = find_doc(w);
    if (d == NULL) {
        return 1;
    }
    return d->find_focus == FIND_DOC;
}
