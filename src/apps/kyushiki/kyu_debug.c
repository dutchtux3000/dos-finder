#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/help/topics.h"
#include "apps/kyushiki/internal.h"
#include "apps/kyushiki/kyu_debug.h"
#include "host/app_module.h"
#include "platform/plat.h"
#include "shell/types.h"
#include "shell/window.h"
#include "ui/ui_metrics.h"

enum {
    ROWS = 128,
    TEXT_BUDGET = 512 * 1024,
    REVEAL = 3,
    SEND_INPUT,
    CLEAR,
    CONTROL_COUNT
};
enum { TIME_COL, PROTOCOL_COL, DIRECTION_COL, MESSAGE_COL, COL_COUNT };
enum { CELL_PAD = 4, CELL_W = 6 };
static const int column_x[COL_COUNT] = {0, 64, 112, 168};
static const char *const headings[COL_COUNT] = {"Time", "Prot.", "In/Out", "Message"};

typedef struct {
    uint32_t elapsed;
    int prp, direction;
    char *text;
    int length, offset;
    char *secret;
} DebugRow;

typedef struct {
    DebugRow rows[ROWS];
    uint32_t start;
    int bytes, first, count, filter[REVEAL + 1], pressed, inside, focus;
} Debug;

static UiWindow *window;
static const char *const labels[] = {"In",        "Out",        "Images",
                                     "Show auth", "Send input", "Clear"};

UiWindow *
kyu_debug_window(void)
{
    return window;
}

static int
visible(const Debug *d, const DebugRow *row)
{
    return row->direction == KYU_LOCAL || d->filter[row->direction];
}

static int
message_width(int width)
{
    int cells = (width - column_x[MESSAGE_COL] - 2 * CELL_PAD) / CELL_W;

    return cells > 0 ? cells : 1;
}

static int
row_height(const DebugRow *row, int cells)
{
    return UI_LIST_ROW_H * (1 + (row->length - 1) / cells);
}

static int
measure(UiWindow *w, int follow)
{
    Debug *d = w->model;
    int x, y, width, height, i, bottom, cells;

    ui_window_scroll_rect(w, &x, &y, &width, &height);
    cells = message_width(width);
    w->content_w = width;
    w->content_h = UI_LIST_HEADER_H;
    for (i = 0; i < d->count; i++) {
        DebugRow *row = &d->rows[(d->first + i) % ROWS];

        if (visible(d, row)) {
            w->content_h += row_height(row, cells);
        }
    }
    bottom = w->content_h - height;
    if (bottom < 0) {
        bottom = 0;
    }
    if (follow || w->scroll_y > bottom) {
        w->scroll_y = bottom;
    }
    return bottom;
}

static void
mask(DebugRow *row, int show)
{
    if (!row->secret) return;
    if (show) {
        strcpy(row->text + row->offset, row->secret);
    } else {
        memset(row->text + row->offset, '*', row->length - row->offset);
    }
}

static void
forget(Debug *d, DebugRow *row)
{
    if (row->secret) {
        int n = row->length - row->offset;
        volatile char *p = row->secret;

        mask(row, FINDER_FALSE);
        d->bytes -= n;
        while (n-- > 0) {
            *p++ = 0;
        }
        free(row->secret);
        row->secret = NULL;
    }
}

void
kyu_debug_disconnect(void)
{
    Debug *d;
    int i;

    if (!window) return;
    d = window->model;
    d->filter[REVEAL] = FINDER_FALSE;
    for (i = 0; i < d->count; i++) {
        forget(d, &d->rows[(d->first + i) % ROWS]);
    }
    ui_invalidate_window(window);
}

static void
drop_first(Debug *d)
{
    DebugRow *row = &d->rows[d->first];

    forget(d, row);
    d->bytes -= row->length;
    memset(row->text, 0, row->length);
    free(row->text);
    row->text = NULL;
    d->first = (d->first + 1) % ROWS;
    d->count--;
}

static void
clear_rows(Debug *d)
{
    while (d->count) {
        drop_first(d);
    }
}

/* Trace callbacks receive bounded buffers, not necessarily C strings. */
static void
protect(Debug *d, DebugRow *row)
{
    char *text = row->text, *start, *end;
    int i, fields = 0, auth = 0, download = 0;

    if (!strncmp(text, "AUTH ", 5) || !strncmp(text, "AUTHREQ ", 8)) {
        auth = 1;
        fields = 3;
    } else if (!strncmp(text, "DIALOGDEFAULT ", 14)) {
        fields = 3;
    } else if (!strncmp(text, "DIALOGREPLY ", 12)) {
        fields = 4;
    } else if (!strncmp(text, "SESSION ", 8)) {
        fields = 1;
    } else if (!strncmp(text, "HELLO ", 6)) {
        fields = 5;
    } else if (!strncmp(text, "DOWNLOAD ", 9) || !strncmp(text, "UPLOAD ", 7)) {
        fields = 2;
        download = text[0] == 'D';
    } else {
        return;
    }
    start = text;
    for (i = 0; i < fields; i++) {
        start = strchr(start, ' ');
        if (!start) return;
        while (*start == ' ') {
            start++;
        }
    }
    if (!*start) return;
    if (download) {
        end = strchr(start, ' ');
        if (end) {
            memset(start, '*', end - start);
            start = strrchr(end, ' ');
            if (start) start++;
        }
    }
    if (start) {
        int n = strlen(start);

        if (auth && d->bytes + n <= TEXT_BUDGET) {
            row->secret = malloc(n + 1);
            if (row->secret) {
                strcpy(row->secret, start);
                row->offset = start - text;
                d->bytes += n;
            }
        }
        if (!row->secret || !d->filter[REVEAL]) {
            memset(start, '*', n);
        }
    }
}

static void
append(int prp, int direction, const char *line, size_t n)
{
    Debug *d;
    DebugRow *row;
    int bottom, follow;
    char *text;
    size_t i;

    if (!window || n > TEXT_BUDGET) return;
    if (n && line[n - 1] == '\n') {
        n--;
    }
    if (n && line[n - 1] == '\r') {
        n--;
    }
    if (!n) return;
    d = window->model;
    bottom = measure(window, FINDER_FALSE);
    follow = window->scroll_y == bottom;
    while (d->count == ROWS || d->bytes + n > TEXT_BUDGET) {
        DebugRow *first = &d->rows[d->first];

        if (visible(d, first)) {
            int height = row_height(first, message_width(window->content_w));

            window->scroll_y =
                window->scroll_y > height ? window->scroll_y - height : 0;
        }
        drop_first(d);
    }
    text = malloc(n + 1);
    if (text) {
        for (i = 0; i < n; i++) {
            text[i] = (unsigned char)line[i] < 32 ? '?' : line[i];
        }
        text[n] = 0;
        row = &d->rows[(d->first + d->count++) % ROWS];
        row->elapsed = (uint32_t)plat_msec() - d->start;
        row->direction = direction;
        row->prp = prp;
        row->text = text;
        row->length = (int)n;
        d->bytes += row->length;
        if (prp) {
            protect(d, row);
        }
    }
    measure(window, follow);
    ui_invalidate_window(window);
}

void
kyu_debug(int prp, int direction, const char *text)
{
    append(prp, direction, text, strlen(text));
}

void
kyu_debug_sent(const char *line, size_t n)
{
    append(FINDER_TRUE, KYU_OUT, line, n);
}

void
kyu_debug_received(const char *line, size_t n)
{
    append(FINDER_TRUE, KYU_IN, line, n);
}

void
kyu_debug_request(int prp, const char *url, const char *post)
{
    char *line;
    size_t size;

    if (!window) return;
    size = strlen(url) + (post ? strlen(post) : 0) + 7;
    line = malloc(size);
    if (!line) return;
    if (post) {
        snprintf(line, size, "POST %s %s", url, post);
    } else {
        snprintf(line, size, "GET %s", url);
    }
    kyu_debug(prp, KYU_OUT, line);
    free(line);
}

void
kyu_debug_image(int prp, const char *format, int width, int height, long n, int failed)
{
    char buf[100];

    snprintf(buf, sizeof(buf), "Image %s %dx%d %ld bytes%s", format, width, height, n,
             failed ? " (failed)" : "");
    kyu_debug(prp, KYU_IMAGE, buf);
}

/* The fixed header spans the scrollbar, unlike the message viewport. */
static UiBox
header_box(const UiWindow *w)
{
    UiBox b = {0};

    ui_window_content_rect(w, &b.x, &b.y, &b.w, &b.h);
    b.w = w->w - 2 * UI_FRAME;
    b.h = w->fixed_top;
    return b;
}

static void
columns(int x, int top, int bottom)
{
    int i;

    for (i = 1; i < COL_COUNT; i++) {
        ui_vline(x + column_x[i], top, bottom, ui_color_black());
    }
}

static UiBox
control(UiBox box, int i)
{
    static const int offsets[] = {8, 56, 110};
    int x = box.x, y = box.y;

    if (i == REVEAL) return (UiBox){.x = x + 174, .y = y + 3, .w = 74, .h = 12};
    if (i == SEND_INPUT)
        return (UiBox){.x = x + box.w - 144, .y = y + 3, .w = 78, .h = 12};
    if (i == CLEAR) {
        return (UiBox){.x = x + box.w - 58, .y = y + 3, .w = 50, .h = 12};
    }
    return (UiBox){.x = x + offsets[i], .y = y + 3, .w = i == 2 ? 56 : 38, .h = 12};
}

static void
header(UiWindow *w)
{
    Debug *d = w->model;
    UiBox box = header_box(w);
    int i, pressed;
    UiColor fg = ui_color_black(), bg = ui_color_white();

    for (i = 0; i < CONTROL_COUNT; i++) {
        UiBox b = control(box, i);

        pressed = d->pressed == i && d->inside;
        if (i == SEND_INPUT && !kyu_input_enabled()) {
            ui_draw_button_face_disabled(b.x, b.y, b.w, b.h, labels[i], UI_FONT_PC6X8);
        } else if (i == CLEAR || i == SEND_INPUT) {
            ui_draw_button_face(b.x, b.y, b.w, b.h, labels[i], pressed, 0,
                                UI_FONT_PC6X8);
        } else {
            ui_draw_checkbox(b.x, b.y, 12, d->filter[i], pressed);
            ui_text_face(UI_FONT_PC6X8, b.x + 18, b.y + 2, labels[i], fg, bg);
        }
        if (d->focus == i) {
            ui_draw_focus_outline(b.x, b.y, b.w, b.h, 2);
        }
    }
}

/* As in a folder list, the headings share the rows' width and scrollbar. */
static void
list_header(int x, int y, int width)
{
    int i;

    ui_fill_black(x, y + UI_LIST_HEADER_H - 1, x + width - 1, y + UI_LIST_HEADER_H - 1);
    for (i = 0; i < COL_COUNT; i++) {
        int right = i + 1 < COL_COUNT ? column_x[i + 1] : width;

        ui_draw_list_heading(x + column_x[i], y, x + right, headings[i], FINDER_FALSE,
                             FINDER_FALSE);
    }
}

static void
draw(UiWindow *w)
{
    static const char *const directions[] = {"IN", "OUT", "IN", "-"};
    Debug *d = w->model;
    int i, x, y, width, height, ty, n;
    UiColor fg = ui_color_black(), bg = ui_color_white();
    char buf[20];

    measure(w, FINDER_FALSE);
    ui_window_scroll_rect(w, &x, &y, &width, &height);
    list_header(x, y, width);
    columns(x, y, y + height - 1);
    y += UI_LIST_HEADER_H;
    height -= UI_LIST_HEADER_H;
    n = message_width(width);
    if (n < 4 || height <= 0) return;
    ui_clip_push(x, y, x + width - 1, y + height - 1);
    ty = y - w->scroll_y;
    for (i = 0; i < d->count && ty < y + height; i++) {
        DebugRow *r = &d->rows[(d->first + i) % ROWS];
        unsigned long ms = r->elapsed;
        int offset, line_y, block;

        if (!visible(d, r)) continue;
        block = row_height(r, n);
        if (ty + block <= y) {
            ty += block;
            continue;
        }
        if (ty + UI_LIST_ROW_H > y) {
            int text_y = ty + (UI_LIST_ROW_H - 8) / 2;

            snprintf(buf, sizeof(buf), "%02lu:%02lu.%03lu", ms / 60000 % 100,
                     ms / 1000 % 60, ms % 1000);
            ui_text_face(UI_FONT_PC6X8, x + column_x[TIME_COL] + CELL_PAD, text_y, buf,
                         fg, bg);
            ui_text_face(UI_FONT_PC6X8, x + column_x[PROTOCOL_COL] + CELL_PAD, text_y,
                         r->prp ? "PRP" : "WRP", fg, bg);
            ui_text_face(UI_FONT_PC6X8, x + column_x[DIRECTION_COL] + CELL_PAD, text_y,
                         directions[r->direction], fg, bg);
        }
        /* Skip wrapped lines above the clip, even for a very long message. */
        offset = ty < y ? (y - ty) / UI_LIST_ROW_H : 0;
        line_y = ty + offset * UI_LIST_ROW_H;
        offset *= n;
        while (offset < r->length && line_y < y + height) {
            int end = offset + n < r->length ? offset + n : r->length;
            char saved = r->text[end];

            r->text[end] = 0;
            ui_text_face(UI_FONT_PC6X8, x + column_x[MESSAGE_COL] + CELL_PAD,
                         line_y + (UI_LIST_ROW_H - 8) / 2, r->text + offset, fg, bg);
            r->text[end] = saved;
            offset = end;
            line_y += UI_LIST_ROW_H;
        }
        ty += block;
    }
    ui_clip_pop();
}

static void
activate(UiWindow *w, int i)
{
    Debug *d = w->model;

    if (i == SEND_INPUT) {
        kyu_send_input();
        return;
    }
    if (i == CLEAR) {
        clear_rows(d);
        d->filter[REVEAL] = FINDER_FALSE;
    } else {
        d->filter[i] = !d->filter[i];
        if (i == REVEAL) {
            int j;

            for (j = 0; j < d->count; j++) {
                mask(&d->rows[(d->first + j) % ROWS], d->filter[i]);
            }
        }
    }
    measure(w, FINDER_TRUE);
    ui_invalidate_window(w);
}

static int
key(UiWindow *w, const UiInputEvent *ev)
{
    Debug *d = w->model;
    int step = ui_input_tab_direction(ev);

    if (step) {
        do {
            d->focus = (d->focus + step + CONTROL_COUNT) % CONTROL_COUNT;
        } while (d->focus == SEND_INPUT && !kyu_input_enabled());
        ui_invalidate_window(w);
    } else if (ev->key == UI_KEY_SPACE || ev->key == UI_KEY_RETURN) {
        activate(w, d->focus);
    } else {
        return ui_input_scroll_key(w, ev);
    }
    return FINDER_TRUE;
}

static int
event(UiWindow *w, const UiInputEvent *ev)
{
    Debug *d = w->model;
    UiState *ui = ui_get();
    UiBox box = header_box(w);
    int i;

    for (i = 0; i < CONTROL_COUNT; i++) {
        UiBox b = control(box, i);

        if (ui_in_rect(ev->x, ev->y, b.x, b.y, b.w, b.h)) break;
    }
    if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN
        && i < CONTROL_COUNT && (i != SEND_INPUT || kyu_input_enabled())) {
        d->pressed = d->focus = i;
        d->inside = FINDER_TRUE;
        ui->tracking = UI_TRACK_BTN;
        ui->track_win = (int)(w - ui->windows);
    } else if (ev->type == UI_INPUT_MOTION && d->pressed >= 0) {
        d->inside = i == d->pressed;
    } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_UP) {
        if (i == d->pressed) {
            activate(w, i);
        }
        d->pressed = -1;
    } else {
        return FINDER_FALSE;
    }
    ui_invalidate_window(w);
    return FINDER_TRUE;
}

void
kyu_debug_dispose(UiWindow *w)
{
    window = NULL;
    clear_rows(w->model);
    free(w->model);
    w->model = NULL;
}

void
kyu_debug_open(void)
{
    int slot;
    Debug *d;

    if (window) {
        ui_window_raise((int)(window - ui_get()->windows));
        return;
    }
    d = calloc(1, sizeof(*d));
    if (!d) {
        ui_error("Cannot open Debug.");
        return;
    }
    slot = app_window_create(UI_WK_DOCUMENT, "Debug", (UI_SCREEN_W - 576) / 2,
                             (UI_SCREEN_H - 344) / 2, 576, 344);
    if (slot < 0 || app_module_bind_window(slot)) {
        if (slot >= 0) {
            ui_window_destroy(slot);
        }
        free(d);
        ui_error("Cannot open Debug.");
        return;
    }
    window = &ui_get()->windows[slot];
    window->model = d;
    window->context_tag = HELP_KYUSHIKI;
    window->min_w = 416;
    window->min_h = 120;
    window->content_cursor = UI_CUR_NORMAL;
    window->fixed_top = UI_INFOSTRIP_H;
    window->scroll_vertical_only = 1;
    window->draw_header = header;
    window->draw_content = draw;
    d->start = plat_msec();
    d->pressed = -1;
    d->filter[0] = d->filter[1] = d->filter[2] = FINDER_TRUE;
    ui_window_set_input(window, event);
    ui_window_set_key_input(window, key);
    ui_invalidate_window(window);
}
