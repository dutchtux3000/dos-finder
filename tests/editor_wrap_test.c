#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "editor/editor.h"

void editor_rebuild_lines(EditorDoc *d);
int editor_insert(EditorDoc *d, const char *s, unsigned n);
void editor_caret_xy(EditorDoc *d, int *col, int *row);
unsigned editor_index_from_xy(EditorDoc *d, UiWindow *w, int mx, int my);

static int g_fail;

static void
expect_int(const char *name, int got, int want)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s: got %d want %d\n", name, got, want);
        g_fail++;
    }
}

void
ui_window_content_rect(const UiWindow *w, int *cx, int *cy, int *cw, int *ch)
{
    (void)w;
    *cx = 0;
    *cy = 0;
    *cw = 80;
    *ch = 100;
}

static EditorDoc *
make_doc(const char *s, int wrap, int cols)
{
    EditorDoc *d;
    unsigned n;

    d = (EditorDoc *)calloc(1, sizeof(*d));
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
    editor_rebuild_lines(d);
    return d;
}

static void
free_doc(EditorDoc *d)
{
    free(d->buf);
    free(d->lines);
    free(d);
}

static void
expect_rows(const char *name, EditorDoc *d, const unsigned *rows, int n)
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
    EditorDoc *d;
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
    editor_caret_xy(d, &col, &row);
    expect_int("nl col", col, 5);
    expect_int("nl row", row, 0);
    d->caret = 6;
    editor_caret_xy(d, &col, &row);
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
    editor_caret_xy(d, &col, &row);
    expect_int("boundary next col", col, 0);
    expect_int("boundary next row", row, 1);
    d->caret_end = 1;
    editor_caret_xy(d, &col, &row);
    expect_int("boundary end col", col, 6);
    expect_int("boundary end row", row, 0);
    d->caret = 11;
    d->caret_end = 0;
    editor_caret_xy(d, &col, &row);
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
    EditorDoc *d;

    d = make_doc("hello world", 0, 0);
    expect_int("next start", (int)editor_word_next(d, 0), 6);
    expect_int("next mid", (int)editor_word_next(d, 2), 6);
    expect_int("next second", (int)editor_word_next(d, 6), 11);
    expect_int("next eof", (int)editor_word_next(d, 11), 11);
    expect_int("prev eof", (int)editor_word_prev(d, 11), 6);
    expect_int("prev second", (int)editor_word_prev(d, 6), 0);
    expect_int("prev mid", (int)editor_word_prev(d, 3), 0);
    expect_int("prev zero", (int)editor_word_prev(d, 0), 0);
    free_doc(d);

    d = make_doc("hello,world", 0, 0);
    expect_int("next punct", (int)editor_word_next(d, 0), 6);
    expect_int("prev punct", (int)editor_word_prev(d, 6), 0);
    free_doc(d);

    d = make_doc("  hello", 0, 0);
    expect_int("next lead space", (int)editor_word_next(d, 0), 2);
    expect_int("prev from word", (int)editor_word_prev(d, 4), 2);
    expect_int("prev from end", (int)editor_word_prev(d, 7), 2);
    free_doc(d);
}

static void
test_insert_and_click(void)
{
    EditorDoc *d;
    UiWindow w;
    int col, row;
    unsigned idx;

    memset(&w, 0, sizeof(w));
    d = make_doc("hello world", 1, 5);
    d->caret = 0;
    d->sel_a = 0;
    d->sel_b = 0;
    expect_int("insert nl", editor_insert(d, "\n", 1), 1);
    expect_int("insert nphys", d->nphys, 2);
    expect_int("insert caret", (int)d->caret, 1);
    expect_int("insert row1", (int)d->lines[1], 1);
    free_doc(d);

    d = make_doc("hello", 0, 0);
    d->nphys = ED_MAX_LINES;
    d->caret = 0;
    d->sel_a = 0;
    d->sel_b = 0;
    expect_int("line cap", editor_insert(d, "\n", 1), 0);
    expect_int("line cap len", (int)d->len, 5);
    free_doc(d);

    d = make_doc("hello world", 1, 6);
    d->scroll_x = 0;
    d->scroll_y = 0;
    idx = editor_index_from_xy(d, &w, 6 * 8, 0);
    expect_int("click end idx", (int)idx, 6);
    expect_int("click end affinity", d->caret_end, 1);
    idx = editor_index_from_xy(d, &w, 0, 14);
    expect_int("click next idx", (int)idx, 6);
    expect_int("click next affinity", d->caret_end, 0);
    d->caret = idx;
    editor_caret_xy(d, &col, &row);
    expect_int("click next col", col, 0);
    expect_int("click next row", row, 1);
    free_doc(d);
}

int
main(void)
{
    test_rows();
    test_words();
    test_insert_and_click();
    if (g_fail) {
        fprintf(stderr, "%d failure%s\n", g_fail, g_fail == 1 ? "" : "s");
        return 1;
    }
    printf("editor wrap tests ok\n");
    return 0;
}
