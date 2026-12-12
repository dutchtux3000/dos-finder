#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "apps/editor/view.h"

static int content_x = 20, content_y = 40, content_w = 49, content_h = 28;

void
ui_window_content_rect(const UiWindow *w, int *x, int *y, int *width, int *height)
{
    (void)w;
    *x = content_x;
    *y = content_y;
    *width = content_w;
    *height = content_h;
}

void
ui_window_scroll_rect(const UiWindow *w, int *x, int *y, int *width, int *height)
{
    int top;

    ui_window_content_rect(w, x, y, width, height);
    if (w == NULL || w->fixed_top <= 0) {
        return;
    }
    top = w->fixed_top;
    if (top >= *height) {
        top = *height > 0 ? *height - 1 : 0;
    }
    *y += top;
    *height -= top;
}

static void
init_doc(EditorDoc *d, const char *text, int wrap)
{
    size_t n;

    memset(d, 0, sizeof(*d));
    n = strlen(text);
    d->text.buf = (char *)malloc(n + 1);
    assert(d->text.buf != NULL);
    memcpy(d->text.buf, text, n + 1);
    d->text.len = (unsigned)n;
    d->text.cap = (unsigned)n;
    d->text.max_cap = ED_MAX_BYTES;
    d->text.wrap = wrap;
    editor_buffer_rebuild_lines(&d->text);
}

static void
free_doc(EditorDoc *d)
{
    free(d->text.lines);
    free(d->text.buf);
}

static void
test_wrap_and_hit(void)
{
    EditorDoc d;
    UiWindow w;
    unsigned index;

    memset(&w, 0, sizeof(w));
    init_doc(&d, "hello world", 1);
    d.scroll_x = w.scroll_x = 100;
    editor_update_content_size(&d, &w);
    assert(d.text.wrap_cols == 6 && d.text.nlines == 2);
    assert(w.content_w == 48 && w.content_h == 36);
    assert(d.scroll_x == 0 && w.scroll_x == 0);
    index = editor_index_from_xy(&d, &w, content_x + 48, content_y);
    assert(index == 6 && d.text.caret_end == 1);
    index = editor_index_from_xy(&d, &w, content_x, content_y + ED_CHH);
    assert(index == 6 && d.text.caret_end == 0);
    d.scroll_y = 14;
    assert(editor_index_from_xy(&d, &w, content_x, content_y) == 6);
    d.scroll_y = 0;
    assert(editor_index_from_xy(&d, &w, -100, -100) == 0);
    assert(editor_index_from_xy(&d, &w, 1000, 1000) == d.text.len);
    content_w = 25;
    editor_update_content_size(&d, &w);
    assert(d.text.wrap_cols == 3 && d.text.nlines == 4);
    assert(w.content_w == 24 && w.content_h == 64);
    content_w = 1;
    editor_update_content_size(&d, &w);
    assert(d.text.wrap_cols == 1 && w.content_w == ED_CHW);
    free_doc(&d);
}

static void
test_scroll_and_size(void)
{
    EditorDoc d;
    UiWindow w;

    memset(&w, 0, sizeof(w));
    content_w = 40;
    content_h = 28;
    init_doc(&d, "abcdefghij\nsecond\nend", 0);
    editor_update_content_size(&d, &w);
    assert(w.content_w == 88 && w.content_h == 50);
    d.text.caret = d.text.len;
    editor_scroll_to_caret(&d, &w);
    assert(d.scroll_y == 14 && w.scroll_y == 14);
    d.text.caret = 10;
    editor_scroll_to_caret(&d, &w);
    assert(d.scroll_x == 48 && w.scroll_x == 48);
    assert(d.scroll_y == 0 && w.scroll_y == 0);
    assert(editor_index_from_xy(&d, &w, content_x, content_y) == 6);
    d.text.caret = 0;
    editor_scroll_to_caret(&d, &w);
    assert(d.scroll_x == 0 && w.scroll_x == 0);
    w.scroll_x = w.scroll_y = 10000;
    editor_update_content_size(&d, &w);
    assert(w.scroll_x == 48 && d.scroll_x == 48);
    assert(w.scroll_y == 22 && d.scroll_y == 22);
    w.scroll_x = w.scroll_y = -100;
    editor_update_content_size(&d, &w);
    assert(d.scroll_x == 0 && d.scroll_y == 0);
    d.text.wrap = 1;
    editor_update_content_size(&d, &w);
    assert(d.scroll_x == 0 && w.scroll_x == 0 && d.text.wrap_cols == 4);
    d.text.wrap = 0;
    editor_update_content_size(&d, &w);
    assert(d.text.wrap_cols == 0 && d.text.nlines == 3);
    assert(w.content_w == 88);
    free_doc(&d);
}

int
main(void)
{
    test_wrap_and_hit();
    test_scroll_and_size();
    puts(
        "Editor view: pixel hit testing, wrap resize, content size, caret reveal, and scroll clamping passed");
    return 0;
}
