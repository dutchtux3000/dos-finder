#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "editor/buffer.h"

static int g_fail;

static void
expect_int(const char *name, int got, int want)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s: got %d want %d\n", name, got, want);
        g_fail++;
    }
}

static EditorBuffer *
make_doc(const char *s, int wrap, int cols)
{
    EditorBuffer *d;
    unsigned n;

    d = (EditorBuffer *)calloc(1, sizeof(*d));
    if (d == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    n = (unsigned)strlen(s);
    d->buf = (char *)malloc((size_t)n + 8u);
    if (d->buf == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    memcpy(d->buf, s, (size_t)n + 1u);
    d->len = n;
    d->cap = n + 8u;
    d->max_cap = 100000u;
    d->wrap = wrap;
    d->wrap_cols = cols;
    editor_buffer_rebuild_lines(d);
    return d;
}

static void
free_doc(EditorBuffer *d)
{
    free(d->buf);
    free(d->lines);
    free(d);
}

static void
expect_rows(const char *name, EditorBuffer *d, const unsigned *rows, int n)
{
    int i;
    char label[64];

    expect_int(name, d->nlines, n);
    for (i = 0; i < n && i < d->nlines; i++) {
        sprintf(label, "%s row %d", name, i);
        expect_int(label, (int)d->lines[i], (int)rows[i]);
    }
}

static void
test_rows(void)
{
    EditorBuffer *d;
    unsigned rows[4];
    int col, row;

    d = make_doc("", 0, 0);
    rows[0] = 0;
    expect_rows("empty", d, rows, 1);
    expect_int("empty nphys", d->nphys, 1);
    free_doc(d);

    d = make_doc("hello\n", 0, 0);
    rows[0] = 0;
    rows[1] = 6;
    expect_rows("trailing nl", d, rows, 2);
    expect_int("trailing nphys", d->nphys, 2);
    d->caret = 5;
    editor_buffer_caret_position(d, &col, &row);
    expect_int("nl col", col, 5);
    expect_int("nl row", row, 0);
    d->caret = 6;
    editor_buffer_caret_position(d, &col, &row);
    expect_int("after nl col", col, 0);
    expect_int("after nl row", row, 1);
    free_doc(d);

    d = make_doc("ab\ncd", 1, 10);
    rows[0] = 0;
    rows[1] = 3;
    expect_rows("two physical", d, rows, 2);
    expect_int("two nphys", d->nphys, 2);
    free_doc(d);

    d = make_doc("hello", 1, 5);
    rows[0] = 0;
    expect_rows("exact fit", d, rows, 1);
    free_doc(d);

    d = make_doc("hello world", 1, 6);
    rows[0] = 0;
    rows[1] = 6;
    expect_rows("wrap at space", d, rows, 2);
    expect_int("wrap nphys", d->nphys, 1);
    d->caret = 6;
    d->caret_end = 0;
    editor_buffer_caret_position(d, &col, &row);
    expect_int("boundary next col", col, 0);
    expect_int("boundary next row", row, 1);
    d->caret_end = 1;
    editor_buffer_caret_position(d, &col, &row);
    expect_int("boundary end col", col, 6);
    expect_int("boundary end row", row, 0);
    d->caret = 11;
    d->caret_end = 0;
    editor_buffer_caret_position(d, &col, &row);
    expect_int("eof col", col, 5);
    expect_int("eof row", row, 1);
    free_doc(d);

    d = make_doc("hello world", 1, 5);
    rows[0] = 0;
    rows[1] = 5;
    rows[2] = 6;
    expect_rows("word fills width", d, rows, 3);
    free_doc(d);

    d = make_doc("abcdef", 1, 3);
    rows[0] = 0;
    rows[1] = 3;
    expect_rows("hard break", d, rows, 2);
    free_doc(d);

    d = make_doc("ab cd\n", 1, 5);
    rows[0] = 0;
    rows[1] = 6;
    expect_rows("newline on the boundary", d, rows, 2);
    free_doc(d);

    d = make_doc("     ", 1, 3);
    rows[0] = 0;
    rows[1] = 3;
    expect_rows("spaces", d, rows, 2);
    free_doc(d);
}

static void
test_words(void)
{
    EditorBuffer *d;

    d = make_doc("hello world", 0, 0);
    expect_int("next start", (int)editor_buffer_word_next(d, 0), 6);
    expect_int("next mid", (int)editor_buffer_word_next(d, 2), 6);
    expect_int("next second", (int)editor_buffer_word_next(d, 6), 11);
    expect_int("next eof", (int)editor_buffer_word_next(d, 11), 11);
    expect_int("prev eof", (int)editor_buffer_word_prev(d, 11), 6);
    expect_int("prev second", (int)editor_buffer_word_prev(d, 6), 0);
    expect_int("prev mid", (int)editor_buffer_word_prev(d, 3), 0);
    expect_int("prev zero", (int)editor_buffer_word_prev(d, 0), 0);
    free_doc(d);

    d = make_doc("hello,world", 0, 0);
    expect_int("next punct", (int)editor_buffer_word_next(d, 0), 6);
    expect_int("prev punct", (int)editor_buffer_word_prev(d, 6), 0);
    free_doc(d);

    d = make_doc("  hello", 0, 0);
    expect_int("next lead space", (int)editor_buffer_word_next(d, 0), 2);
    expect_int("prev from word", (int)editor_buffer_word_prev(d, 4), 2);
    expect_int("prev from end", (int)editor_buffer_word_prev(d, 7), 2);
    free_doc(d);
}

static void
test_insert_and_index(void)
{
    EditorBuffer *d;
    int col, row;
    unsigned idx;

    d = make_doc("hello world", 1, 5);
    d->caret = 0;
    d->sel_a = 0;
    d->sel_b = 0;
    expect_int("insert nl", editor_buffer_insert(d, "\n", 1), 1);
    expect_int("insert nphys", d->nphys, 2);
    expect_int("insert caret", (int)d->caret, 1);
    expect_int("insert row1", (int)d->lines[1], 1);
    free_doc(d);

    d = make_doc("hello", 0, 0);
    d->nphys = ED_MAX_LINES;
    d->caret = 0;
    d->sel_a = 0;
    d->sel_b = 0;
    expect_int("line cap", editor_buffer_insert(d, "\n", 1), 0);
    expect_int("line cap len", (int)d->len, 5);
    free_doc(d);

    d = make_doc("hello world", 1, 6);
    idx = editor_buffer_index_at(d, 6, 0);
    expect_int("click end idx", (int)idx, 6);
    expect_int("click end affinity", d->caret_end, 1);
    idx = editor_buffer_index_at(d, 0, 1);
    expect_int("click next idx", (int)idx, 6);
    expect_int("click next affinity", d->caret_end, 0);
    d->caret = idx;
    editor_buffer_caret_position(d, &col, &row);
    expect_int("click next col", col, 0);
    expect_int("click next row", row, 1);
    free_doc(d);
}

static void
test_mutations(void)
{
    EditorBuffer *d;

    d = make_doc("ab\ncd", 0, 0);
    d->sel_a = 4;
    d->sel_b = 1;
    expect_int("replace selection", editor_buffer_insert(d, "XY", 2), 1);
    expect_int("replace bytes", strcmp(d->buf, "aXYd"), 0);
    expect_int("replace caret", (int)d->caret, 3);
    expect_int("replace selection collapsed", (int)d->sel_a, (int)d->sel_b);
    expect_int("replace physical lines", d->nphys, 1);
    expect_int("replace dirty", d->dirty, 1);
    d->readonly = 1;
    expect_int("read-only insert", editor_buffer_insert(d, "!", 1), 0);
    expect_int("read-only unchanged", strcmp(d->buf, "aXYd"), 0);
    d->readonly = 0;
    editor_buffer_delete_range(d, 1, 999);
    expect_int("delete clamps end", strcmp(d->buf, "a"), 0);
    expect_int("delete caret", (int)d->caret, 1);
    expect_int("delete rows", d->nlines, 1);
    free_doc(d);
    d = make_doc("a", 0, 0);
    d->caret = d->sel_a = d->sel_b = 1;
    d->max_cap = d->cap;
    expect_int("capacity limit", editor_buffer_insert(d, "0123456789", 10), 0);
    expect_int("capacity unchanged", strcmp(d->buf, "a"), 0);
    expect_int("negative coordinates", (int)editor_buffer_index_at(d, -1, -1), 0);
    expect_int("past last row", (int)editor_buffer_index_at(d, 99, 99), 1);
    free_doc(d);
}

static int resize_calls, fail_resize, live_blocks;

static void *
custom_resize(void *p, unsigned long n)
{
    resize_calls++;
    if (n == 0) {
        if (p != NULL) {
            live_blocks--;
        }
        free(p);
        return NULL;
    }
    if (fail_resize) {
        return NULL;
    }
    if (p == NULL) {
        live_blocks++;
    }
    return realloc(p, (size_t)n);
}

static void
test_allocator(void)
{
    EditorBuffer b;
    char *original;
    int calls;

    memset(&b, 0, sizeof(b));
    b.resize = custom_resize;
    b.max_cap = ED_MAX_BYTES;
    expect_int("custom insert", editor_buffer_insert(&b, "test", 4), 1);
    expect_int("text and rows use allocator", live_blocks, 2);
    original = b.buf;
    calls = resize_calls;
    fail_resize = 1;
    expect_int("custom failed growth", editor_buffer_grow(&b, 40000), 0);
    expect_int("failed growth preserves pointer", b.buf == original, 1);
    expect_int("failed growth preserves text", strcmp(b.buf, "test"), 0);
    fail_resize = 0;
    expect_int("custom successful growth", editor_buffer_grow(&b, 40000), 1);
    expect_int("custom growth dispatch", resize_calls - calls, 2);
    editor_buffer_resize(&b, b.buf, 0);
    editor_buffer_resize(&b, b.lines, 0);
    expect_int("custom releases both blocks", live_blocks, 0);
}

int
main(void)
{
    test_allocator();
    test_rows();
    test_words();
    test_insert_and_index();
    test_mutations();
    if (g_fail) {
        fprintf(stderr, "%d failure%s\n", g_fail, g_fail == 1 ? "" : "s");
        return 1;
    }
    printf("editor wrap tests ok\n");
    return 0;
}
