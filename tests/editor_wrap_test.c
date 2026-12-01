#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/editor/buffer.h"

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
    editor_buffer_undo_clear(d);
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
    d->caret = 4;
    d->sel_a = 1;
    d->sel_b = 4;
    expect_int("line cap", editor_buffer_insert(d, "\n", 1), 0);
    expect_int("line cap len", (int)d->len, 5);
    expect_int("line cap text", strcmp(d->buf, "hello"), 0);
    expect_int("line cap selection", (int)d->sel_a, 1);
    expect_int("line cap selection end", (int)d->sel_b, 4);
    expect_int("line cap history", editor_buffer_can_undo(d), 0);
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
    expect_int("capacity history", editor_buffer_can_undo(d), 0);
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
    expect_int("text, rows, and undo use allocator", live_blocks, 4);
    original = b.buf;
    calls = resize_calls;
    fail_resize = 1;
    expect_int("custom failed growth", editor_buffer_grow(&b, 40000), 0);
    expect_int("failed growth preserves pointer", b.buf == original, 1);
    expect_int("failed growth preserves text", strcmp(b.buf, "test"), 0);
    fail_resize = 0;
    expect_int("custom successful growth", editor_buffer_grow(&b, 40000), 1);
    expect_int("custom growth dispatch", resize_calls - calls, 2);
    editor_buffer_undo_clear(&b);
    editor_buffer_resize(&b, b.buf, 0);
    editor_buffer_resize(&b, b.lines, 0);
    expect_int("custom releases every block", live_blocks, 0);
}

static void
expect_buf(const char *name, const EditorBuffer *d, const char *want)
{
    if (d->buf == NULL || strcmp(d->buf, want) != 0) {
        fprintf(stderr, "FAIL %s: got \"%s\" want \"%s\"\n",
                name, d->buf != NULL ? d->buf : "(null)", want);
        g_fail++;
    }
}

static void
place(EditorBuffer *d, unsigned at)
{
    d->caret = at;
    d->sel_a = at;
    d->sel_b = at;
}

static void
type_chars(EditorBuffer *d, const char *s)
{
    unsigned i;

    for (i = 0; s[i] != '\0'; i++) {
        place(d, d->len);
        if (!editor_buffer_insert(d, s + i, 1)) {
            fprintf(stderr, "FAIL type \"%s\" at %u\n", s, i);
            g_fail++;
            return;
        }
    }
}

static int
insert_block(EditorBuffer *d, unsigned n, char ch)
{
    char *fill;
    int ok;

    fill = (char *)malloc((size_t)n);
    if (fill == NULL) {
        fprintf(stderr, "FAIL undo fill alloc\n");
        g_fail++;
        return 0;
    }
    memset(fill, ch, (size_t)n);
    d->max_cap = ED_MAX_BYTES;
    place(d, d->len);
    ok = editor_buffer_insert(d, fill, n);
    free(fill);
    return ok;
}

static void
test_undo(void)
{
    EditorBuffer *d;
    char ch;
    int i;

    d = make_doc("", 0, 0);
    type_chars(d, "hello world");
    expect_buf("typed words", d, "hello world");
    expect_int("word group count", d->undo_n, 2);
    expect_int("undo world", editor_buffer_undo(d), 1);
    expect_buf("after world", d, "hello ");
    expect_int("undo hello", editor_buffer_undo(d), 1);
    expect_buf("after hello", d, "");
    expect_int("undo empty", editor_buffer_can_undo(d), 0);
    expect_int("redo hello", editor_buffer_redo(d), 1);
    expect_buf("redone hello", d, "hello ");
    expect_int("redo world", editor_buffer_redo(d), 1);
    expect_buf("redone world", d, "hello world");
    expect_int("undo for branch", editor_buffer_undo(d), 1);
    expect_int("redo available", editor_buffer_can_redo(d), 1);
    place(d, d->len);
    expect_int("branch type", editor_buffer_insert(d, "!", 1), 1);
    expect_buf("branch text", d, "hello !");
    expect_int("branch dropped redo", editor_buffer_can_redo(d), 0);
    free_doc(d);

    d = make_doc("", 0, 0);
    type_chars(d, "ab");
    expect_int("newline", editor_buffer_insert(d, "\n", 1), 1);
    type_chars(d, "c");
    expect_buf("newline text", d, "ab\nc");
    expect_int("newline groups", d->undo_n, 3);
    expect_int("undo c", editor_buffer_undo(d), 1);
    expect_buf("undo c text", d, "ab\n");
    expect_int("undo newline", editor_buffer_undo(d), 1);
    expect_buf("undo newline text", d, "ab");
    free_doc(d);

    d = make_doc("", 0, 0);
    type_chars(d, "ab");
    expect_int("tab", editor_buffer_insert(d, "    ", 4), 1);
    type_chars(d, "c");
    expect_int("tab groups", d->undo_n, 2);
    expect_int("undo after tab", editor_buffer_undo(d), 1);
    expect_buf("tab stays with word", d, "ab    ");
    expect_int("undo tab word", editor_buffer_undo(d), 1);
    expect_buf("tab word gone", d, "");
    free_doc(d);

    d = make_doc("", 0, 0);
    type_chars(d, "abcd");
    editor_buffer_delete_range(d, 3, 4);
    editor_buffer_delete_range(d, 2, 3);
    editor_buffer_delete_range(d, 1, 2);
    expect_buf("backspace run", d, "a");
    expect_int("backspace group", d->undo_n, 2);
    expect_int("undo backspace", editor_buffer_undo(d), 1);
    expect_buf("backspace restored", d, "abcd");
    free_doc(d);

    d = make_doc("abcdef", 0, 0);
    place(d, 2);
    editor_buffer_delete_range(d, 2, 3);
    editor_buffer_delete_range(d, 2, 3);
    editor_buffer_delete_range(d, 2, 3);
    expect_buf("delete run", d, "abf");
    expect_int("delete group", d->undo_n, 1);
    expect_int("undo delete", editor_buffer_undo(d), 1);
    expect_buf("delete restored", d, "abcdef");
    free_doc(d);

    d = make_doc("abcdef", 0, 0);
    place(d, 3);
    editor_buffer_delete_range(d, 2, 3);
    editor_buffer_delete_range(d, 2, 3);
    expect_buf("direction text", d, "abef");
    expect_int("direction groups", d->undo_n, 2);
    expect_int("undo forward", editor_buffer_undo(d), 1);
    expect_buf("forward restored", d, "abdef");
    expect_int("undo back", editor_buffer_undo(d), 1);
    expect_buf("back restored", d, "abcdef");
    free_doc(d);

    d = make_doc("", 0, 0);
    type_chars(d, "ab");
    editor_buffer_undo_break(d);
    expect_int("paste char", editor_buffer_insert(d, "X", 1), 1);
    editor_buffer_undo_break(d);
    type_chars(d, "c");
    expect_int("paste groups", d->undo_n, 3);
    expect_int("undo typed c", editor_buffer_undo(d), 1);
    expect_buf("after c", d, "abX");
    expect_int("undo paste", editor_buffer_undo(d), 1);
    expect_buf("after paste", d, "ab");
    expect_int("undo typed ab", editor_buffer_undo(d), 1);
    expect_buf("after ab", d, "");
    free_doc(d);

    d = make_doc("abcdef", 0, 0);
    d->sel_a = 1;
    d->sel_b = 4;
    d->caret = 4;
    expect_int("replace", editor_buffer_insert(d, "X", 1), 1);
    expect_int("replace continues", editor_buffer_insert(d, "y", 1), 1);
    expect_int("replace space", editor_buffer_insert(d, " ", 1), 1);
    expect_buf("replace typed", d, "aXy ef");
    expect_int("replace one step", d->undo_n, 1);
    expect_int("after closed space", editor_buffer_insert(d, "Z", 1), 1);
    expect_int("space closed the step", d->undo_n, 2);
    expect_buf("Z is its own step", d, "aXy Zef");
    expect_int("undo Z", editor_buffer_undo(d), 1);
    expect_buf("Z gone", d, "aXy ef");
    expect_int("undo replace", editor_buffer_undo(d), 1);
    expect_buf("selection restored", d, "abcdef");
    expect_int("restored sel", (int)d->sel_a, 1);
    expect_int("restored sel end", (int)d->sel_b, 4);
    free_doc(d);

    d = make_doc("", 0, 0);
    type_chars(d, "hi");
    expect_int("edit dirties", d->dirty, 1);
    editor_buffer_undo_mark_saved(d);
    expect_int("save cleans", d->dirty, 0);
    expect_int("undo save", editor_buffer_undo(d), 1);
    expect_buf("undone save", d, "");
    expect_int("undo dirties", d->dirty, 1);
    expect_int("redo save", editor_buffer_redo(d), 1);
    expect_buf("redone save", d, "hi");
    expect_int("redo cleans", d->dirty, 0);
    free_doc(d);

    d = make_doc("", 0, 0);
    type_chars(d, "a");
    editor_buffer_undo_mark_saved(d);
    expect_int("undo saved char", editor_buffer_undo(d), 1);
    expect_int("replace saved", editor_buffer_insert(d, "b", 1), 1);
    expect_buf("replaced save", d, "b");
    expect_int("lost save stays dirty", d->dirty, 1);
    expect_int("discarded save record", d->undo_n, 1);
    expect_int("undo replacement", editor_buffer_undo(d), 1);
    expect_buf("replacement gone", d, "");
    expect_int("still dirty", d->dirty, 1);
    expect_int("redo replacement", editor_buffer_redo(d), 1);
    expect_buf("redo stays replacement", d, "b");
    expect_int("redo stays dirty", d->dirty, 1);
    free_doc(d);

    d = make_doc("", 0, 0);
    type_chars(d, "a");
    editor_buffer_undo_break(d);
    type_chars(d, "b");
    editor_buffer_undo_mark_saved(d);
    editor_buffer_undo_break(d);
    type_chars(d, "c");
    expect_int("undo c only", editor_buffer_undo(d), 1);
    expect_buf("back at save", d, "ab");
    expect_int("save clean again", d->dirty, 0);
    expect_int("type over redo", editor_buffer_insert(d, "d", 1), 1);
    expect_buf("branched after save", d, "abd");
    expect_int("branch dirty", d->dirty, 1);
    expect_int("undo branch", editor_buffer_undo(d), 1);
    expect_buf("branch undone", d, "ab");
    expect_int("branch back to clean", d->dirty, 0);
    free_doc(d);

    d = make_doc("", 0, 0);
    type_chars(d, "hel");
    editor_buffer_undo_break(d);
    type_chars(d, "lo");
    expect_int("split word groups", d->undo_n, 2);
    expect_int("undo lo", editor_buffer_undo(d), 1);
    expect_buf("hel left", d, "hel");
    expect_int("undo hel", editor_buffer_undo(d), 1);
    expect_buf("word gone", d, "");
    free_doc(d);

    d = make_doc("abc", 0, 0);
    d->readonly = 1;
    expect_int("readonly insert", editor_buffer_insert(d, "!", 1), 0);
    expect_int("readonly records nothing", editor_buffer_can_undo(d), 0);
    expect_buf("readonly text", d, "abc");
    d->readonly = 0;
    place(d, d->len);
    expect_int("writable insert", editor_buffer_insert(d, "!", 1), 1);
    d->readonly = 1;
    expect_int("readonly can undo", editor_buffer_can_undo(d), 1);
    expect_int("readonly undo", editor_buffer_undo(d), 1);
    expect_buf("readonly undone", d, "abc");
    expect_int("readonly redo", editor_buffer_redo(d), 1);
    expect_buf("readonly redone", d, "abc!");
    free_doc(d);

    d = make_doc("z", 0, 0);
    d->dirty = 1;
    editor_buffer_undo_clear(d);
    expect_int("clear keeps dirty", d->dirty, 1);
    expect_int("clear drops history", editor_buffer_can_undo(d), 0);
    free_doc(d);

    d = make_doc("abcdef", 0, 0);
    d->cap = d->len;
    d->max_cap = d->len;
    place(d, d->len);
    editor_buffer_delete_range(d, d->len - 1, d->len);
    expect_buf("full delete", d, "abcde");
    expect_int("full undo", editor_buffer_undo(d), 1);
    expect_buf("full restored", d, "abcdef");
    free_doc(d);

    d = make_doc("", 0, 0);
    ch = 'x';
    for (i = 0; i < ED_UNDO_MAX + 1; i++) {
        editor_buffer_undo_break(d);
        place(d, d->len);
        if (!editor_buffer_insert(d, &ch, 1)) {
            fprintf(stderr, "FAIL limit insert %d\n", i);
            g_fail++;
            break;
        }
    }
    expect_int("limit records", d->undo_n, ED_UNDO_MAX);
    expect_int("limit len", (int)d->len, ED_UNDO_MAX + 1);
    expect_int("limit dirty", d->dirty, 1);
    for (i = 0; i < ED_UNDO_MAX; i++) {
        if (!editor_buffer_undo(d)) {
            fprintf(stderr, "FAIL limit undo %d\n", i);
            g_fail++;
            break;
        }
    }
    expect_int("limit remainder", (int)d->len, 1);
    expect_int("limit char", d->buf != NULL ? d->buf[0] : 0, 'x');
    expect_int("limit exhausted", editor_buffer_can_undo(d), 0);
    expect_int("limit extra undo", editor_buffer_undo(d), 0);
    expect_int("dropped baseline stays dirty", d->dirty, 1);
    free_doc(d);

    d = make_doc("", 0, 0);
    for (i = 0; i < 50; i++) {
        editor_buffer_undo_break(d);
        place(d, d->len);
        ch = 'a';
        if (!editor_buffer_insert(d, &ch, 1)) {
            g_fail++;
            break;
        }
    }
    editor_buffer_undo_mark_saved(d);
    for (i = 0; i < 60; i++) {
        editor_buffer_undo_break(d);
        place(d, d->len);
        ch = 'b';
        if (!editor_buffer_insert(d, &ch, 1)) {
            g_fail++;
            break;
        }
    }
    expect_int("shifted records", d->undo_n, ED_UNDO_MAX);
    expect_int("shifted len", (int)d->len, 110);
    for (i = 0; i < 60; i++) {
        if (!editor_buffer_undo(d)) {
            fprintf(stderr, "FAIL shifted undo %d\n", i);
            g_fail++;
            break;
        }
    }
    expect_int("shifted clean", d->dirty, 0);
    expect_int("shifted saved len", (int)d->len, 50);
    expect_int("shifted saved char", d->buf != NULL ? d->buf[0] : 0, 'a');
    expect_int("shifted saved last", d->buf != NULL ? d->buf[49] : 0, 'a');
    expect_int("past shifted save", editor_buffer_undo(d), 1);
    expect_int("past shifted dirty", d->dirty, 1);
    expect_int("past shifted len", (int)d->len, 49);
    expect_int("redo shifted save", editor_buffer_redo(d), 1);
    expect_int("redo shifted clean", d->dirty, 0);
    expect_int("redo shifted len", (int)d->len, 50);
    free_doc(d);

    d = make_doc("", 0, 0);
    expect_int("oversize insert",
               insert_block(d, ED_UNDO_BYTES + 100u, 'Q'), 1);
    expect_int("oversize kept", d->undo_n, 1);
    expect_int("oversize len", (int)d->len, (int)(ED_UNDO_BYTES + 100u));
    expect_int("oversize undo", editor_buffer_undo(d), 1);
    expect_int("oversize cleared", (int)d->len, 0);
    free_doc(d);

    d = make_doc("", 0, 0);
    expect_int("budget first", insert_block(d, 100000u, 'a'), 1);
    expect_int("budget second", insert_block(d, 40000u, 'b'), 1);
    expect_int("budget dropped oldest", d->undo_n, 1);
    expect_int("budget len", (int)d->len, 140000);
    expect_int("budget undo", editor_buffer_undo(d), 1);
    expect_int("budget kept first", (int)d->len, 100000);
    expect_int("budget first char", d->buf != NULL ? d->buf[0] : 0, 'a');
    expect_int("budget first end", d->buf != NULL ? d->buf[99999] : 0, 'a');
    expect_int("budget cannot undo first", editor_buffer_can_undo(d), 0);
    free_doc(d);
}

static void
expect_find(const char *name, EditorBuffer *d, const char *query,
            unsigned origin, int forward, int match_case, int whole_word,
            int want_ok, int want_at)
{
    unsigned at, n;
    int ok;
    char label[80];

    at = 99;
    n = 77;
    ok = editor_buffer_find(d, query, origin, forward, match_case, whole_word,
                            &at, &n);
    sprintf(label, "%s ok", name);
    expect_int(label, ok, want_ok);
    if (!want_ok) {
        sprintf(label, "%s at kept", name);
        expect_int(label, (int)at, 99);
        sprintf(label, "%s n kept", name);
        expect_int(label, (int)n, 77);
        return;
    }
    sprintf(label, "%s at", name);
    expect_int(label, (int)at, want_at);
    sprintf(label, "%s n", name);
    expect_int(label, (int)n, query != NULL ? (int)strlen(query) : 0);
}

static void
test_find(void)
{
    EditorBuffer *d;
    unsigned at, n;
    unsigned len;

    d = make_doc("Hello Cat category cat bobcat cat_dog", 0, 0);
    len = d->len;
    expect_find("fold", d, "hello", 0, 1, 0, 0, 1, 0);
    expect_find("case miss", d, "hello", 0, 1, 1, 0, 0, 0);
    expect_find("case hit", d, "Hello", 0, 1, 1, 0, 1, 0);
    expect_find("word first", d, "cat", 0, 1, 0, 1, 1, 6);
    expect_find("word next", d, "cat", 9, 1, 0, 1, 1, 19);
    expect_find("word wrap", d, "cat", 22, 1, 0, 1, 1, 6);
    expect_find("substr", d, "cat", 9, 1, 0, 0, 1, 10);
    expect_find("bobcat", d, "cat", 22, 1, 0, 0, 1, 26);
    expect_find("underscore", d, "cat", 0, 1, 0, 1, 1, 6);
    expect_find("uscore miss", d, "cat", 30, 1, 1, 1, 1, 19);
    expect_find("prev", d, "cat", 19, 0, 0, 1, 1, 6);
    expect_find("prev wrap", d, "cat", 0, 0, 0, 1, 1, 19);
    expect_find("absent", d, "zzz", 0, 1, 0, 0, 0, 0);
    expect_find("empty", d, "", 0, 1, 0, 0, 0, 0);
    expect_int("len kept", (int)d->len, (int)len);
    expect_int("clean", d->dirty, 0);
    expect_int("text kept", d->buf[0], 'H');
    free_doc(d);

    d = make_doc("ab ab", 0, 0);
    expect_find("second", d, "ab", 2, 1, 1, 1, 1, 3);
    expect_find("wrap forward", d, "ab", 5, 1, 1, 1, 1, 0);
    expect_find("wrap back", d, "ab", 0, 0, 1, 1, 1, 3);
    expect_find("only self", d, "ab ab", 5, 1, 1, 1, 1, 0);
    free_doc(d);

    d = make_doc("xx cat yy", 0, 0);
    expect_find("one forward", d, "cat", 6, 1, 1, 1, 1, 3);
    expect_find("one back", d, "cat", 3, 0, 1, 1, 1, 3);
    free_doc(d);

    d = make_doc("(cat) cat.", 0, 0);
    expect_find("punct", d, "cat", 0, 1, 1, 1, 1, 1);
    expect_find("dot", d, "cat", 6, 1, 1, 1, 1, 6);
    free_doc(d);

    d = make_doc("say hello world now", 0, 0);
    expect_find("phrase", d, "hello world", 0, 1, 1, 1, 1, 4);
    free_doc(d);

    d = make_doc("xhello worldx", 0, 0);
    expect_find("phrase glued", d, "hello world", 0, 1, 1, 1, 0, 0);
    expect_find("phrase loose", d, "hello world", 0, 1, 1, 0, 1, 1);
    free_doc(d);

    d = make_doc("aaa", 0, 0);
    expect_find("overlap", d, "aa", 0, 1, 1, 0, 1, 0);
    expect_find("overlap next", d, "aa", 2, 1, 1, 0, 1, 0);
    expect_find("overlap mid", d, "aa", 1, 1, 1, 0, 1, 1);
    free_doc(d);

    d = make_doc("A\xC1", 0, 0);
    expect_find("high fold", d, "a\xC1", 0, 1, 0, 0, 1, 0);
    expect_find("high exact", d, "a\xE1", 0, 1, 0, 0, 0, 0);
    expect_find("high same", d, "\xC1", 1, 1, 1, 0, 1, 1);
    free_doc(d);

    d = make_doc("hi", 0, 0);
    expect_find("too long", d, "hello", 0, 1, 0, 0, 0, 0);
    at = 3;
    n = 4;
    expect_int("null query", editor_buffer_find(d, NULL, 0, 1, 0, 0, &at, &n), 0);
    expect_int("null at", (int)at, 3);
    expect_int("null n", (int)n, 4);
    expect_int("null buf", editor_buffer_find(NULL, "a", 0, 1, 0, 0, &at, &n), 0);
    expect_int("null buf at", (int)at, 3);
    free_doc(d);
}

static void
expect_text(const char *name, const EditorBuffer *d, const char *want)
{
    const char *got;

    got = (d != NULL && d->buf != NULL) ? d->buf : "";
    if (strcmp(got, want) != 0) {
        fprintf(stderr, "FAIL %s: got \"%s\" want \"%s\"\n", name, got, want);
        g_fail++;
    }
}

static void
test_replace(void)
{
    EditorBuffer *d;
    unsigned at, n;
    int count;

    d = make_doc("cat", 0, 0);
    d->sel_a = 0;
    d->sel_b = 3;
    d->caret = 3;
    expect_int("one", editor_buffer_replace_span(d, 0, 3, "dog", 3), 1);
    expect_text("one text", d, "dog");
    expect_int("one caret", (int)d->caret, 3);
    expect_int("one sel", (int)d->sel_a, 3);
    expect_int("one dirty", d->dirty, 1);
    expect_int("one steps", d->undo_n, 1);
    expect_int("one open", d->undo_open, 0);
    expect_int("type after", editor_buffer_insert(d, "x", 1), 1);
    expect_text("type after text", d, "dogx");
    expect_int("type after steps", d->undo_n, 2);
    expect_int("undo type", editor_buffer_undo(d), 1);
    expect_text("undo type text", d, "dog");
    expect_int("undo replace", editor_buffer_undo(d), 1);
    expect_text("undo replace text", d, "cat");
    expect_int("redo replace", editor_buffer_redo(d), 1);
    expect_text("redo replace text", d, "dog");
    free_doc(d);

    d = make_doc("cat", 0, 0);
    expect_int("type before", editor_buffer_insert(d, "X", 1), 1);
    expect_int("type open", d->undo_open, 1);
    expect_int("replace after type",
               editor_buffer_replace_span(d, 1, 4, "dog", 3), 1);
    expect_text("replace after type text", d, "Xdog");
    expect_int("replace closed type", d->undo_n, 2);
    expect_int("undo replace only", editor_buffer_undo(d), 1);
    expect_text("type remains", d, "Xcat");
    expect_int("undo type", editor_buffer_undo(d), 1);
    expect_text("both undone", d, "cat");
    free_doc(d);

    d = make_doc("cat", 0, 0);
    expect_int("delete", editor_buffer_replace_span(d, 0, 3, "", 0), 1);
    expect_text("delete text", d, "");
    expect_int("delete caret", (int)d->caret, 0);
    expect_int("undo delete", editor_buffer_undo(d), 1);
    expect_text("undo delete text", d, "cat");
    free_doc(d);

    d = make_doc("", 0, 0);
    expect_int("seed", editor_buffer_insert(d, "a", 1), 1);
    expect_int("same", editor_buffer_replace_span(d, 0, 1, "a", 1), 2);
    expect_text("same text", d, "a");
    expect_int("same caret", (int)d->caret, 1);
    expect_int("same sel", (int)(d->sel_b - d->sel_a), 0);
    expect_int("same steps", d->undo_n, 1);
    expect_int("same closed", d->undo_open, 0);
    expect_int("same dirty", d->dirty, 1);
    expect_int("letter after same", editor_buffer_insert(d, "b", 1), 1);
    expect_text("letter after same text", d, "ab");
    expect_int("letter after same steps", d->undo_n, 2);
    free_doc(d);

    d = make_doc("a a a", 0, 0);
    count = editor_buffer_replace_all(d, "a", "b", 1, 1);
    expect_int("all count", count, 3);
    expect_text("all text", d, "b b b");
    expect_int("all steps", d->undo_n, 3);
    expect_int("all caret", (int)d->caret, 5);
    expect_int("undo last", editor_buffer_undo(d), 1);
    expect_text("undo last text", d, "b b a");
    expect_int("undo mid", editor_buffer_undo(d), 1);
    expect_text("undo mid text", d, "b a a");
    expect_int("undo first", editor_buffer_undo(d), 1);
    expect_text("undo first text", d, "a a a");
    free_doc(d);

    d = make_doc("a", 0, 0);
    expect_int("grow one", editor_buffer_replace_all(d, "a", "aa", 1, 0), 1);
    expect_text("grow one text", d, "aa");
    expect_int("grow steps", d->undo_n, 1);
    free_doc(d);

    d = make_doc("cat", 0, 0);
    expect_int("echo", editor_buffer_replace_all(d, "cat", "catcat", 1, 1), 1);
    expect_text("echo text", d, "catcat");
    free_doc(d);

    d = make_doc("aaa", 0, 0);
    expect_int("each", editor_buffer_replace_all(d, "a", "b", 1, 0), 3);
    expect_text("each text", d, "bbb");
    free_doc(d);

    d = make_doc("aaa", 0, 0);
    expect_int("overlap", editor_buffer_replace_all(d, "aa", "b", 1, 0), 1);
    expect_text("overlap text", d, "ba");
    free_doc(d);

    d = make_doc("Cat", 0, 0);
    expect_int("case miss", editor_buffer_replace_all(d, "cat", "dog", 1, 1), 0);
    expect_text("case miss text", d, "Cat");
    expect_int("case hit", editor_buffer_replace_all(d, "cat", "dog", 0, 1), 1);
    expect_text("case hit text", d, "dog");
    free_doc(d);

    d = make_doc("A", 0, 0);
    expect_int("fold same", editor_buffer_replace_all(d, "a", "A", 0, 0), 0);
    expect_text("fold same text", d, "A");
    expect_int("fold change", editor_buffer_replace_all(d, "a", "a", 0, 0), 1);
    expect_text("fold change text", d, "a");
    free_doc(d);

    d = make_doc("bobcat", 0, 0);
    expect_int("word miss", editor_buffer_replace_all(d, "cat", "x", 1, 1), 0);
    expect_text("word miss text", d, "bobcat");
    expect_int("word hit", editor_buffer_replace_all(d, "cat", "x", 1, 0), 1);
    expect_text("word hit text", d, "bobx");
    free_doc(d);

    d = make_doc("cat", 0, 0);
    d->readonly = 1;
    expect_int("ro span", editor_buffer_replace_span(d, 0, 3, "dog", 3), 0);
    expect_int("ro all", editor_buffer_replace_all(d, "cat", "dog", 1, 1), -1);
    expect_text("ro text", d, "cat");
    expect_int("ro steps", d->undo_n, 0);
    expect_int("ro dirty", d->dirty, 0);
    free_doc(d);

    d = make_doc("a a", 0, 0);
    d->max_cap = 4;
    expect_int("partial", editor_buffer_replace_all(d, "a", "bb", 1, 1), -1);
    expect_text("partial text", d, "bb a");
    expect_int("partial steps", d->undo_n, 1);
    expect_int("partial undo", editor_buffer_undo(d), 1);
    expect_text("partial undone", d, "a a");
    free_doc(d);

    d = make_doc("a", 0, 0);
    d->max_cap = 1;
    expect_int("full fail", editor_buffer_replace_all(d, "a", "bb", 1, 0), -1);
    expect_text("full fail text", d, "a");
    expect_int("full fail steps", d->undo_n, 0);
    free_doc(d);

    d = make_doc("a", 0, 0);
    d->nphys = ED_MAX_LINES;
    expect_int("line cap", editor_buffer_replace_span(d, 0, 1, "a\n", 2), 0);
    expect_text("line cap text", d, "a");
    free_doc(d);

    d = make_doc("ab ab", 0, 0);
    at = 9;
    n = 9;
    expect_int("next", editor_buffer_find_next(d, "ab", 3, 1, 1, &at, &n), 1);
    expect_int("next at", (int)at, 3);
    expect_int("next end", editor_buffer_find_next(d, "ab", 5, 1, 1, &at, &n), 0);
    expect_int("wrap still", editor_buffer_find(d, "ab", 5, 1, 1, 1, &at, &n), 1);
    expect_int("wrap at", (int)at, 0);
    free_doc(d);

    d = make_doc("Hello category", 0, 0);
    expect_int("match fold", editor_buffer_match_at(d, 0, 5, "hello", 0, 1), 1);
    expect_int("match short", editor_buffer_match_at(d, 0, 4, "hello", 0, 0), 0);
    expect_int("match word", editor_buffer_match_at(d, 6, 3, "cat", 1, 1), 0);
    expect_int("match part", editor_buffer_match_at(d, 6, 3, "cat", 1, 0), 1);
    expect_int("match empty", editor_buffer_match_at(d, 0, 0, "", 0, 0), 0);
    expect_int("all empty", editor_buffer_replace_all(d, "", "z", 0, 0), 0);
    expect_int("all null", editor_buffer_replace_all(NULL, "a", "b", 0, 0), -1);
    expect_int("span null", editor_buffer_replace_span(NULL, 0, 0, "a", 1), 0);
    free_doc(d);
}

int
main(void)
{
    test_allocator();
    test_rows();
    test_words();
    test_insert_and_index();
    test_mutations();
    test_undo();
    test_find();
    test_replace();
    if (g_fail) {
        fprintf(stderr, "%d failure%s\n", g_fail, g_fail == 1 ? "" : "s");
        return 1;
    }
    printf("editor wrap tests ok\n");
    return 0;
}
