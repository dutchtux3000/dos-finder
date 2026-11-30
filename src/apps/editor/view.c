#include "apps/editor/view.h"

void
editor_text_rect(const UiWindow *w, int *cx, int *cy, int *cw, int *ch)
{
    ui_window_scroll_rect(w, cx, cy, cw, ch);
}

static int
row_nl(const EditorDoc *d, unsigned start, unsigned end)
{
    return end > start && end <= d->text.len && d->text.buf[end - 1] == '\n';
}

unsigned
editor_index_from_xy(EditorDoc *d, UiWindow *w, int mx, int my)
{
    int cx, cy, cw, ch, col, row;

    editor_text_rect(w, &cx, &cy, &cw, &ch);
    col = (mx - cx + d->scroll_x) / ED_CHW;
    row = (my - cy + d->scroll_y) / ED_CHH;
    return editor_buffer_index_at(&d->text, col, row);
}

void
editor_update_content_size(EditorDoc *d, UiWindow *w)
{
    int r, maxc, linelen, cols, cx, cy, cw, ch, maxs;
    unsigned start, end;

    editor_text_rect(w, &cx, &cy, &cw, &ch);
    cols = 0;
    if (d->text.wrap) {
        cols = (cw - 1) / ED_CHW;
        if (cols < 1) {
            cols = 1;
        }
    }
    if (cols != d->text.wrap_cols) {
        d->text.wrap_cols = cols;
        editor_buffer_rebuild_lines(&d->text);
    }
    if (d->text.wrap) {
        w->content_w = d->text.wrap_cols * ED_CHW;
        if (w->content_w < 8) {
            w->content_w = 8;
        }
        d->scroll_x = 0;
        w->scroll_x = 0;
    } else {
        maxc = 1;
        for (r = 0; r < d->text.nlines; r++) {
            start = d->text.lines[r];
            end = (r + 1 < d->text.nlines) ? d->text.lines[r + 1] : d->text.len;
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
    w->content_h = d->text.nlines * ED_CHH + 8;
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
    if (!d->text.wrap) {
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
    editor_buffer_caret_position(&d->text, &col, &row);
    editor_text_rect(w, &cx, &cy, &cw, &ch);
    x = col * ED_CHW;
    y = row * ED_CHH;
    if (d->text.wrap) {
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
