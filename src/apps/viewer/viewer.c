#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "apps/viewer/viewer.h"
#include "host/app_module.h"
#include "internal.h"
#include "apps/help/topics.h"
#include "fileui/fileui.h"
#include "fs/text_probe.h"
#include "host/app_alloc.h"
#include "host/document.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"
#include "shell/app.h"
#include "shell/connections.h"

APP_ALLOC_DEFINE_OWNER()

enum {
    CELL = 8,
    LINE = 16,
    PAD = 4,
    HEADER_PAD = 8,
    HEADER_GAP = 4,
    HEADER_GROUP = 8,
    CONTROL_H = 12,
    LABEL_Y = (CONTROL_H - 8) / 2,
    HEX_FIRST = 10,
    HEX_MIDDLE = HEX_FIRST + 8 * 3,
    HEX_SECOND = HEX_MIDDLE + 2,
    HEX_LAST = HEX_SECOND + 8 * 3,
    HEX_ASCII = HEX_LAST + 2,
    TEXT_ROW_LIMIT = 65536,
    THUMB_RANGE = 1000000
};

static int
hex_column(int index)
{
    return index < 8 ? HEX_FIRST + 3 * index : HEX_SECOND + 3 * (index - 8);
}

static long
lower(long a, long b)
{
    return a < b ? a : b;
}

static long
upper(long a, long b)
{
    return a > b ? a : b;
}

static int
parent_folder(const char *path, char *folder)
{
    if (fs_parent(path, folder, FS_PATH_N) != 0) return EINVAL;
    if (path[0] == '@' && folder[strlen(folder) - 1] == ':') {
        strcat(folder, "/");
    }
    return 0;
}

static int
load_file(Viewer *v, const char *path, unsigned long remote_size, uint32_t doc)
{
    unsigned long started = plat_msec(), size = 0;
    uint32_t reader = 0;
    int err = 0, first = 0;
    const char *message;

    if (!path || !*path || strlen(path) >= sizeof(v->path)) {
        ui_error("Invalid file path.");
        return FINDER_FALSE;
    }
    plat_log("Viewer open %s", path);
    if (doc) {
        if (finder_document_retain(doc) != 0) return FINDER_FALSE;
    } else if (path[0] == '@') {
        err = app_connection_document_path(path, remote_size, &doc);
    } else {
        doc = finder_document_open(path);
        if (!doc) {
            err = ENOMEM;
        }
    }
    if (doc) {
        reader = finder_document_open_read(doc);
        if (!reader) {
            err = finder_document_error(doc);
            if (!err) {
                err = EIO;
            }
        } else if (finder_document_file_size(doc, &size) != 0) {
            err = EIO;
        } else if (size > LONG_MAX || size > 0xffffffffUL) {
            err = EFBIG;
        } else {
            /* Reuse the first block for display. If the read fails the old
             * reader stays open and can refill its cache on the next paint. */
            v->base = -1;
            first = lower((long)size, sizeof(v->cache));
            errno = 0;
            if (finder_document_read(reader, v->cache, first) != first) {
                err = errno ? errno : EIO;
            }
        }
        finder_document_release(doc);
    }
    message = path[0] == '@' ? ftp_error(err) : fs_err_text(err);
    plat_log_step(started, "Viewer open %s: %d (%s)", path, err, message);
    if (err) {
        if (reader) {
            finder_document_close(reader);
        }
        if (err != FS_ERR_CANCEL) {
            ui_error(message);
        }
        return FINDER_FALSE;
    }
    if (v->reader) {
        finder_document_close(v->reader);
    }
    v->reader = reader;
    v->file = finder_document_reader_file(reader);
    v->size = (long)size;
    v->base = 0;
    v->mode = fs_sample_is_text(v->cache, first) ? CMD_VIEWER_TEXT : CMD_VIEWER_BINARY;
    v->line_begin = v->line_until = 0;
    v->top = v->end = v->anchor = v->caret = 0;
    v->error = 0;
    v->dirty = FINDER_TRUE;
    strcpy(v->path, path);
    return FINDER_TRUE;
}

/* A single aligned block serves painting, line navigation and both search
 * directions. Never keep pointers into it across another read. */
static int
byte_at(Viewer *v, long pos)
{
    long base;
    size_t n;
    unsigned long started;

    if (pos < 0 || pos >= v->size || v->error) return -1;
    base = pos - pos % (long)sizeof(v->cache);
    if (base != v->base) {
        started = plat_msec();
        n = lower(v->size - base, sizeof(v->cache));
        errno = 0;
        if (fseek(v->file, base, SEEK_SET) || fread(v->cache, 1, n, v->file) != n) {
            v->error = errno ? errno : EIO;
            plat_log_step(started, "Viewer read %s at %ld: %d (%s)", v->path, base,
                          v->error, fs_err_text(v->error));
            return -1;
        }
        v->base = base;
    }
    return v->cache[pos - base];
}

static int
newline(int c)
{
    return c == '\r' || c == '\n';
}

static int
stride(const Viewer *v)
{
    return v->mode == CMD_VIEWER_BINARY ? 80 : 16;
}

static long
next_row(Viewer *v, long p)
{
    int c;
    long limit;

    if (v->mode != CMD_VIEWER_TEXT) return p + lower(stride(v), v->size - p);
    limit = p + lower(v->wrap ? v->cols : TEXT_ROW_LIMIT, v->size - p);
    while (p < limit && (c = byte_at(v, p)) >= 0 && !newline(c)) {
        p++;
    }
    c = byte_at(v, p);
    if (newline(c)) {
        p++;
        if (c == '\r' && byte_at(v, p) == '\n') {
            p++;
        }
    }
    return p;
}

/* Locate the line containing a byte, including either half of CRLF.
 * A terminator exactly on the wrap boundary belongs to the prior row. */
static long
row_start(Viewer *v, long p)
{
    long start;
    int c, columns;

    if (!v->size) return 0;
    p = lower(p, v->size - 1);
    if (v->mode != CMD_VIEWER_TEXT) return p - p % stride(v);
    c = byte_at(v, p);
    if (c == '\n' && byte_at(v, p - 1) == '\r') {
        p--;
    }
    start = p;
    /* Reuse the known prefix of a long line while scrolling it. */
    while (start && !v->error) {
        if (start >= v->line_begin && start <= v->line_until) {
            start = v->line_begin;
            break;
        }
        if (newline(byte_at(v, start - 1))) break;
        start--;
    }
    if (start != v->line_begin || p > v->line_until) {
        v->line_begin = start;
        v->line_until = p;
    }
    if (p == start) return start;
    if (newline(c)) {
        p--;
    }
    columns = v->wrap ? v->cols : TEXT_ROW_LIMIT;
    return p - (p - start) % columns;
}

static void
measure(UiWindow *w)
{
    Viewer *v = w->model;
    int x, y, width, height, cols, rows, i, range;
    long p, widest = 0, span;
    long long pixels;

    ui_window_scroll_rect(w, &x, &y, &width, &height);
    cols = upper(1, (width - 2 * PAD) / CELL);
    rows = lower(128, upper(1, height / LINE));
    if (!v->dirty && w->h == v->height && w->w == v->width) {
        if (w->scroll_y == v->thumb) return;
        range = w->content_h - height;
        if (range > 0) {
            v->top =
                (long)((long long)(v->size - (v->end - v->top)) * w->scroll_y / range);
            if (w->scroll_y == range) {
                v->top = v->size;
            }
        }
    }
    v->height = w->h;
    v->width = w->w;
    v->cols = cols;
    v->rows = rows;
    v->top = row_start(v, v->top);
    p = v->top;
    for (i = 0; i < rows && p < v->size && !v->error; i++) {
        v->starts[i] = p;
        p = next_row(v, p);
    }
    /* Fill the final page from above, also after growing the window. */
    while (i < rows && v->top > 0 && !v->error) {
        memmove(v->starts + 1, v->starts, i * sizeof(long));
        v->top = row_start(v, v->top - 1);
        v->starts[0] = v->top;
        i++;
    }
    v->end = p;
    while (i <= rows) {
        v->starts[i++] = p;
    }
    for (i = 0; i < rows; i++) {
        widest = upper(widest, v->starts[i + 1] - v->starts[i]);
    }
    if (v->mode != CMD_VIEWER_TEXT) {
        widest = v->mode == CMD_VIEWER_HEX ? HEX_ASCII + 16 : lower(80, v->size);
    } else if (v->wrap) {
        widest = cols;
    }
    w->content_w = (int)widest * CELL + 2 * PAD;
    w->scroll_x = lower(w->scroll_x, upper(0, w->content_w - width));
    span = upper(1, p - v->top);
    pixels = (long long)height * (v->size - span) / span;
    if (pixels > THUMB_RANGE) {
        pixels = THUMB_RANGE;
    }
    range = v->size <= span ? 0 : (int)upper(1, pixels);
    w->content_h = height + range;
    v->thumb = range ? (int)((long long)v->top * range / (v->size - span)) : 0;
    w->scroll_y = v->thumb;
    v->percent = v->size ? (int)((long long)p * 100 / v->size) : 100;
    v->dirty = FINDER_FALSE;
}

static void
jump(UiWindow *w, long pos, int reveal)
{
    Viewer *v = w->model;
    long start, col;
    int x, y, width, height;

    measure(w);
    start = row_start(v, pos);
    v->top = start;
    v->dirty = FINDER_TRUE;
    w->scroll_x = 0;
    measure(w);
    if (reveal && pos < v->size) {
        col = pos - start;
        if (v->mode == CMD_VIEWER_HEX) {
            col = hex_column((int)col) + 1;
        }
        if (col >= v->cols) {
            ui_window_scroll_rect(w, &x, &y, &width, &height);
            w->scroll_x =
                lower((col - v->cols / 2) * CELL, upper(0, w->content_w - width));
        }
    }
    ui_invalidate_window(w);
}

static int
step_rows(UiWindow *w, int delta, int page)
{
    Viewer *v = w->model;
    long before;

    measure(w);
    before = v->top;
    if (page) {
        delta *= upper(1, v->rows - 1);
    }
    if (delta > 0 && v->end < v->size) {
        v->top = v->starts[lower(delta, v->rows)];
    }
    while (delta < 0 && v->top && !v->error) {
        v->top = row_start(v, v->top - 1);
        delta++;
    }
    if (v->top != before) {
        v->dirty = FINDER_TRUE;
        measure(w);
        ui_invalidate_window(w);
    }
    return before != v->top;
}

static int
wheel(UiWindow *w, int x, int y, int dx, int dy)
{
    int cx, cy, cw, ch;

    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    if (y >= cy && x >= cx) {
        if (dy) {
            step_rows(w, dy * 3, FINDER_FALSE);
        }
        if (dx) {
            w->scroll_x =
                plat_clamp_int(w->scroll_x + dx * 48, 0, upper(0, w->content_w - cw));
            ui_invalidate_window(w);
        }
    }
    return FINDER_TRUE;
}

/* Search candidate starts in [first, limit), in either direction. A
 * reversed pattern lets Previous stop at the nearest match, too. */
static long
scan(Viewer *v, long first, long limit, int dir)
{
    int failure[UI_FIELD_N], i, matched = 0, c, n = strlen(v->query);
    unsigned char pattern[UI_FIELD_N];
    long pos, stop;

    if (first >= limit) return -1;
    for (i = 0; i < n; i++) {
        pattern[i] = v->query[dir > 0 ? i : n - 1 - i];
    }
    failure[0] = 0;
    for (i = 1; i < n; i++) {
        while (matched && pattern[i] != pattern[matched]) {
            matched = failure[matched - 1];
        }
        if (pattern[i] == pattern[matched]) {
            matched++;
        }
        failure[i] = matched;
    }
    matched = 0;
    pos = dir > 0 ? first : limit - 1 + (n - 1);
    stop = dir > 0 ? limit + (n - 1) : first - 1;
    for (; pos != stop; pos += dir) {
        c = byte_at(v, pos);
        if (c < 0) break;
        while (matched && c != pattern[matched]) {
            matched = failure[matched - 1];
        }
        if (c == pattern[matched]) {
            matched++;
        }
        if (matched == n) return dir > 0 ? pos - (n - 1) : pos;
    }
    return -1;
}

static void
find_match(UiWindow *w, int dir)
{
    Viewer *v = w->model;
    int n = strlen(v->query);
    long start, limit, hit;
    unsigned long started;

    if (!n) {
        plat_beep();
        return;
    }
    started = plat_msec();
    ui_cursor_begin_io(v->size);
    limit = upper(0, v->size - n + 1);
    start = dir > 0 ? v->top : v->end;
    if (v->anchor != v->caret) {
        start = lower(v->anchor, v->caret) + (dir > 0);
    }
    start = lower(start, limit);
    hit = dir > 0 ? scan(v, start, limit, dir) : scan(v, 0, start, dir);
    if (hit < 0 && !v->error) {
        hit = dir > 0 ? scan(v, 0, start, dir) : scan(v, start, limit, dir);
    }
    ui_cursor_end_io();
    plat_log_step(started, "Viewer find %s dir=%d found=%d error=%d (%s)", v->path, dir,
                  hit >= 0, v->error, fs_err_text(v->error));
    if (hit < 0) {
        ui_alert(v->error ? fs_err_text(v->error) : "Text not found.");
        return;
    }
    v->anchor = hit;
    v->caret = hit + n;
    jump(w, hit, FINDER_TRUE);
}

static void
copy_selection(Viewer *v)
{
    long lo = lower(v->anchor, v->caret);
    long n = upper(v->anchor, v->caret) - lo;
    char *text;
    int i, c;

    if (!n) return;
    if (n > 32000) {
        ui_alert("Select at most 32000 bytes to copy.");
        return;
    }
    text = malloc(n);
    if (!text) {
        ui_error(fs_err_text(ENOMEM));
        return;
    }
    for (i = 0; i < n; i++) {
        c = byte_at(v, lo + i);
        text[i] = (c < 32 && !newline(c) && c != '\t') || c == 127 ? '.' : c;
    }
    if (v->error || plat_clip_put(text, (int)n) != n) {
        ui_error("Cannot copy the selection.");
    }
    free(text);
}

static int
neighbor(Viewer *v, char *out, int dir, unsigned long *size)
{
    FolderListing list = {0};
    char folder[FS_PATH_N], name[FS_NAME_N];
    unsigned long started = plat_msec();
    int err, i, found = FINDER_FALSE;
    const char *message;

    fs_basename(v->path, name, sizeof(name));
    err = parent_folder(v->path, folder);
    if (!err) {
        plat_log("Viewer list %s", folder);
        err = fs_listing_read(&list, folder);
    }
    if (!err || err == FS_ERR_TOOMANY) {
        for (i = 0; i < list.n; i++) {
            if (v->path[0] == '@' ? !strcmp(list.ents[i].label, name)
                                  : !strcasecmp(list.ents[i].label, name)) {
                break;
            }
        }
        if (i < list.n) {
            for (i += dir; i >= 0 && i < list.n; i += dir) {
                if (list.ents[i].attr & (FS_ATTR_DIR | FS_ATTR_TRACK)) continue;
                err = fs_join(out, FS_PATH_N, folder, list.ents[i].label);
                if (err) {
                    err = ENAMETOOLONG;
                }
                *size = list.ents[i].size;
                found = err == 0;
                break;
            }
        }
    }
    fs_listing_clear(&list);
    message = v->path[0] == '@' ? ftp_error(err) : fs_err_text(err);
    plat_log_step(started, "Viewer neighbor %s dir=%d found=%d error=%d (%s)", v->path,
                  dir, found, err, message);
    if (err) {
        if (err != FS_ERR_CANCEL) {
            ui_error(message);
        }
    } else if (!found) {
        plat_beep();
    }
    return found;
}

static void
set_focus(Viewer *v, int focus)
{
    v->focus = focus;
    v->field.focused = focus == QUERY;
}

static void
set_title(UiWindow *w)
{
    static const char prefix[] = "Viewer - ";
    Viewer *v = w->model;
    char name[FS_NAME_N];
    const int space = sizeof(w->title) - (sizeof(prefix) - 1);

    fs_basename(v->path, name, sizeof(name));
    strcpy(w->title, prefix);
    fs_fit_path(w->title + sizeof(prefix) - 1, space, name, space - 1);
}

static void
go_to(UiWindow *w)
{
    Viewer *v = w->model;
    char def[8], value[UI_FIELD_N];
    long pct;

    snprintf(def, sizeof(def), "%d", v->percent);
    if (!ui_prompt("Percentage (0-100)", "Go", def, value, sizeof(value))) return;
    pct = strtol(value, NULL, 10);
    if (!*value || value[strspn(value, "0123456789")] || pct > 100) {
        ui_alert("Enter a number from 0 to 100.");
        return;
    }
    jump(w, (long)((long long)v->size * pct / 100), FINDER_TRUE);
}

static void
show_file_info(const Viewer *v)
{
    char folder[FS_PATH_N], name[FS_NAME_N];
    FolderRecord entry = {0};

    if (v->path[0] != '@') {
        app_info_show(v->path);
        return;
    }
    /* Describe the remote source, even if its connection has closed. */
    if (parent_folder(v->path, folder) || fs_basename(v->path, name, sizeof(name))) {
        ui_error("The item could not be found.");
        return;
    }
    entry.label = name;
    entry.size = (unsigned long)v->size;
    app_info_show_remote(folder, &entry);
}

void
viewer_window_action(UiWindow *w, int cmd)
{
    Viewer *v = w->model;
    char path[FS_PATH_N];
    int ok;
    unsigned long size = 0;

    measure(w);
    switch (cmd) {
    case CMD_GET_INFO:
        show_file_info(v);
        return;
    case CMD_OPEN:
    case CMD_VIEWER_NEXT:
    case CMD_VIEWER_PREV:
        ok = cmd == CMD_OPEN
                 ? fileui_pick_file(path, sizeof(path))
                 : neighbor(v, path, cmd == CMD_VIEWER_NEXT ? 1 : -1, &size);
        if (ok && load_file(v, path, size, 0)) {
            set_title(w);
            w->scroll_x = 0;
            set_focus(v, BODY);
        }
        break;
    case CMD_VIEWER_GOTO:
        go_to(w);
        break;
    case CMD_COPY:
        copy_selection(v);
        break;
    case CMD_SELECT_ALL:
        v->anchor = 0;
        v->caret = v->size;
        break;
    case CMD_FIND:
        v->searching = !v->searching;
        set_focus(v, v->searching ? QUERY : BODY);
        break;
    case CMD_VIEWER_WRAP:
        if (v->mode != CMD_VIEWER_TEXT) return;
        v->wrap = !v->wrap;
        v->dirty = FINDER_TRUE;
        w->scroll_x = 0;
        break;
    case CMD_VIEWER_TEXT:
    case CMD_VIEWER_BINARY:
    case CMD_VIEWER_HEX:
        v->mode = cmd;
        v->dirty = FINDER_TRUE;
        w->scroll_x = 0;
        break;
    }
    measure(w);
    ui_invalidate_window(w);
}

typedef struct {
    int x, y, width;
} Button;

static void
layout(UiWindow *w, Button *b)
{
    int x, y, width, height, right, field;

    ui_window_content_rect(w, &x, &y, &width, &height);
    /* Match the editor's Search row, including its seven-cell label column.
     * Keep the percentage wide enough for 100% as the page changes. */
    y += 3;
    field = w->x + HEADER_PAD + 7 * 6 + HEADER_GAP;
    right = w->x + w->w - HEADER_PAD;
    b[PERCENT] = (Button){right - 36, y, 36};
    right = b[PERCENT].x - HEADER_GROUP;
    b[FIND_NEXT] = (Button){right - 36, y, 36};
    right = b[FIND_NEXT].x - HEADER_GAP;
    b[FIND_PREV] = (Button){right - 60, y, 60};
    b[QUERY] = (Button){field, y, b[FIND_PREV].x - HEADER_GAP - field};
}

static int
hit_button(UiWindow *w, int x, int y)
{
    Viewer *v = w->model;
    Button b[PERCENT + 1];
    int i;

    layout(w, b);
    for (i = v->searching ? QUERY : PERCENT; i <= PERCENT; i++) {
        if (ui_in_rect(x, y, b[i].x, b[i].y, b[i].width, CONTROL_H)) return i;
    }
    return BODY;
}

static void
draw_header(UiWindow *w)
{
    Viewer *v = w->model;
    Button b[PERCENT + 1];
    char percent[8];
    const char *labels[] = {"", "", "Previous", "Next", percent};
    int i, active = viewer_front_window() == w;
    const char *mode = v->mode == CMD_VIEWER_TEXT  ? "Text"
                       : v->mode == CMD_VIEWER_HEX ? "Hex"
                                                   : "Binary";

    measure(w);
    layout(w, b);
    snprintf(percent, sizeof(percent), "%d%%", v->percent);
    if (!v->searching) {
        ui_text_face(UI_FONT_PC6X8, b[PERCENT].x - HEADER_GROUP - 6 * (int)strlen(mode),
                     b[PERCENT].y + LABEL_Y, mode, ui_color_black(), ui_color_white());
    }
    for (i = v->searching ? QUERY : PERCENT; i <= PERCENT; i++) {
        if (i == QUERY) {
            ui_text_face(UI_FONT_PC6X8, b[i].x - HEADER_GAP - 6 * 6, b[i].y + LABEL_Y,
                         "Search", ui_color_black(), ui_color_white());
            v->field.focused = active && v->focus == QUERY;
            ui_field_draw(b[i].x, b[i].y, b[i].width, CONTROL_H, v->query, &v->field);
            v->field.focused = v->focus == QUERY;
            continue;
        }
        ui_draw_button_face(b[i].x, b[i].y, b[i].width, CONTROL_H, labels[i],
                            v->pressed == i && v->inside, FINDER_FALSE, UI_FONT_PC6X8);
        if (active && v->focus == i) {
            ui_draw_focus_outline(b[i].x, b[i].y, b[i].width, CONTROL_H, 2);
        }
    }
}

static void
draw_content(UiWindow *w)
{
    static const char digits[] = "0123456789ABCDEF";
    Viewer *v = w->model;
    int x, y, width, height, row, i, c, selected, hex, left, count, px;
    long pos, lo, hi;
    char address[16], pair[3], ch[2];
    UiColor black, white, fg, bg;

    measure(w);
    ui_window_scroll_rect(w, &x, &y, &width, &height);
    black = ui_color_black();
    white = ui_color_white();
    if (v->error) {
        ui_text(x + PAD, y + 1, "Read failed. Reopen the file.", black, white);
        return;
    }
    lo = lower(v->anchor, v->caret);
    hi = upper(v->anchor, v->caret);
    hex = v->mode == CMD_VIEWER_HEX;
    left = hex ? 0 : w->scroll_x / CELL;
    x += PAD - w->scroll_x;
    for (row = 0; row < v->rows; row++, y += LINE) {
        pos = v->starts[row];
        if (pos >= v->size) break;
        if (hex) {
            snprintf(address, sizeof(address), "%08lX:", (unsigned long)pos);
            ui_text(x, y + 1, address, black, white);
            ui_text(x + HEX_MIDDLE * CELL, y + 1, "|", black, white);
            ui_text(x + HEX_LAST * CELL, y + 1, "|", black, white);
        }
        count = lower(v->starts[row + 1] - pos, left + v->cols + 2);
        for (i = left; i < count; i++) {
            c = byte_at(v, pos + i);
            if (c < 0 || (v->mode == CMD_VIEWER_TEXT && newline(c))) break;
            selected = pos + i >= lo && pos + i < hi;
            fg = selected ? white : black;
            bg = selected ? black : white;
            if (hex) {
                pair[0] = digits[c >> 4];
                pair[1] = digits[c & 15];
                pair[2] = 0;
                ui_text(x + hex_column(i) * CELL, y + 1, pair, fg, bg);
            }
            px = x + (i + (hex ? HEX_ASCII : 0)) * CELL;
            if (c < 32 || c == 127) {
                if (v->mode == CMD_VIEWER_TEXT && c == '\t') {
                    ui_text(px, y + 1, " ", fg, bg);
                } else {
                    ui_fill_rect(px, y + 1, px + 7, y + 14, bg);
                    ui_fill_rect(px + 1, y + 4, px + 6, y + 12, fg);
                }
            } else {
                ch[0] = (char)c;
                ch[1] = 0;
                ui_text(px, y + 1, ch, fg, bg);
            }
        }
    }
}

static long
point(UiWindow *w, int mx, int my)
{
    Viewer *v = w->model;
    int x, y, width, height, col, row;
    long first, last;

    ui_window_scroll_rect(w, &x, &y, &width, &height);
    if (my < y) {
        step_rows(w, -1, FINDER_FALSE);
    } else if (my >= y + height) {
        step_rows(w, 1, FINDER_FALSE);
    }
    row = plat_clamp_int((my - y) / LINE, 0, v->rows - 1);
    first = v->starts[row];
    last = v->starts[row + 1];
    if (v->mode == CMD_VIEWER_TEXT) {
        while (last > first && newline(byte_at(v, last - 1))) {
            last--;
        }
    }
    col = upper(0, mx - x - PAD + w->scroll_x + CELL / 2) / CELL;
    if (v->mode == CMD_VIEWER_HEX) {
        if (col >= HEX_ASCII) {
            col -= HEX_ASCII;
        } else if (col >= HEX_MIDDLE) {
            col = 8 + plat_clamp_int((col - HEX_SECOND + 1) / 3, 0, 8);
        } else {
            col = plat_clamp_int((col - HEX_FIRST + 1) / 3, 0, 8);
        }
    }
    return first + lower(col, last - first);
}

static void
activate(UiWindow *w, int part)
{
    switch (part) {
    case PERCENT:
        viewer_window_action(w, CMD_VIEWER_GOTO);
        break;
    case FIND_PREV:
        find_match(w, -1);
        break;
    case FIND_NEXT:
        find_match(w, 1);
        break;
    }
}

static int
capture(UiWindow *w, const UiInputEvent *ev)
{
    Viewer *v = w->model;
    int key = ev->key, step = ui_input_tab_direction(ev);
    int first = v->searching ? QUERY : PERCENT;

    if (step) {
        if (v->focus == BODY) {
            set_focus(v, step > 0 ? first : PERCENT);
        } else if (v->focus + step < first || v->focus + step > PERCENT) {
            set_focus(v, BODY);
        } else {
            set_focus(v, v->focus + step);
        }
    } else if (key == UI_KEY_ESCAPE && v->searching) {
        v->searching = FINDER_FALSE;
        set_focus(v, BODY);
    } else if (v->focus == QUERY) {
        if (key == UI_KEY_RETURN || key == '\n') {
            find_match(w, ev->modifiers & UI_MOD_SHIFT ? -1 : 1);
        } else if (!ui_field_input(v->query, &v->field, ev)) {
            return FINDER_FALSE;
        }
    } else if (v->focus != BODY && (key == UI_KEY_RETURN || key == UI_KEY_SPACE)) {
        activate(w, v->focus);
    } else {
        return FINDER_FALSE;
    }
    ui_invalidate_window(w);
    return FINDER_TRUE;
}

static int
events(UiWindow *w, const UiInputEvent *ev)
{
    Viewer *v = w->model;
    UiState *ui = ui_get();
    Button b[PERCENT + 1];
    int mx = ev->x, my = ev->y, part, x, y, width, height;

    measure(w);
    if (ev->type == UI_INPUT_KEY) {
        if (ev->key == UI_KEY_HOME || ev->key == UI_KEY_END) {
            jump(w, ev->key == UI_KEY_END ? v->size : 0, FINDER_FALSE);
            return FINDER_TRUE;
        }
        return ui_input_scroll_key(w, ev);
    }
    layout(w, b);
    part = hit_button(w, mx, my);
    if (ev->type == UI_INPUT_MOTION) {
        if (ui->tracking == UI_TRACK_BTN) {
            v->inside = part == v->pressed;
        } else if (v->focus == QUERY) {
            ui_field_drag(v->query, &v->field, mx, ui_field_text_x(b[QUERY].x));
        } else {
            v->caret = point(w, mx, my);
        }
    } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN) {
        ui_window_scroll_rect(w, &x, &y, &width, &height);
        if (!part && !ui_in_rect(mx, my, x, y, width, height)) return FINDER_FALSE;
        set_focus(v, part);
        ui->track_win = (int)(w - ui->windows);
        ui->tracking = UI_TRACK_CARET;
        if (part == QUERY) {
            ui_field_press(v->query, &v->field, mx, my, ui_field_text_x(b[QUERY].x),
                           ev->time, (ev->modifiers & UI_MOD_SHIFT) != 0);
        } else if (part == BODY) {
            v->caret = point(w, mx, my);
            if (!(ev->modifiers & UI_MOD_SHIFT)) {
                v->anchor = v->caret;
            }
        } else {
            v->pressed = part;
            v->inside = FINDER_TRUE;
            ui->tracking = UI_TRACK_BTN;
        }
    } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_UP) {
        int pressed = v->pressed;

        v->pressed = BODY;
        v->inside = FINDER_FALSE;
        if (part && part == pressed) {
            activate(w, part);
        }
    } else {
        return FINDER_FALSE;
    }
    ui_invalidate_window(w);
    return FINDER_TRUE;
}

static const UiTextField *
edit_field(const UiWindow *w)
{
    Viewer *v = w->model;

    return v->field.focused ? &v->field : NULL;
}

static int
ibeam(UiWindow *w, int mx, int my)
{
    int x, y, width, height;

    ui_window_scroll_rect(w, &x, &y, &width, &height);
    return ui_in_rect(mx, my, x, y, width, height) || hit_button(w, mx, my) == QUERY;
}

static void
dispose(UiWindow *w)
{
    Viewer *v = w->model;

    finder_document_close(v->reader);
    free(v);
    w->model = NULL;
}

UiWindow *
viewer_front_window(void)
{
    UiState *ui = ui_get();
    int idx = ui->active_win;
    UiWindow *w;

    if (idx < 0 || idx >= UI_MAX_WINDOWS) return NULL;
    w = &ui->windows[idx];
    return w->in_use && w->draw_content == draw_content && w->model ? w : NULL;
}

static const char *
location(UiWindow *w)
{
    Viewer *v = w->model;

    return v->path[0] == '@' ? NULL : v->path;
}

static int
provider_window_state(const UiWindow *w, char *path, int capacity, int *view, int *wrap,
                      unsigned *offset)
{
    const Viewer *v = w->model;

    if (w->draw_content != draw_content || !v || v->path[0] == '@'
        || (int)strlen(v->path) >= capacity) {
        return FINDER_FALSE;
    }
    strcpy(path, v->path);
    *view = v->mode - CMD_VIEWER_TEXT;
    *wrap = v->wrap;
    *offset = (unsigned)v->top;
    return FINDER_TRUE;
}

static void
provider_restore_view(UiWindow *w, int view, int wrap, unsigned offset, int scroll_x)
{
    Viewer *v = w->model;

    /* The saved byte offset is independent of viewport and thumb size. */
    v->mode = CMD_VIEWER_TEXT + view;
    v->wrap = wrap;
    v->top = offset < (unsigned long)v->size ? (long)offset : v->size;
    v->dirty = FINDER_TRUE;
    w->scroll_x = scroll_x;
    measure(w);
    ui_invalidate_window(w);
}

static int
open_window(const char *path, uint32_t doc)
{
    Viewer *v;
    UiWindow *w;
    int slot;

    v = calloc(1, sizeof(*v));
    if (!v) {
        ui_error(fs_err_text(ENOMEM));
        return -1;
    }
    if (!load_file(v, path, 0, doc)) {
        free(v);
        return -1;
    }
    slot = app_window_create(UI_WK_TEXT, "Viewer", (UI_SCREEN_W - 636) / 2,
                             (UI_SCREEN_H - 400) / 2, 636, 400);
    if (slot < 0 || app_module_bind_window(slot) != 0) {
        if (slot >= 0) {
            ui_window_destroy(slot);
        }
        finder_document_close(v->reader);
        free(v);
        return -1;
    }
    w = &ui_get()->windows[slot];
    w->model = v;
    w->location = location;
    w->min_w = 288;
    w->min_h = 160;
    w->context_tag = HELP_VIEWER;
    w->fixed_top = UI_INFOSTRIP_H;
    w->draw_header = draw_header;
    w->draw_content = draw_content;
    ui_window_set_input(w, events);
    ui_window_set_key_input(w, capture);
    w->edit_field = edit_field;
    w->ibeam_at = ibeam;
    w->on_wheel = wheel;
    w->step_vertical = step_rows;
    v->wrap = FINDER_TRUE;
    ui_field_set(v->query, &v->field, "", FINDER_FALSE, sizeof(v->query));
    ui_field_set_face(&v->field, UI_FONT_PC6X8);
    v->field.cell_w = 6;
    v->field.cell_h = 8;
    set_focus(v, BODY);
    set_title(w);
    measure(w);
    ui_invalidate_window(w);
    return slot;
}

static void
viewer_retarget_window(UiWindow *w, const char *from, const char *to)
{
    Viewer *v = w->model;

    if (!v || v->path[0] == '@') return;
    fs_retarget_path(v->path, sizeof(v->path), from, to);
    set_title(w);
    ui_invalidate_window(w);
}

static int
viewer_capture_session(const UiWindow *w, char *path, int capacity, char *state,
                       int state_n)
{
    int view, wrap;
    unsigned offset;

    if (!provider_window_state(w, path, capacity, &view, &wrap, &offset)) return 0;
    return snprintf(state, state_n, "1 %d %d %u", view, wrap, offset) < state_n;
}

static int
viewer_can_restore_session(const char *path, const char *state)
{
    unsigned values[3];

    return app_module_parse_session_state(state, values, 3) && values[0] <= 2
           && values[1] <= 1 && !fs_is_dir(path);
}

static void
viewer_restore_session(UiWindow *w, const char *state)
{
    unsigned values[3];

    if (app_module_parse_session_state(state, values, 3)) {
        provider_restore_view(w, values[0], values[1], values[2], w->scroll_x);
    }
}

static int32_t
viewer_init(const DfAppHostApiV1 *host, DfAppHandle app, void **state)
{
    static const AppBoundDocuments documents = {
        viewer_retarget_window, viewer_capture_session, viewer_can_restore_session,
        viewer_restore_session};

    if (!host || host->size < sizeof(*host) || !state || viewer_register_menus() != 0
        || app_module_set_bound_close(NULL, dispose) != 0
        || app_module_set_bound_documents(&documents) != 0) {
        return DF_APP_ERROR;
    }
    APP_ALLOC_BIND(app);
    *state = NULL;
    return DF_APP_OK;
}

static int32_t
open_request(void *state, const DfAppOpenRequest *request)
{
    char path[FS_PATH_N];

    (void)state;
    if (!request || request->size < sizeof(*request)) return DF_APP_ERROR;
    if (request->document) {
        if (finder_document_logical_path(request->document, path, sizeof(path)) != 0) {
            return DF_APP_ERROR;
        }
    } else if (!fileui_pick_file(path, sizeof(path))) {
        return DF_APP_OK;
    }
    return open_window(path, request->document) >= 0 ? DF_APP_OK : DF_APP_ERROR;
}

static void
viewer_unload(void *state)
{
    (void)state;
    APP_ALLOC_BIND(0);
}

#ifdef FINDER_APP_DXE
const DfAppApiV1 finder_app_v1 =
#else
const DfAppApiV1 viewer_app_v1 =
#endif
    {sizeof(DfAppApiV1),
     DF_APP_ABI_MAJOR,
     DF_APP_ABI_MINOR,
     viewer_init,
     open_request,
     NULL,
     NULL,
     NULL,
     NULL,
     NULL,
     viewer_unload};
