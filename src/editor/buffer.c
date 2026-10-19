#include <stdlib.h>
#include <string.h>
#include "editor/editor.h"

#define ED_CHW 8
#define ED_CHH 14

void editor_rebuild_lines(EditorDoc *d);
int  editor_grow(EditorDoc *d, unsigned need);
void editor_delete_range(EditorDoc *d, unsigned a, unsigned b);
int  editor_insert(EditorDoc *d, const char *s, unsigned n);
unsigned editor_index_from_xy(EditorDoc *d, UiWindow *w, int mx, int my);
void editor_caret_xy(EditorDoc *d, int *col, int *row);
void editor_scroll_to_caret(EditorDoc *d, UiWindow *w);
void editor_update_content_size(EditorDoc *d, UiWindow *w);
unsigned editor_sel_lo(const EditorDoc *d);
unsigned editor_sel_hi(const EditorDoc *d);

unsigned
editor_sel_lo(const EditorDoc *d)
{
    return d->sel_a < d->sel_b ? d->sel_a : d->sel_b;
}

unsigned
editor_sel_hi(const EditorDoc *d)
{
    return d->sel_a < d->sel_b ? d->sel_b : d->sel_a;
}

static int
is_word_byte(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')
        || (c >= 'a' && c <= 'z') || c == '_';
}

unsigned
editor_word_next(const EditorDoc *d, unsigned at)
{
    if (d == NULL || d->buf == NULL) {
        return 0;
    }
    if (at > d->len) {
        at = d->len;
    }
    if (at < d->len && is_word_byte((unsigned char)d->buf[at])) {
        while (at < d->len && is_word_byte((unsigned char)d->buf[at])) {
            at++;
        }
    }
    while (at < d->len && !is_word_byte((unsigned char)d->buf[at])) {
        at++;
    }
    return at;
}

unsigned
editor_word_prev(const EditorDoc *d, unsigned at)
{
    if (d == NULL || d->buf == NULL || at == 0) {
        return 0;
    }
    if (at > d->len) {
        at = d->len;
    }
    at--;
    while (at > 0 && !is_word_byte((unsigned char)d->buf[at])) {
        at--;
    }
    while (at > 0 && is_word_byte((unsigned char)d->buf[at - 1])) {
        at--;
    }
    return at;
}

static int
row_nl(const EditorDoc *d, unsigned start, unsigned end)
{
    return end > start && end <= d->len && d->buf[end - 1] == '\n';
}

/* Highest index that can be written, inclusive. */
static int
ensure_lines(EditorDoc *d, int last_index)
{
    unsigned *p;
    int cap;

    if (last_index < 0) {
        return 0;
    }
    if (d->lines != NULL && last_index <= d->lines_cap) {
        return 1;
    }
    cap = d->lines_cap > 0 ? d->lines_cap : 128;
    while (cap < last_index) {
        if (cap > 1000000) {
            return 0;
        }
        cap *= 2;
    }
    p = (unsigned *)realloc(d->lines, sizeof(unsigned) * (unsigned)(cap + 1));
    if (p == NULL) {
        return 0;
    }
    d->lines = p;
    d->lines_cap = cap;
    return 1;
}

/* Byte index where the visual row that starts at `start` ends.
 * A newline is included. A soft break prefers the last space or tab
 * that fits; a word longer than the width is cut. */
static unsigned
visual_end(const EditorDoc *d, unsigned start)
{
    unsigned i, limit, brk, cols;

    if (d->buf == NULL || start >= d->len) {
        return d->len;
    }
    cols = 0;
    if (d->wrap && d->wrap_cols > 0) {
        cols = (unsigned)d->wrap_cols;
    }
    if (cols == 0) {
        for (i = start; i < d->len; i++) {
            if (d->buf[i] == '\n') {
                return i + 1;
            }
        }
        return d->len;
    }
    limit = start + cols;
    if (limit > d->len) {
        limit = d->len;
    }
    brk = start;
    for (i = start; i < limit; i++) {
        if (d->buf[i] == '\n') {
            return i + 1;
        }
        if (d->buf[i] == ' ' || d->buf[i] == '\t') {
            brk = i + 1;
        }
    }
    if (i >= d->len) {
        return d->len;
    }
    /* The next byte is a newline and the preceding columns fit. */
    if (d->buf[i] == '\n') {
        return i + 1;
    }
    if (brk > start) {
        return brk;
    }
    return start + cols;
}

void
editor_rebuild_lines(EditorDoc *d)
{
    unsigned i, next;
    int phys;

    if (d == NULL) {
        return;
    }
    phys = 1;
    if (d->buf != NULL) {
        for (i = 0; i < d->len; i++) {
            if (d->buf[i] == '\n') {
                phys++;
            }
        }
    }
    d->nphys = phys;
    d->nlines = 0;
    if (!ensure_lines(d, 1)) {
        return;
    }
    i = 0;
    for (;;) {
        if (!ensure_lines(d, d->nlines)) {
            break;
        }
        d->lines[d->nlines++] = i;
        if (d->buf == NULL || i >= d->len) {
            break;
        }
        next = visual_end(d, i);
        if (next <= i) {
            next = i + 1;
        }
        if (next >= d->len) {
            if (d->len > 0 && d->buf[d->len - 1] == '\n') {
                if (ensure_lines(d, d->nlines)) {
                    d->lines[d->nlines++] = d->len;
                }
            }
            break;
        }
        i = next;
    }
    if (d->lines != NULL && ensure_lines(d, d->nlines)) {
        d->lines[d->nlines] = d->len;
    }
}

int
editor_grow(EditorDoc *d, unsigned need)
{
    unsigned ncap;
    char *nb;
    if (need <= d->cap) {
        return 1;
    }
    if (need > d->max_cap) {
        return 0;
    }
    ncap = d->cap ? d->cap : 4096u;
    while (ncap < need) {
        if (ncap > d->max_cap / 2u) {
            ncap = d->max_cap;
            break;
        }
        ncap *= 2u;
    }
    if (ncap > d->max_cap) {
        ncap = d->max_cap;
    }
    if (ncap < need) {
        return 0;
    }
    nb = (char *)realloc(d->buf, ncap + 1u);
    if (nb == NULL) {
        return 0;
    }
    d->buf = nb;
    d->cap = ncap;
    return 1;
}

void
editor_delete_range(EditorDoc *d, unsigned a, unsigned b)
{
    unsigned n;
    if (b > d->len) {
        b = d->len;
    }
    if (a >= b) {
        return;
    }
    n = b - a;
    memmove(d->buf + a, d->buf + b, (size_t)(d->len - b));
    d->len -= n;
    d->buf[d->len] = '\0';
    d->caret = a;
    d->sel_a = d->sel_b = a;
    d->caret_end = 0;
    d->dirty = 1;
    editor_rebuild_lines(d);
}

int
editor_insert(EditorDoc *d, const char *s, unsigned n)
{
    unsigned a, b, i, nl;
    if (d->readonly || s == NULL || n == 0) {
        return 0;
    }
    a = editor_sel_lo(d);
    b = editor_sel_hi(d);
    if (b > a) {
        editor_delete_range(d, a, b);
    }
    nl = 0;
    for (i = 0; i < n; i++) {
        if (s[i] == '\n') {
            nl++;
        }
    }
    if (d->nphys + (int)nl > ED_MAX_LINES) {
        return 0;
    }
    if (!editor_grow(d, d->len + n + 1u)) {
        return 0;
    }
    memmove(d->buf + d->caret + n, d->buf + d->caret, (size_t)(d->len - d->caret));
    memcpy(d->buf + d->caret, s, (size_t)n);
    d->len += n;
    d->buf[d->len] = '\0';
    d->caret += n;
    d->sel_a = d->sel_b = d->caret;
    d->caret_end = 0;
    d->dirty = 1;
    editor_rebuild_lines(d);
    return 1;
}

void
editor_caret_xy(EditorDoc *d, int *col, int *row)
{
    int r;
    unsigned start, end;

    *col = 0;
    *row = 0;
    if (d->nlines < 1 || d->lines == NULL) {
        return;
    }
    if (d->caret_end) {
        for (r = 0; r < d->nlines; r++) {
            start = d->lines[r];
            end = (r + 1 < d->nlines) ? d->lines[r + 1] : d->len;
            if (!row_nl(d, start, end) && end == d->caret
                && r + 1 < d->nlines) {
                *row = r;
                *col = (int)(end - start);
                return;
            }
        }
    }
    for (r = 0; r < d->nlines; r++) {
        start = d->lines[r];
        end = (r + 1 < d->nlines) ? d->lines[r + 1] : d->len;
        if (d->caret < start) {
            break;
        }
        if (d->caret == end && r + 1 < d->nlines) {
            continue;
        }
        if (d->caret > end) {
            continue;
        }
        *row = r;
        if (row_nl(d, start, end)
            && (d->caret == end || d->caret == end - 1)) {
            *col = (int)(end - start - 1);
        } else {
            *col = (int)(d->caret - start);
        }
        return;
    }
    *row = d->nlines - 1;
    start = d->lines[*row];
    if (row_nl(d, start, d->len) && d->caret + 1 >= d->len) {
        *col = (int)(d->len - start - 1);
    } else if (d->caret >= start) {
        *col = (int)(d->caret - start);
    }
}

unsigned
editor_index_from_xy(EditorDoc *d, UiWindow *w, int mx, int my)
{
    int cx, cy, cw, ch, col, row;
    unsigned start, end, linelen;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    col = (mx - cx + d->scroll_x) / ED_CHW;
    row = (my - cy + d->scroll_y) / ED_CHH;
    if (col < 0) {
        col = 0;
    }
    if (row < 0) {
        row = 0;
    }
    d->caret_end = 0;
    if (d->nlines < 1 || d->lines == NULL) {
        return 0;
    }
    if (row >= d->nlines) {
        row = d->nlines - 1;
    }
    start = d->lines[row];
    end = (row + 1 < d->nlines) ? d->lines[row + 1] : d->len;
    linelen = end - start;
    if (row_nl(d, start, end)) {
        linelen--;
    }
    if ((unsigned)col > linelen) {
        col = (int)linelen;
    }
    /* Past the last cell of a soft-wrapped row: stay on this row.
     * The byte index is the start of the next row. */
    if (!row_nl(d, start, end) && row + 1 < d->nlines
        && (unsigned)col == linelen && linelen > 0) {
        d->caret_end = 1;
    }
    return start + (unsigned)col;
}

void
editor_update_content_size(EditorDoc *d, UiWindow *w)
{
    int r, maxc, linelen, cols, cx, cy, cw, ch, maxs;
    unsigned start, end;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    cols = 0;
    if (d->wrap) {
        cols = (cw - 1) / ED_CHW;
        if (cols < 1) {
            cols = 1;
        }
    }
    if (cols != d->wrap_cols) {
        d->wrap_cols = cols;
        editor_rebuild_lines(d);
    }
    if (d->wrap) {
        w->content_w = d->wrap_cols * ED_CHW;
        if (w->content_w < 8) {
            w->content_w = 8;
        }
        d->scroll_x = 0;
        w->scroll_x = 0;
    } else {
        maxc = 1;
        for (r = 0; r < d->nlines; r++) {
            start = d->lines[r];
            end = (r + 1 < d->nlines) ? d->lines[r + 1] : d->len;
            linelen = (int)(end - start);
            if (row_nl(d, start, end)) {
                linelen--;
            }
            if (linelen > maxc) {
                maxc = linelen;
            }
        }
        w->content_w = maxc * ED_CHW + 8;
    }
    if (w->content_w < 8) {
        w->content_w = 8;
    }
    w->content_h = d->nlines * ED_CHH + 8;
    if (w->content_h < ED_CHH) {
        w->content_h = ED_CHH;
    }
    maxs = w->content_h - ch;
    if (maxs < 0) {
        maxs = 0;
    }
    if (w->scroll_y > maxs) {
        w->scroll_y = maxs;
    }
    if (w->scroll_y < 0) {
        w->scroll_y = 0;
    }
    d->scroll_y = w->scroll_y;
    if (!d->wrap) {
        maxs = w->content_w - cw;
        if (maxs < 0) {
            maxs = 0;
        }
        if (w->scroll_x > maxs) {
            w->scroll_x = maxs;
        }
        if (w->scroll_x < 0) {
            w->scroll_x = 0;
        }
        d->scroll_x = w->scroll_x;
    }
}

void
editor_scroll_to_caret(EditorDoc *d, UiWindow *w)
{
    int col, row, cx, cy, cw, ch, x, y;
    editor_caret_xy(d, &col, &row);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    x = col * ED_CHW;
    y = row * ED_CHH;
    if (d->wrap) {
        d->scroll_x = 0;
    } else {
        if (x < d->scroll_x) {
            d->scroll_x = x;
        }
        if (x + ED_CHW > d->scroll_x + cw) {
            d->scroll_x = x + ED_CHW - cw;
        }
        if (d->scroll_x < 0) {
            d->scroll_x = 0;
        }
    }
    if (y < d->scroll_y) {
        d->scroll_y = y;
    }
    if (y + ED_CHH > d->scroll_y + ch) {
        d->scroll_y = y + ED_CHH - ch;
    }
    if (d->scroll_y < 0) {
        d->scroll_y = 0;
    }
    w->scroll_x = d->scroll_x;
    w->scroll_y = d->scroll_y;
}
