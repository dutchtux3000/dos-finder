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

void
editor_rebuild_lines(EditorDoc *d)
{
    unsigned i;
    int n;
    if (d->lines == NULL) {
        d->lines = (unsigned *)malloc(sizeof(unsigned) * (ED_MAX_LINES + 1));
        if (d->lines == NULL) {
            d->nlines = 0;
            return;
        }
    }
    n = 0;
    d->lines[0] = 0;
    for (i = 0; i < d->len; i++) {
        if (d->buf[i] == '\n') {
            n++;
            if (n >= ED_MAX_LINES) {
                n = ED_MAX_LINES - 1;
                break;
            }
            d->lines[n] = i + 1;
        }
    }
    if (n < ED_MAX_LINES) {
        n++;
    }
    d->nlines = n;
    d->lines[d->nlines] = d->len;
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
    if (d->nlines + (int)nl > ED_MAX_LINES) {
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
    if (d->nlines < 1) {
        return;
    }
    for (r = 0; r < d->nlines; r++) {
        start = d->lines[r];
        end = (r + 1 < d->nlines) ? d->lines[r + 1] : d->len;
        if (d->caret >= start && d->caret <= end) {
            if (end > start && end <= d->len && d->buf[end - 1] == '\n'
                && d->caret == end) {
                if (r + 1 < d->nlines) {
                    continue;
                }
            }
            *row = r;
            *col = (int)(d->caret - start);
            if (end > start && d->buf[end - 1] == '\n' && d->caret == end) {
                *col = (int)(end - start - 1);
            }
            return;
        }
    }
    *row = d->nlines - 1;
    start = d->lines[*row];
    *col = (int)(d->len - start);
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
    if (d->nlines < 1) {
        return 0;
    }
    if (row >= d->nlines) {
        row = d->nlines - 1;
    }
    start = d->lines[row];
    end = (row + 1 < d->nlines) ? d->lines[row + 1] : d->len;
    linelen = end - start;
    if (linelen > 0 && end <= d->len && d->buf[end - 1] == '\n') {
        linelen--;
    }
    if ((unsigned)col > linelen) {
        col = (int)linelen;
    }
    return start + (unsigned)col;
}

void
editor_update_content_size(EditorDoc *d, UiWindow *w)
{
    int r, maxc, linelen;
    unsigned start, end;
    maxc = 1;
    for (r = 0; r < d->nlines; r++) {
        start = d->lines[r];
        end = (r + 1 < d->nlines) ? d->lines[r + 1] : d->len;
        linelen = (int)(end - start);
        if (linelen > 0 && end <= d->len && d->buf[end - 1] == '\n') {
            linelen--;
        }
        if (linelen > maxc) {
            maxc = linelen;
        }
    }
    w->content_w = maxc * ED_CHW + 8;
    w->content_h = d->nlines * ED_CHH + 8;
    if (w->content_w < 8) {
        w->content_w = 8;
    }
    if (w->content_h < ED_CHH) {
        w->content_h = ED_CHH;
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
    if (x < d->scroll_x) {
        d->scroll_x = x;
    }
    if (x + ED_CHW > d->scroll_x + cw) {
        d->scroll_x = x + ED_CHW - cw;
    }
    if (y < d->scroll_y) {
        d->scroll_y = y;
    }
    if (y + ED_CHH > d->scroll_y + ch) {
        d->scroll_y = y + ED_CHH - ch;
    }
    if (d->scroll_x < 0) {
        d->scroll_x = 0;
    }
    if (d->scroll_y < 0) {
        d->scroll_y = 0;
    }
    w->scroll_x = d->scroll_x;
    w->scroll_y = d->scroll_y;
}
