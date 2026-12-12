#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui/damage.h"

/* Keep the actual editor command and damage paths, with no display or files. */
#include "../src/apps/editor/editor.c"

static UiState state;
static UiDamageList damage;
static const char *clipboard;

UiState *
ui_get(void)
{
    return &state;
}
void
ui_mark_dirty(void)
{
    damage.all = 1;
    damage.n = 0;
}
void
ui_invalidate(int x, int y, int w, int h)
{
    ui_damage_add(&damage, x, y, w, h, 640, 480);
}
void
plat_beep(void)
{
    assert(0);
}
int
plat_clip_put(const char *text, int n)
{
    (void)text;
    (void)n;
    return 1;
}
int
plat_clip_get(char *text, int n)
{
    int len;
    len = (int)strlen(clipboard);
    assert(len < n);
    memcpy(text, clipboard, (size_t)len);
    return len;
}

static UiWindow *
setup(EditorDoc *d, const char *text, int wrap)
{
    UiWindow *w;

    memset(&state, 0, sizeof(state));
    memset(d, 0, sizeof(*d));
    d->text.max_cap = ED_MAX_BYTES;
    d->text.wrap = wrap;
    d->text.wrap_cols = -1;
    assert(editor_buffer_insert(&d->text, text, (unsigned)strlen(text)));
    d->text.dirty = 0;
    d->text.caret = d->text.sel_a = d->text.sel_b = 0;
    strcpy(d->title, "Test");
    w = &state.windows[0];
    w->in_use = 1;
    w->kind = UI_WK_DOCUMENT;
    w->model = d;
    w->x = 0;
    w->y = UI_MENUBAR_H;
    w->w = 640;
    w->h = 480 - UI_MENUBAR_H;
    w->has_scroll = 1;
    editor_update_content_size(d, w);
    ui_damage_reset(&damage);
    return w;
}

static void
release(EditorDoc *d)
{
    editor_buffer_undo_clear(&d->text);
    free(d->text.buf);
    free(d->text.lines);
}

static void
key(EditorDoc *d, UiWindow *w, long code)
{
    GrEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = code;
    ev.p2 = GRKEY_KEYCODE;
    editor_key(d, w, &ev);
}

static int
covered(int x, int y)
{
    int i;
    if (damage.all) return 1;
    for (i = 0; i < damage.n; i++) {
        if (x >= damage.r[i].x && x < damage.r[i].x + damage.r[i].w
            && y >= damage.r[i].y && y < damage.r[i].y + damage.r[i].h) {
            return 1;
        }
    }
    return 0;
}

static void
test_typing_and_deleting(void)
{
    EditorDoc d;
    UiWindow *w;
    int cx, cy, cw, ch;

    w = setup(&d, "one\ntwo\nthree", 0);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    key(&d, w, GrKey_BackSpace);
    assert(!damage.all && damage.n == 0);
    d.text.caret = d.text.sel_a = d.text.sel_b = 1;
    key(&d, w, 'X');
    assert(!damage.all && covered(cx, cy));
    assert(!covered(cx, cy + ED_CHH));
    assert(covered(w->x + 100, w->y + 5));
    assert(w->title[0] == '*');
    ui_damage_reset(&damage);
    key(&d, w, GrKey_BackSpace);
    assert(!damage.all && covered(cx, cy));
    assert(!covered(cx, cy + ED_CHH));
    assert(!covered(w->x + 100, w->y + 5));
    ui_damage_reset(&damage);
    key(&d, w, GrKey_Right);
    assert(!damage.all && covered(cx + ED_CHW, cy));
    assert(!covered(cx, cy + ED_CHH));
    release(&d);
}

static void
test_replacement_and_clipboard(void)
{
    EditorDoc d;
    UiWindow *w;
    int cx, cy, cw, ch;

    w = setup(&d, "one\ntwo\nthree", 0);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    d.text.sel_a = 0;
    d.text.sel_b = d.text.caret = 1;
    key(&d, w, 'X');
    assert(d.text.len == 13 && d.text.buf[0] == 'X');
    assert(!damage.all && covered(cx, cy) && !covered(cx, cy + ED_CHH));
    ui_damage_reset(&damage);
    d.text.sel_a = 4;
    d.text.sel_b = d.text.caret = 7;
    editor_cut(&d);
    assert(!damage.all && covered(cx, cy + ED_CHH));
    assert(!covered(cx, cy + 2 * ED_CHH));
    ui_damage_reset(&damage);
    clipboard = "longer";
    editor_paste(&d);
    assert(!damage.all && covered(cx, cy + ED_CHH));
    assert(!covered(cx, cy + 2 * ED_CHH));
    ui_damage_reset(&damage);
    d.text.sel_a = 4;
    d.text.sel_b = d.text.caret = 10;
    editor_clear(&d);
    assert(!damage.all && covered(cx, cy + ED_CHH));
    release(&d);
}

static void
test_row_shift_and_scrollbars(void)
{
    EditorDoc d;
    UiWindow *w;
    int cx, cy, cw, ch, vx, vy, vh;

    w = setup(&d, "one\ntwo\nthree", 0);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    ui_vscroll_rect(w, &vx, &vy, &vh);
    d.text.caret = d.text.sel_a = d.text.sel_b = 5;
    key(&d, w, GrKey_Return);
    assert(!damage.all && covered(cx, cy + 3 * ED_CHH));
    assert(!covered(cx, cy));
    assert(covered(vx, vy));
    ui_damage_reset(&damage);
    key(&d, w, GrKey_BackSpace);
    assert(!damage.all && covered(cx, cy + 3 * ED_CHH));
    assert(!covered(cx, cy));
    assert(covered(vx, vy));
    release(&d);
}

static void
test_wrap_reflow(void)
{
    EditorDoc d;
    UiWindow *w;
    char text[200];
    int cx, cy, cw, ch, cols;

    memset(text, 'a', 90);
    strcpy(text + 90, "\nnext paragraph");
    w = setup(&d, text, 1);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    cols = d.text.wrap_cols;
    assert(cols > 0 && cols < 90);
    d.text.caret = d.text.sel_a = d.text.sel_b = 1;
    key(&d, w, 'X');
    assert(!damage.all && covered(cx, cy + ED_CHH));
    assert(!covered(cx, cy + 2 * ED_CHH));
    release(&d);

    /* An additional visual row shifts the following paragraph too. */
    memset(text, 'a', (size_t)cols);
    strcpy(text + cols, "\nnext paragraph");
    w = setup(&d, text, 1);
    d.text.caret = d.text.sel_a = d.text.sel_b = 1;
    key(&d, w, 'X');
    assert(!damage.all && covered(cx, cy + 2 * ED_CHH));
    release(&d);
}

static void
test_scroll_reveal_and_width(void)
{
    EditorDoc d;
    UiWindow *w;
    char text[200];
    int cx, cy, cw, ch, vx, vy, vh;

    w = setup(&d, "one", 0);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    key(&d, w, 'X');
    assert(!damage.all && covered(cx, cy + ch));
    assert(!covered(cx, cy + ED_CHH));
    release(&d);

    memset(text, 'a', 120);
    text[120] = '\0';
    w = setup(&d, text, 0);
    key(&d, w, GrKey_End);
    assert(w->scroll_x > 0);
    assert(covered(cx, cy) && covered(cx + cw - 1, cy + ch - 1));
    assert(covered(cx, cy + ch));
    release(&d);

    memset(text, '\n', 60);
    text[60] = '\0';
    w = setup(&d, text, 0);
    ui_vscroll_rect(w, &vx, &vy, &vh);
    key(&d, w, GrKey_PageDown);
    assert(w->scroll_y > 0 && covered(vx, vy));
    assert(covered(cx, cy) && covered(cx + cw - 1, cy + ch - 1));
    release(&d);
}

int
main(void)
{
    test_typing_and_deleting();
    test_replacement_and_clipboard();
    test_row_shift_and_scrollbars();
    test_wrap_reflow();
    test_scroll_reveal_and_width();
    puts(
        "Editor damage: maximized edits, replacement, clipboard, reflow, and scrollbars passed");
    return 0;
}
