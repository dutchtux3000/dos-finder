#include <stdlib.h>
#include <string.h>
#include "apps/editor/buffer.h"
#include "text/word.h"

void *
editor_buffer_resize(EditorBuffer *b, void *p, unsigned long bytes)
{
    if (b->resize != NULL) {
        return b->resize(p, bytes);
    }
    if (bytes == 0) {
        free(p);
        return NULL;
    }
    return realloc(p, (size_t)bytes);
}

unsigned
editor_buffer_sel_lo(const EditorBuffer *d)
{
    return d->sel_a < d->sel_b ? d->sel_a : d->sel_b;
}

unsigned
editor_buffer_sel_hi(const EditorBuffer *d)
{
    return d->sel_a < d->sel_b ? d->sel_b : d->sel_a;
}

unsigned
editor_buffer_word_next(const EditorBuffer *d, unsigned at)
{
    if (d == NULL || d->buf == NULL) return 0;
    return text_word_next(d->buf, d->len, at > d->len ? d->len : at);
}

unsigned
editor_buffer_word_prev(const EditorBuffer *d, unsigned at)
{
    if (d == NULL || d->buf == NULL) return 0;
    return text_word_prev(d->buf, at > d->len ? d->len : at);
}

static int
row_nl(const EditorBuffer *d, unsigned start, unsigned end)
{
    return end > start && end <= d->len && d->buf[end - 1] == '\n';
}

/* Highest index that can be written, inclusive. */
static int
ensure_lines(EditorBuffer *d, int last_index)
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
    p = (unsigned *)editor_buffer_resize(d, d->lines, sizeof(unsigned) * (unsigned)(cap + 1));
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
visual_end(const EditorBuffer *d, unsigned start)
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
editor_buffer_rebuild_lines(EditorBuffer *d)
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
editor_buffer_grow(EditorBuffer *d, unsigned need)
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
    nb = (char *)editor_buffer_resize(d, d->buf, ncap + 1u);
    if (nb == NULL) {
        return 0;
    }
    d->buf = nb;
    d->cap = ncap;
    return 1;
}

typedef struct {
    unsigned pos;
    unsigned del_n;
    unsigned ins_n;
    int dir;
    char *text;
} EdUndo;

enum {
    HIST_BREAK = 0,
    HIST_TYPE = 1,
    HIST_GAP = 2,
    HIST_BS = 3,
    HIST_DEL = 4
};

static EdUndo *
hist_recs(const EditorBuffer *d)
{
    return (EdUndo *)d->undo_recs;
}

static void
hist_sync_dirty(EditorBuffer *d)
{
    d->dirty = (d->undo_saved != d->undo_pos);
}

static void
hist_abandon(EditorBuffer *d)
{
    editor_buffer_undo_clear(d);
    d->undo_saved = -1;
    d->dirty = 1;
}

static int
hist_dir(int kind)
{
    if (kind == HIST_BS) {
        return -1;
    }
    if (kind == HIST_DEL) {
        return 1;
    }
    return 0;
}

static int
hist_opens(int kind)
{
    return kind == HIST_TYPE || kind == HIST_BS || kind == HIST_DEL;
}

static unsigned
count_newlines(const char *s, unsigned n)
{
    unsigned i, c;

    c = 0;
    if (s == NULL) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (s[i] == '\n') {
            c++;
        }
    }
    return c;
}

static int
insert_kind(const char *s, unsigned n)
{
    unsigned i;

    if (n == 1 && s[0] == '\n') {
        return HIST_BREAK;
    }
    if (n > 0 && n <= 4u) {
        for (i = 0; i < n; i++) {
            if (s[i] != ' ' && s[i] != '\t') {
                break;
            }
        }
        if (i == n) {
            return HIST_GAP;
        }
    }
    if (n == 1) {
        return HIST_TYPE;
    }
    return HIST_BREAK;
}

static int
delete_kind(const EditorBuffer *d, unsigned a, unsigned b)
{
    if (d->sel_a != d->sel_b) {
        return HIST_BREAK;
    }
    if (b - a == 1u && b == d->caret && a + 1u == d->caret) {
        return HIST_BS;
    }
    if (b - a == 1u && a == d->caret && b == d->caret + 1u) {
        return HIST_DEL;
    }
    return HIST_BREAK;
}

static void
drop_oldest(EditorBuffer *d)
{
    EdUndo *recs;
    unsigned bytes;

    if (d->undo_n < 1 || d->undo_recs == NULL) {
        return;
    }
    recs = hist_recs(d);
    bytes = recs[0].del_n + recs[0].ins_n;
    if (d->undo_bytes >= bytes) {
        d->undo_bytes -= bytes;
    } else {
        d->undo_bytes = 0;
    }
    if (recs[0].text != NULL) {
        editor_buffer_resize(d, recs[0].text, 0);
    }
    if (d->undo_n > 1) {
        memmove(recs, recs + 1, (size_t)(d->undo_n - 1) * sizeof(EdUndo));
    }
    d->undo_n--;
    if (d->undo_pos > 0) {
        d->undo_pos--;
    }
    if (d->undo_saved > 0) {
        d->undo_saved--;
    } else if (d->undo_saved == 0) {
        d->undo_saved = -1;
    }
}

static void
drop_redo(EditorBuffer *d)
{
    EdUndo *recs;
    int i;
    unsigned bytes;

    /* The saved step sits in the redo tail this edit discards. */
    if (d->undo_saved > d->undo_pos) {
        d->undo_saved = -1;
    }
    if (d->undo_pos >= d->undo_n || d->undo_recs == NULL) {
        d->undo_n = d->undo_pos;
        return;
    }
    recs = hist_recs(d);
    for (i = d->undo_pos; i < d->undo_n; i++) {
        bytes = recs[i].del_n + recs[i].ins_n;
        if (d->undo_bytes >= bytes) {
            d->undo_bytes -= bytes;
        } else {
            d->undo_bytes = 0;
        }
        if (recs[i].text != NULL) {
            editor_buffer_resize(d, recs[i].text, 0);
        }
        recs[i].text = NULL;
    }
    d->undo_n = d->undo_pos;
}

static void
trim_history(EditorBuffer *d)
{
    while (d->undo_n > ED_UNDO_MAX
           || (d->undo_bytes > ED_UNDO_BYTES && d->undo_n > 1)) {
        drop_oldest(d);
    }
}

static int
can_merge(const EditorBuffer *d, unsigned pos, unsigned del_n, unsigned ins_n,
          int kind)
{
    const EdUndo *r;

    if (!d->undo_open || d->undo_pos <= 0 || d->undo_pos != d->undo_n
        || d->undo_recs == NULL) {
        return 0;
    }
    r = hist_recs(d) + (d->undo_pos - 1);
    if (kind == HIST_TYPE || kind == HIST_GAP) {
        return del_n == 0 && ins_n > 0 && r->dir == 0
            && pos == r->pos + r->ins_n;
    }
    if (kind == HIST_BS) {
        return ins_n == 0 && del_n > 0 && r->dir == -1 && r->ins_n == 0
            && pos + del_n == r->pos;
    }
    if (kind == HIST_DEL) {
        return ins_n == 0 && del_n > 0 && r->dir == 1 && r->ins_n == 0
            && pos == r->pos;
    }
    return 0;
}

/* Takes ownership of owned on success. owned holds deleted bytes,
 * then inserted bytes. */
static int
hist_push(EditorBuffer *d, unsigned pos, char *owned, unsigned del_n,
          unsigned ins_n, int kind)
{
    EdUndo *recs, *r;
    char *nt;
    int ncap;
    unsigned old_n;

    if (can_merge(d, pos, del_n, ins_n, kind)) {
        r = hist_recs(d) + (d->undo_pos - 1);
        old_n = r->del_n + r->ins_n;
        nt = NULL;
        if (kind == HIST_BS) {
            nt = (char *)editor_buffer_resize(d, r->text,
                                              (unsigned long)old_n + del_n);
            if (nt != NULL) {
                memmove(nt + del_n, nt, (size_t)old_n);
                memcpy(nt, owned, (size_t)del_n);
                r->text = nt;
                r->del_n += del_n;
                r->pos = pos;
                d->undo_bytes += del_n;
            }
        } else if (kind == HIST_DEL) {
            nt = (char *)editor_buffer_resize(d, r->text,
                                              (unsigned long)old_n + del_n);
            if (nt != NULL) {
                memcpy(nt + r->del_n, owned, (size_t)del_n);
                r->text = nt;
                r->del_n += del_n;
                d->undo_bytes += del_n;
            }
        } else {
            nt = (char *)editor_buffer_resize(d, r->text,
                                              (unsigned long)old_n + ins_n);
            if (nt != NULL) {
                memcpy(nt + old_n, owned + del_n, (size_t)ins_n);
                r->text = nt;
                r->ins_n += ins_n;
                d->undo_bytes += ins_n;
            }
        }
        if (nt != NULL) {
            editor_buffer_resize(d, owned, 0);
            d->undo_open = hist_opens(kind);
            trim_history(d);
            hist_sync_dirty(d);
            return 1;
        }
    }
    drop_redo(d);
    if (d->undo_n >= ED_UNDO_MAX) {
        drop_oldest(d);
    }
    if (d->undo_n >= d->undo_cap) {
        ncap = d->undo_cap > 0 ? d->undo_cap * 2 : 8;
        if (ncap > ED_UNDO_MAX) {
            ncap = ED_UNDO_MAX;
        }
        if (ncap <= d->undo_n) {
            return 0;
        }
        recs = (EdUndo *)editor_buffer_resize(d, d->undo_recs,
                                              (unsigned long)ncap * sizeof(EdUndo));
        if (recs == NULL) {
            return 0;
        }
        d->undo_recs = recs;
        d->undo_cap = ncap;
    }
    recs = hist_recs(d);
    r = &recs[d->undo_n];
    r->pos = pos;
    r->del_n = del_n;
    r->ins_n = ins_n;
    r->dir = hist_dir(kind);
    r->text = owned;
    d->undo_n++;
    d->undo_pos = d->undo_n;
    d->undo_bytes += del_n + ins_n;
    d->undo_open = hist_opens(kind);
    trim_history(d);
    hist_sync_dirty(d);
    return 1;
}

static int
hist_apply(EditorBuffer *d, const EdUndo *r, int undo)
{
    unsigned at, remove_n, insert_n, tail, new_len;
    const char *insert_s;

    at = r->pos;
    if (undo) {
        remove_n = r->ins_n;
        insert_n = r->del_n;
        insert_s = r->text;
    } else {
        remove_n = r->del_n;
        insert_n = r->ins_n;
        insert_s = (r->text != NULL) ? r->text + r->del_n : NULL;
    }
    if (d->buf == NULL || at > d->len || remove_n > d->len - at) {
        return 0;
    }
    if (insert_n > d->max_cap || d->len - remove_n > d->max_cap - insert_n) {
        return 0;
    }
    new_len = d->len - remove_n + insert_n;
    /* cap counts payload bytes; the allocation also holds the NUL.
     * A loaded file can already sit at max_cap, so grow only when the
     * current payload capacity is short. */
    if (d->cap < new_len && !editor_buffer_grow(d, new_len)) {
        return 0;
    }
    tail = d->len - (at + remove_n);
    if (insert_n != remove_n) {
        memmove(d->buf + at + insert_n, d->buf + at + remove_n, (size_t)tail);
    }
    if (insert_n > 0 && insert_s != NULL) {
        memcpy(d->buf + at, insert_s, (size_t)insert_n);
    }
    d->len = new_len;
    d->buf[d->len] = '\0';
    d->caret_end = 0;
    if (insert_n > 0) {
        d->sel_a = at;
        d->sel_b = at + insert_n;
        d->caret = at + insert_n;
    } else {
        d->caret = at;
        d->sel_a = at;
        d->sel_b = at;
    }
    editor_buffer_rebuild_lines(d);
    return 1;
}

static void
mutate_span(EditorBuffer *d, unsigned a, unsigned b, const char *s, unsigned n)
{
    unsigned tail;

    if (b > a) {
        tail = d->len - b;
        memmove(d->buf + a, d->buf + b, (size_t)tail);
        d->len -= b - a;
        d->caret = a;
    }
    if (n > 0) {
        tail = d->len - d->caret;
        memmove(d->buf + d->caret + n, d->buf + d->caret, (size_t)tail);
        memcpy(d->buf + d->caret, s, (size_t)n);
        d->len += n;
        d->caret += n;
    }
    if (d->buf != NULL) {
        d->buf[d->len] = '\0';
    }
    d->sel_a = d->sel_b = d->caret;
    d->caret_end = 0;
    editor_buffer_rebuild_lines(d);
}

static char *
capture_change(EditorBuffer *d, unsigned a, unsigned del_n, const char *s,
               unsigned ins_n)
{
    char *owned;

    if (del_n + ins_n == 0) {
        return NULL;
    }
    owned = (char *)editor_buffer_resize(d, NULL, (unsigned long)del_n + ins_n);
    if (owned == NULL) {
        return NULL;
    }
    if (del_n > 0) {
        memcpy(owned, d->buf + a, (size_t)del_n);
    }
    if (ins_n > 0) {
        memcpy(owned + del_n, s, (size_t)ins_n);
    }
    return owned;
}

static void
note_change(EditorBuffer *d, unsigned pos, char *owned, unsigned del_n,
            unsigned ins_n, int kind)
{
    if (owned == NULL && del_n + ins_n > 0) {
        hist_abandon(d);
        return;
    }
    if (!hist_push(d, pos, owned, del_n, ins_n, kind)) {
        if (owned != NULL) {
            editor_buffer_resize(d, owned, 0);
        }
        hist_abandon(d);
    }
}

void
editor_buffer_undo_clear(EditorBuffer *d)
{
    EdUndo *recs;
    int i;

    if (d == NULL) {
        return;
    }
    recs = hist_recs(d);
    for (i = 0; i < d->undo_n; i++) {
        if (recs[i].text != NULL) {
            editor_buffer_resize(d, recs[i].text, 0);
        }
    }
    if (d->undo_recs != NULL) {
        editor_buffer_resize(d, d->undo_recs, 0);
    }
    d->undo_recs = NULL;
    d->undo_n = 0;
    d->undo_pos = 0;
    d->undo_cap = 0;
    d->undo_open = 0;
    d->undo_saved = 0;
    d->undo_bytes = 0;
}

void
editor_buffer_undo_break(EditorBuffer *d)
{
    if (d != NULL) {
        d->undo_open = 0;
    }
}

void
editor_buffer_undo_mark_saved(EditorBuffer *d)
{
    if (d == NULL) {
        return;
    }
    d->undo_saved = d->undo_pos;
    d->dirty = 0;
}

int
editor_buffer_can_undo(const EditorBuffer *d)
{
    return d != NULL && d->undo_pos > 0;
}

int
editor_buffer_can_redo(const EditorBuffer *d)
{
    return d != NULL && d->undo_pos < d->undo_n;
}

int
editor_buffer_undo(EditorBuffer *d)
{
    EdUndo *r;

    if (!editor_buffer_can_undo(d)) {
        return 0;
    }
    r = hist_recs(d) + (d->undo_pos - 1);
    if (!hist_apply(d, r, 1)) {
        return 0;
    }
    d->undo_pos--;
    d->undo_open = 0;
    hist_sync_dirty(d);
    return 1;
}

int
editor_buffer_redo(EditorBuffer *d)
{
    EdUndo *r;

    if (!editor_buffer_can_redo(d)) {
        return 0;
    }
    r = hist_recs(d) + d->undo_pos;
    if (!hist_apply(d, r, 0)) {
        return 0;
    }
    d->undo_pos++;
    d->undo_open = 0;
    hist_sync_dirty(d);
    return 1;
}

void
editor_buffer_delete_range(EditorBuffer *d, unsigned a, unsigned b)
{
    char *owned;
    unsigned del_n, pos;
    int kind;

    if (d == NULL || d->buf == NULL) {
        return;
    }
    if (b > d->len) {
        b = d->len;
    }
    if (a >= b) {
        return;
    }
    del_n = b - a;
    pos = a;
    kind = delete_kind(d, a, b);
    owned = capture_change(d, a, del_n, NULL, 0);
    mutate_span(d, a, b, NULL, 0);
    note_change(d, pos, owned, del_n, 0, kind);
}

int
editor_buffer_insert(EditorBuffer *d, const char *s, unsigned n)
{
    unsigned a, b, del_n, pos, del_nl, ins_nl;
    char *owned;
    int kind;

    if (d == NULL || d->readonly || s == NULL || n == 0) {
        return 0;
    }
    a = editor_buffer_sel_lo(d);
    b = editor_buffer_sel_hi(d);
    if (b > d->len) {
        b = d->len;
    }
    if (a > d->len) {
        a = d->len;
    }
    if (a > b) {
        a = b;
    }
    del_n = b - a;
    del_nl = (del_n > 0 && d->buf != NULL) ? count_newlines(d->buf + a, del_n) : 0;
    ins_nl = count_newlines(s, n);
    if (d->nphys - (int)del_nl + (int)ins_nl > ED_MAX_LINES) {
        return 0;
    }
    if (n > d->max_cap || d->len - del_n > d->max_cap - n) {
        return 0;
    }
    if (!editor_buffer_grow(d, d->len - del_n + n + 1u)) {
        return 0;
    }
    pos = (del_n > 0) ? a : d->caret;
    if (pos > d->len) {
        pos = d->len;
    }
    kind = insert_kind(s, n);
    owned = capture_change(d, a, del_n, s, n);
    mutate_span(d, a, b, s, n);
    note_change(d, pos, owned, del_n, n, kind);
    return 1;
}

void
editor_buffer_caret_position(const EditorBuffer *d, int *col, int *row)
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
editor_buffer_index_at(EditorBuffer *d, int col, int row)
{
    unsigned start, end, linelen;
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

static int
find_fold_eq(unsigned char a, unsigned char b, int match_case)
{
    if (!match_case) {
        if (a >= 'A' && a <= 'Z') {
            a = (unsigned char)(a - 'A' + 'a');
        }
        if (b >= 'A' && b <= 'Z') {
            b = (unsigned char)(b - 'A' + 'a');
        }
    }
    return a == b;
}

static int
find_at(const EditorBuffer *b, unsigned at, const char *query, unsigned nq,
        int match_case, int whole_word)
{
    unsigned i;

    if (whole_word) {
        if (at > 0 && text_word_byte((unsigned char)b->buf[at - 1])) {
            return 0;
        }
        if (at + nq < b->len
            && text_word_byte((unsigned char)b->buf[at + nq])) {
            return 0;
        }
    }
    for (i = 0; i < nq; i++) {
        if (!find_fold_eq((unsigned char)b->buf[at + i],
                          (unsigned char)query[i], match_case)) {
            return 0;
        }
    }
    return 1;
}

static int
find_forward_range(const EditorBuffer *b, const char *query, unsigned nq,
                   unsigned lo, unsigned hi, int match_case, int whole_word,
                   unsigned *out_at)
{
    unsigned i;

    if (lo > hi) {
        return 0;
    }
    for (i = lo; i <= hi; i++) {
        if (find_at(b, i, query, nq, match_case, whole_word)) {
            *out_at = i;
            return 1;
        }
    }
    return 0;
}

static int
find_backward_range(const EditorBuffer *b, const char *query, unsigned nq,
                    unsigned lo, unsigned hi, int match_case, int whole_word,
                    unsigned *out_at)
{
    unsigned i;

    if (lo > hi) {
        return 0;
    }
    i = hi;
    for (;;) {
        if (find_at(b, i, query, nq, match_case, whole_word)) {
            *out_at = i;
            return 1;
        }
        if (i == lo) {
            break;
        }
        i--;
    }
    return 0;
}

int
editor_buffer_find(const EditorBuffer *b, const char *query,
                   unsigned origin, int forward, int match_case,
                   int whole_word, unsigned *out_at, unsigned *out_n)
{
    unsigned nq, last, at;

    if (b == NULL || b->buf == NULL || query == NULL || query[0] == '\0') {
        return 0;
    }
    nq = (unsigned)strlen(query);
    if (nq == 0 || nq > b->len) {
        return 0;
    }
    last = b->len - nq;
    if (origin > b->len) {
        origin = b->len;
    }
    at = 0;
    if (forward) {
        if (origin <= last
            && find_forward_range(b, query, nq, origin, last,
                                  match_case, whole_word, &at)) {
            goto hit;
        }
        if (origin > 0) {
            unsigned hi;
            hi = origin - 1;
            if (hi > last) {
                hi = last;
            }
            if (find_forward_range(b, query, nq, 0, hi,
                                   match_case, whole_word, &at)) {
                goto hit;
            }
        }
        return 0;
    }
    if (origin > 0) {
        unsigned hi;
        hi = origin - 1;
        if (hi > last) {
            hi = last;
        }
        if (find_backward_range(b, query, nq, 0, hi,
                                match_case, whole_word, &at)) {
            goto hit;
        }
    }
    if (origin <= last
        && find_backward_range(b, query, nq, origin, last,
                               match_case, whole_word, &at)) {
        goto hit;
    }
    return 0;
hit:
    if (out_at != NULL) {
        *out_at = at;
    }
    if (out_n != NULL) {
        *out_n = nq;
    }
    return 1;
}

int
editor_buffer_find_next(const EditorBuffer *b, const char *query,
                        unsigned origin, int match_case, int whole_word,
                        unsigned *out_at, unsigned *out_n)
{
    unsigned nq, last, at;

    if (b == NULL || b->buf == NULL || query == NULL || query[0] == '\0') {
        return 0;
    }
    nq = (unsigned)strlen(query);
    if (nq == 0 || nq > b->len) {
        return 0;
    }
    last = b->len - nq;
    if (origin > last) {
        return 0;
    }
    if (!find_forward_range(b, query, nq, origin, last,
                            match_case, whole_word, &at)) {
        return 0;
    }
    if (out_at != NULL) {
        *out_at = at;
    }
    if (out_n != NULL) {
        *out_n = nq;
    }
    return 1;
}

int
editor_buffer_match_at(const EditorBuffer *b, unsigned at, unsigned n,
                       const char *query, int match_case, int whole_word)
{
    unsigned nq;

    if (b == NULL || b->buf == NULL || query == NULL || query[0] == '\0') {
        return 0;
    }
    nq = (unsigned)strlen(query);
    if (n != nq || nq > b->len || at > b->len - nq) {
        return 0;
    }
    return find_at(b, at, query, nq, match_case, whole_word);
}

int
editor_buffer_replace_span(EditorBuffer *b, unsigned a, unsigned end,
                           const char *s, unsigned n)
{
    unsigned del_n, del_nl, ins_nl;
    char *owned;

    if (b == NULL || b->buf == NULL || b->readonly) {
        return 0;
    }
    if (s == NULL) {
        if (n != 0) {
            return 0;
        }
        s = "";
    }
    if (a > b->len || end > b->len || a > end) {
        return 0;
    }
    del_n = end - a;
    if (del_n == n && (n == 0 || memcmp(b->buf + a, s, (size_t)n) == 0)) {
        editor_buffer_undo_break(b);
        b->caret = end;
        b->sel_a = end;
        b->sel_b = end;
        b->caret_end = 0;
        return 2;
    }
    del_nl = count_newlines(b->buf + a, del_n);
    ins_nl = count_newlines(s, n);
    if (b->nphys - (int)del_nl + (int)ins_nl > ED_MAX_LINES) {
        return 0;
    }
    if (n > b->max_cap || b->len - del_n > b->max_cap - n) {
        return 0;
    }
    if (!editor_buffer_grow(b, b->len - del_n + n + 1u)) {
        return 0;
    }
    editor_buffer_undo_break(b);
    owned = capture_change(b, a, del_n, s, n);
    mutate_span(b, a, end, s, n);
    note_change(b, a, owned, del_n, n, HIST_BREAK);
    return 1;
}

int
editor_buffer_replace_all(EditorBuffer *b, const char *query,
                          const char *repl, int match_case, int whole_word)
{
    unsigned nq, nrepl, origin, last, at, guard, old_len, next_origin;
    int count, rc;

    if (b == NULL) {
        return -1;
    }
    if (b->buf == NULL || query == NULL || query[0] == '\0') {
        return 0;
    }
    if (b->readonly) {
        return -1;
    }
    if (repl == NULL) {
        repl = "";
    }
    nq = (unsigned)strlen(query);
    nrepl = (unsigned)strlen(repl);
    if (nq == 0 || nq > b->len) {
        return 0;
    }
    count = 0;
    origin = 0;
    guard = b->len + 1u;
    while (guard > 0) {
        guard--;
        if (origin > b->len || nq > b->len - origin) {
            break;
        }
        last = b->len - nq;
        if (!find_forward_range(b, query, nq, origin, last,
                                match_case, whole_word, &at)) {
            break;
        }
        old_len = b->len;
        if (nrepl == nq && memcmp(b->buf + at, repl, (size_t)nq) == 0) {
            rc = 2;
        } else {
            rc = editor_buffer_replace_span(b, at, at + nq, repl, nrepl);
            if (rc == 0) {
                return -1;
            }
            if (rc == 1) {
                count++;
            }
        }
        next_origin = at + (rc == 2 ? nq : nrepl);
        if (next_origin < origin
            || (next_origin == origin && b->len >= old_len)) {
            break;
        }
        origin = next_origin;
    }
    return count;
}
