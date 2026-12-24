#include <stdlib.h>
#include <string.h>

#include "host/app_alloc.h"
#include "res/resources.h"
#include "fileui/fileui.h"
#include "shell/window.h"
#include "shell/types.h"
#include "apps/help/window.h"
#include "apps/help/markdown.h"
#include "platform/plat.h"

#define PAD 12
#define HEADER 30
#define NAV_W 24
#define NAV_GAP 4
#define SELECTOR_GAP 8
#define SELECTOR_OFFSET (2 * NAV_W + NAV_GAP + SELECTOR_GAP)
#define ROW 16

enum { HELP_NO_PAGE = HELP_COUNT };

APP_ALLOC_DEFINE_OWNER()

static int g_topic = HELP_HELP;
#ifndef FINDER_INSTALL
static char *g_text;
#endif
static int g_previous = -1;
static int g_inside;
static int g_section = -1;
static int g_header_focus;
static int g_focus_link = -1;
static int g_pressed_link = -1;
#define HISTORY_N 32
typedef struct {
    int topic, section, x, y;
} HelpHistory;
static HelpHistory g_history[HISTORY_N];
static int g_history_n;
static HelpHistory g_forward[HISTORY_N];
static int g_forward_n;
static int g_nav_press;
static int g_nav_over;
static int g_hilite = -1;
static int g_popup_top, g_popup_rows;
static int g_armed;
static int g_skip_release;
static UiWindow *g_blink_win;

static void draw_help(UiWindow *w);

static const char *
current_text(void)
{
    if (g_topic == HELP_NO_PAGE) return "This app has no help page.";
#ifdef FINDER_INSTALL
    return help_topic_text(g_topic);
#else
    return g_text != NULL ? g_text : "";
#endif
}

static int
load_topic(int topic)
{
#ifndef FINDER_INSTALL
    char message[UI_MSG_N];
    char *text;

    if (g_text != NULL && topic == g_topic) return FINDER_TRUE;
    text = NULL;
    if (topic != HELP_NO_PAGE) {
        text = help_topic_load(topic, message, sizeof(message));
        if (text == NULL) {
            ui_error(message);
            return FINDER_FALSE;
        }
    }
    free(g_text);
    g_text = text;
#else
    (void)topic;
#endif
    return FINDER_TRUE;
}

static int
find_help(void)
{
    int i;

    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui_get()->windows[i].in_use
            && ui_get()->windows[i].draw_content == draw_help) {
            return i;
        }
    }
    return -1;
}

static int
header_height(void)
{
    return HEADER;
}

static int
has_topic_list(void)
{
#ifdef FINDER_INSTALL
    return FINDER_FALSE;
#else
    return FINDER_TRUE;
#endif
}

static void
measure_glyph(void *ctx, int x, int y, char c, int bold, int kind, int link)
{
    int *width;

    (void)y;
    (void)c;
    (void)kind;
    (void)link;
    width = (int *)ctx;
    if (*width < x + 8 + bold) {
        *width = x + 8 + bold;
    }
}

static void
measure(UiWindow *w)
{
    int cx, cy, cw, ch, width, maxx;

    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    width = 0;
    w->content_h = help_markdown_linked(current_text(), cw - 2 * PAD, measure_glyph,
                                        &width, help_topic_link)
                   + 2 * PAD;
    w->content_w = width + 2 * PAD > cw ? width + 2 * PAD : cw;
    if (g_section >= 0) {
        int anchor;

        anchor = help_markdown_section(current_text(), cw - 2 * PAD, g_section);
        if (w->content_h < anchor + ch) {
            w->content_h = anchor + ch;
        }
    }
    maxx = w->content_w > cw ? w->content_w - cw : 0;
    w->scroll_x = plat_clamp_int(w->scroll_x, 0, maxx);
    w->scroll_y =
        plat_clamp_int(w->scroll_y, 0, w->content_h > ch ? w->content_h - ch : 0);
}

typedef struct {
    int x, y, top, bottom;
} Paint;

static void
glyph(void *ctx, int x, int y, char c, int bold, int kind, int link)
{
    Paint *p;
    char s[2];

    (void)kind;
    p = (Paint *)ctx;
    y += p->y;
    if (y + 16 <= p->top || y >= p->bottom) return;
    s[0] = c;
    s[1] = '\0';
    if (link >= 0 && link == g_focus_link) {
        ui_fill_black(p->x + x, y, p->x + x + 7, y + 15);
        ui_text_face(UI_FONT_PC8X14, p->x + x, y, s, ui_color_white(),
                     UI_COLOR_TRANSPARENT);
        if (bold) {
            ui_text_face(UI_FONT_PC8X14, p->x + x + 1, y, s, ui_color_white(),
                         UI_COLOR_TRANSPARENT);
        }
        ui_hline(p->x + x, p->x + x + 7, y + 14, ui_color_white());
    } else {
        ui_text_face(UI_FONT_PC8X14, p->x + x, y, s, ui_color_black(),
                     UI_COLOR_TRANSPARENT);
        if (bold) {
            ui_text_face(UI_FONT_PC8X14, p->x + x + 1, y, s, ui_color_black(),
                         UI_COLOR_TRANSPARENT);
        }
        if (link >= 0) {
            ui_hline(p->x + x, p->x + x + 7, y + 14, ui_color_black());
        }
    }
}

static void
draw_table_row(void *ctx, int top, int bottom, int divider, int right, int header)
{
    Paint *p;

    p = (Paint *)ctx;
    top += p->y;
    bottom += p->y;
    if (bottom < p->top || top >= p->bottom) return;
    right += p->x;
    ui_rect(p->x, top, right, bottom, ui_color_black());
    ui_vline(p->x + divider, top, bottom, ui_color_black());
    if (header) {
        ui_hline(p->x, right, bottom - 1, ui_color_black());
    }
}

static void
selector_rect(UiWindow *w, int *x, int *y, int *width)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    *x = cx + PAD + SELECTOR_OFFSET;
    *y = cy + 4;
    *width = cw + UI_SCROLL_W - 2 * PAD - SELECTOR_OFFSET;
}

static void
popup_rect(UiWindow *w)
{
    UiBox box;

    selector_rect(w, &box.x, &box.y, &box.w);
    g_popup_rows =
        ui_choice_popup_layout(&box, UI_SCREEN_W, UI_SCREEN_H, ROW, help_topic_count());
    w->pop_x = box.x;
    w->pop_y = box.y;
    w->pop_w = box.w;
    w->pop_h = box.h;
}

static const char *
choice_label(void *ctx, int index)
{
    (void)ctx;
    return help_topic_label(help_topic_at(index));
}

static void
popup_draw(UiWindow *w)
{
    popup_rect(w);
    ui_draw_choice_list(w->pop_x, w->pop_y, w->pop_w, ROW, help_topic_count(),
                        g_popup_top, g_popup_rows, help_topic_row(g_topic), g_hilite,
                        choice_label, NULL);
}

static void
invalidate_help(UiWindow *w)
{
    ui_invalidate_window(w);
    if (w->pop_open) {
        ui_popup_invalidate(w);
    }
}

static void
popup_close(UiWindow *w)
{
    int x, y, width;

    selector_rect(w, &x, &y, &width);
    ui_invalidate(x, y, width, UI_BTN_H + 2);
    ui_popup_invalidate(w);
    w->pop_open = FINDER_FALSE;
    g_hilite = -1;
    g_armed = FINDER_FALSE;
    g_skip_release = FINDER_FALSE;
    ui_cursor_update(ui_get()->mouse_x, ui_get()->mouse_y);
}

static void
blink(int on, void *ctx)
{
    int row;

    row = *(int *)ctx;
    g_hilite = on ? row : -1;
    ui_invalidate(g_blink_win->pop_x, g_blink_win->pop_y, g_blink_win->pop_w,
                  g_blink_win->pop_h);
}

static void
history_store(HelpHistory *history, int *count, UiWindow *w)
{
    HelpHistory *h;

    if (*count == HISTORY_N) {
        memmove(history, history + 1, (HISTORY_N - 1) * sizeof(history[0]));
        (*count)--;
    }
    h = &history[(*count)++];
    h->topic = g_topic;
    h->section = g_section;
    h->x = w->scroll_x;
    h->y = w->scroll_y;
}

static void
history_restore(UiWindow *w, const HelpHistory *h)
{
    g_topic = h->topic;
    g_section = h->section;
    w->scroll_x = h->x;
    w->scroll_y = h->y;
    g_header_focus = 0;
    g_focus_link = g_pressed_link = -1;
    g_nav_press = g_nav_over = 0;
    if (w->pop_open) {
        popup_close(w);
    }
    measure(w);
    /* The choice blink can paint before the new topic is loaded. */
    ui_invalidate_window(w);
    ui_cursor_update(ui_get()->mouse_x, ui_get()->mouse_y);
}

static void
navigate(UiWindow *w, int topic)
{
    HelpHistory h;

    if (!load_topic(topic)) return;
    history_store(g_history, &g_history_n, w);
    g_forward_n = 0;
    h.topic = topic;
    h.section = -1;
    h.x = h.y = 0;
    history_restore(w, &h);
}

static void
back(UiWindow *w)
{
    if (g_history_n == 0 || !load_topic(g_history[g_history_n - 1].topic)) return;
    history_store(g_forward, &g_forward_n, w);
    history_restore(w, &g_history[--g_history_n]);
}

static void
forward(UiWindow *w)
{
    if (g_forward_n == 0 || !load_topic(g_forward[g_forward_n - 1].topic)) return;
    history_store(g_history, &g_history_n, w);
    history_restore(w, &g_forward[--g_forward_n]);
}

static int
nav_enabled(int which)
{
    return which == 1 ? g_history_n > 0 : g_forward_n > 0;
}

static void
nav_rect(UiWindow *w, int which, int *x, int *y, int *width)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    *x = cx + PAD + (which == 2 ? NAV_W + NAV_GAP : 0);
    *y = cy + 4;
    *width = NAV_W;
}

static int
nav_at(UiWindow *w, int mx, int my)
{
    int i, x, y, width;

    for (i = 1; i <= 2; i++) {
        nav_rect(w, i, &x, &y, &width);
        if (ui_in_rect(mx, my, x, y, width, UI_BTN_H)) return i;
    }
    return 0;
}

static void
draw_navigation(UiWindow *w)
{
    int i, x, y, width, enabled, pressed, gw, gh;
    UiGlyphDraw draw;

    for (i = 1; i <= 2; i++) {
        nav_rect(w, i, &x, &y, &width);
        enabled = nav_enabled(i);
        pressed = enabled && g_nav_press == i && g_nav_over;
        gw = i == 1 ? ui_help_back_glyph_w() : ui_help_forward_glyph_w();
        gh = i == 1 ? ui_help_back_glyph_h() : ui_help_forward_glyph_h();
        draw = i == 1 ? ui_draw_help_back_glyph : ui_draw_help_forward_glyph;
        ui_draw_glyph_button(x, y, width, UI_BTN_H, draw, gw, gh, pressed, !enabled,
                             g_header_focus == i
                                 && ui_window_front() == (int)(w - ui_get()->windows));
    }
}

typedef struct {
    int mx, my, hit, first, last, next, prev, want, y;
} LinkScan;

static void
scan_glyph(void *ctx, int x, int y, char c, int bold, int kind, int link)
{
    LinkScan *scan;

    (void)c;
    (void)bold;
    (void)kind;
    if (link < 0) return;
    scan = (LinkScan *)ctx;
    if (scan->first < 0 || link < scan->first) {
        scan->first = link;
    }
    if (link > scan->last) {
        scan->last = link;
    }
    if (link > scan->want && (scan->next < 0 || link < scan->next)) {
        scan->next = link;
    }
    if (link < scan->want && link > scan->prev) {
        scan->prev = link;
    }
    if (link == scan->want && scan->y < 0) {
        scan->y = y;
    }
    if (scan->mx >= x && scan->mx < x + 8 && scan->my >= y && scan->my < y + 16) {
        scan->hit = link;
    }
}

static void
scan_links(UiWindow *w, LinkScan *scan)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    help_markdown_linked(current_text(), cw - 2 * PAD, scan_glyph, scan,
                         help_topic_link);
}

static int
link_at(UiWindow *w, int mx, int my)
{
    int cx, cy, cw, ch;
    LinkScan scan;

    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    if (!ui_in_rect(mx, my, cx, cy, cw, ch)) return -1;
    memset(&scan, -1, sizeof(scan));
    scan.mx = mx - cx - PAD + w->scroll_x;
    scan.my = my - cy - PAD + w->scroll_y;
    scan_links(w, &scan);
    return scan.hit;
}

static void
focus_link(UiWindow *w, int reverse)
{
    LinkScan scan;
    int cx, cy, cw, ch, order[4], n, next;

    memset(&scan, -1, sizeof(scan));
    scan.want = g_focus_link;
    scan_links(w, &scan);
    n = 0;
    if (nav_enabled(1)) {
        order[n++] = 1;
    }
    if (nav_enabled(2)) {
        order[n++] = 2;
    }
    if (has_topic_list()) {
        order[n++] = 3;
    }
    if (scan.first >= 0) {
        order[n++] = 0;
    }
    next = reverse ? scan.prev : scan.next;
    if (g_header_focus != 0 || g_focus_link < 0 || next < 0) {
        if (g_header_focus == 0 && g_focus_link < 0 && scan.first >= 0) {
            next = reverse ? scan.last : scan.first;
        } else {
            g_header_focus = ui_focus_next(order, n, g_header_focus, reverse ? -1 : 1);
            next = g_header_focus == 0 ? (reverse ? scan.last : scan.first) : -1;
        }
    }
    g_focus_link = next;
    memset(&scan, -1, sizeof(scan));
    scan.want = g_focus_link;
    scan_links(w, &scan);
    if (scan.y >= 0) {
        ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
        if (scan.y + PAD < w->scroll_y) {
            w->scroll_y = scan.y + PAD;
        }
        if (scan.y + PAD + 16 > w->scroll_y + ch) {
            w->scroll_y = scan.y + PAD + 16 - ch;
        }
        measure(w);
    }
    ui_invalidate_window(w);
    ui_cursor_update(ui_get()->mouse_x, ui_get()->mouse_y);
}

static void
follow_link(UiWindow *w, int link)
{
    int topic;

    topic = help_markdown_target(current_text(), link, help_topic_link);
    if (topic >= 0) {
        navigate(w, topic);
    }
}

static void
choose(UiWindow *w, int row)
{
    if (row < 0 || row >= help_topic_count()) return;
    g_blink_win = w;
    ui_choice_blink(blink, &row);
    if (w->pop_open) {
        popup_close(w);
    }
    navigate(w, help_topic_at(row));
}

static void
draw_help_header(UiWindow *w)
{
    int sx, sy, sw;
    const char *label;

    draw_navigation(w);
    if (has_topic_list()) {
        selector_rect(w, &sx, &sy, &sw);
        label = g_topic == HELP_NO_PAGE ? "Choose a topic" : help_topic_label(g_topic);
        ui_draw_popup(sx, sy, sw, UI_BTN_H, label, w->pop_open,
                      g_header_focus == 3
                          && ui_window_front() == (int)(w - ui_get()->windows));
    }
    if (w->pop_open) {
        popup_rect(w);
    }
}

static void
draw_help(UiWindow *w)
{
    int cx, cy, cw, ch;
    Paint p;

    measure(w);
    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    p.x = cx + PAD - w->scroll_x;
    p.y = cy + PAD - w->scroll_y;
    p.top = cy;
    p.bottom = cy + ch;
    ui_clip_push(cx, p.top, cx + cw - 1, p.bottom - 1);
    help_markdown_draw(current_text(), cw - 2 * PAD, glyph, draw_table_row, &p,
                       help_topic_link);
    ui_clip_pop();
}

static int
close_help(UiWindow *w)
{
#ifndef FINDER_INSTALL
    free(g_text);
    g_text = NULL;
    APP_ALLOC_BIND(0);
#endif
    ui_get()->overlay_win = -1;
    if (g_previous >= 0 && g_previous < UI_MAX_WINDOWS
        && ui_get()->windows[g_previous].in_use) {
        ui_window_raise(g_previous);
    } else {
        ui_get()->active_win = -1;
    }
    invalidate_help(w);
    return FINDER_TRUE;
}

static int
help_event(UiWindow *w, const UiInputEvent *ev)
{
    int cx, cy, cw, ch, k, row, page, sx, sy, sw, step;
    UiBox box;

    ui_window_scroll_rect(w, &cx, &cy, &cw, &ch);
    if (ev->type == UI_INPUT_KEY) {
        k = (int)ev->key;
        if (w->pop_open) {
            if (k == UI_KEY_ESCAPE) {
                popup_close(w);
            } else if (k == UI_KEY_RETURN || k == '\r' || k == '\n') {
                if (g_hilite >= 0) {
                    choose(w, g_hilite);
                }
            } else {
                ui_choice_navigate(k, help_topic_count(), &g_hilite);
                ui_choice_popup_reveal(g_hilite, g_popup_rows, &g_popup_top);
            }
            invalidate_help(w);
            return FINDER_TRUE;
        }
        if (k == UI_KEY_ESCAPE || k == UI_KEY_CONTROL_W) {
            ui_close_window((int)(w - ui_get()->windows));
            return FINDER_TRUE;
        }
        if (k == UI_KEY_BACKSPACE || k == UI_KEY_ALT_LEFT
            || (k == UI_KEY_LEFT && (ev->modifiers & UI_MOD_ALT))) {
            back(w);
            return FINDER_TRUE;
        }
        if (k == UI_KEY_ALT_RIGHT
            || (k == UI_KEY_RIGHT && (ev->modifiers & UI_MOD_ALT))) {
            forward(w);
            return FINDER_TRUE;
        }
        step = ui_input_tab_direction(ev);
        if (step != 0) {
            focus_link(w, step < 0);
            return FINDER_TRUE;
        }
        if (k == UI_KEY_RETURN || k == ' ') {
            if (g_header_focus == 1 && nav_enabled(1)) {
                back(w);
                return FINDER_TRUE;
            }
            if (g_header_focus == 2 && nav_enabled(2)) {
                forward(w);
                return FINDER_TRUE;
            }
            if (g_focus_link >= 0) {
                follow_link(w, g_focus_link);
                return FINDER_TRUE;
            }
        }
        measure(w);
        page = ch - 16;
        if (page < 16) {
            page = 16;
        }
        if (k == UI_KEY_UP) {
            w->scroll_y -= 16;
        } else if (k == UI_KEY_DOWN) {
            w->scroll_y += 16;
        } else if (k == UI_KEY_PAGE_UP) {
            w->scroll_y -= page;
        } else if (k == UI_KEY_PAGE_DOWN) {
            w->scroll_y += page;
        } else if (k == UI_KEY_LEFT) {
            w->scroll_x -= 8;
        } else if (k == UI_KEY_RIGHT) {
            w->scroll_x += 8;
        } else if (k == UI_KEY_HOME) {
            w->scroll_y = 0;
            w->scroll_x = 0;
        } else if (k == UI_KEY_END) {
            w->scroll_y = w->content_h;
        } else if ((k == UI_KEY_RETURN || (k == ' ' && g_header_focus == 3))
                   && has_topic_list()) {
            w->pop_open = FINDER_TRUE;
            g_hilite = help_topic_row(g_topic);
            popup_rect(w);
            g_popup_top = 0;
            ui_choice_popup_reveal(g_hilite, g_popup_rows, &g_popup_top);
        }
        measure(w);
        ui_invalidate_window(w);
        ui_cursor_update(ui_get()->mouse_x, ui_get()->mouse_y);
        return FINDER_TRUE;
    }
    if (w->pop_open) {
        popup_rect(w);
        box = (UiBox){.x = w->pop_x, .y = w->pop_y, .w = w->pop_w, .h = w->pop_h};
        row = ui_choice_popup_hit(&box, ROW, help_topic_count(), g_popup_top,
                                  g_popup_rows, (int)ev->x, (int)ev->y);
        if (ev->type == UI_INPUT_MOTION) {
            if (g_hilite != (row >= 0 ? row : -1)) {
                g_hilite = row >= 0 ? row : -1;
                ui_popup_invalidate(w);
            }
        } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN) {
            if (ui_choice_popup_scroll(row, help_topic_count(), g_popup_rows,
                                       &g_popup_top)) {
                g_hilite = -1;
                ui_popup_invalidate(w);
            } else if (row < 0) {
                popup_close(w);
            } else {
                g_armed = FINDER_TRUE;
                g_hilite = row;
                ui_get()->tracking = UI_TRACK_BTN;
                ui_get()->track_win = (int)(w - ui_get()->windows);
            }
        } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_UP) {
            if (g_skip_release || g_armed) {
                selector_rect(w, &sx, &sy, &sw);
                row = ui_choice_release(
                    row, g_skip_release,
                    ui_in_rect((int)ev->x, (int)ev->y, sx, sy, sw, UI_BTN_H));
                if (row >= 0) {
                    choose(w, row);
                } else if (row != UI_CHOICE_KEEP) {
                    popup_close(w);
                }
            }
            g_skip_release = g_armed = FINDER_FALSE;
        }
        return FINDER_TRUE;
    }
    if (g_nav_press) {
        if (ev->type == UI_INPUT_MOTION) {
            g_nav_over = nav_at(w, (int)ev->x, (int)ev->y) == g_nav_press;
            ui_invalidate_window(w);
        } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_UP) {
            row = g_nav_press;
            g_nav_press = g_nav_over = 0;
            if (nav_at(w, (int)ev->x, (int)ev->y) == row && nav_enabled(row)) {
                if (row == 1) {
                    back(w);
                } else {
                    forward(w);
                }
            }
            ui_invalidate_window(w);
        }
        return FINDER_TRUE;
    }
    if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN) {
        row = nav_at(w, (int)ev->x, (int)ev->y);
        if (row) {
            if (nav_enabled(row)) {
                g_header_focus = row;
                g_focus_link = -1;
                g_nav_press = row;
                g_nav_over = 1;
                ui_get()->tracking = UI_TRACK_BTN;
                ui_get()->track_win = (int)(w - ui_get()->windows);
                ui_invalidate_window(w);
            }
            return FINDER_TRUE;
        }
    }
    selector_rect(w, &sx, &sy, &sw);
    if (has_topic_list() && ev->type == UI_INPUT_BUTTON
        && ev->button == UI_BUTTON_LEFT_DOWN
        && ui_in_rect((int)ev->x, (int)ev->y, sx, sy, sw, UI_BTN_H)) {
        w->pop_open = FINDER_TRUE;
        g_header_focus = 3;
        g_focus_link = -1;
        g_hilite = help_topic_row(g_topic);
        g_skip_release = FINDER_TRUE;
        ui_get()->tracking = UI_TRACK_BTN;
        ui_get()->track_win = (int)(w - ui_get()->windows);
        popup_rect(w);
        g_popup_top = 0;
        ui_choice_popup_reveal(g_hilite, g_popup_rows, &g_popup_top);
        invalidate_help(w);
        return FINDER_TRUE;
    }
    if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN) {
        g_pressed_link = link_at(w, (int)ev->x, (int)ev->y);
        g_focus_link = g_pressed_link;
        g_header_focus = 0;
        if (g_pressed_link >= 0) {
            ui_get()->tracking = UI_TRACK_BTN;
            ui_get()->track_win = (int)(w - ui_get()->windows);
        }
        ui_invalidate_window(w);
        return g_pressed_link >= 0;
    }
    if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_UP
        && g_pressed_link >= 0) {
        row = g_pressed_link;
        g_pressed_link = -1;
        if (link_at(w, (int)ev->x, (int)ev->y) == row) {
            follow_link(w, row);
        }
        return FINDER_TRUE;
    }
    return FINDER_FALSE;
}

static int
help_capture(UiWindow *w, const UiInputEvent *ev)
{
    if (ev->type == UI_INPUT_KEY && w->pop_open) return help_event(w, ev);
    if (ev->type == UI_INPUT_KEY && ui_get()->menu_open < 0
        && (ev->key == UI_KEY_ALT_LEFT || ev->key == UI_KEY_ALT_RIGHT
            || ((ev->key == UI_KEY_LEFT || ev->key == UI_KEY_RIGHT)
                && (ev->modifiers & UI_MOD_ALT)))) {
        return help_event(w, ev);
    }
    return FINDER_FALSE;
}

static UiCursorKind
help_cursor(UiWindow *w, int x, int y)
{
    return !w->pop_open && link_at(w, x, y) >= 0 ? UI_CUR_HAND : UI_CUR_NORMAL;
}

int
help_show(int topic, int section)
{
    UiWindow *w;
    int idx, cx, cy, cw, ch;

    idx = find_help();
    APP_ALLOC_PREPARE_RESIDENT();
    if (!load_topic(topic)) {
        if (idx < 0) {
            APP_ALLOC_BIND(0);
        }
        return -1;
    }
    if (ui_get()->active_win != idx) {
        g_previous = ui_get()->active_win;
    }
    if (idx < 0) {
        idx = app_window_create(UI_WK_TEXT, "Help", (UI_SCREEN_W - 560) / 2,
                                (UI_SCREEN_H - 320) / 2, 560, 320);
        if (idx < 0) {
#ifndef FINDER_INSTALL
            free(g_text);
            g_text = NULL;
#endif
            APP_ALLOC_BIND(0);
            return -1;
        }
    }
    APP_ALLOC_BIND_RESIDENT(idx, "Help");
    w = &ui_get()->windows[idx];
    w->min_w = 224;
    w->min_h = 140;
    w->fixed_top = header_height();
    w->draw_header = draw_help_header;
    w->context_tag = HELP_HELP;
    w->draw_content = draw_help;
    ui_window_set_input(w, help_event);
    ui_window_set_key_input(w, help_capture);
    w->cursor_at = help_cursor;
    w->close_query = close_help;
    w->pop_dismiss = popup_close;
    w->draw_popup = popup_draw;
    ui_dismiss_popups();
    ui_menu_close();
    g_topic = topic;
    g_section = section;
    g_header_focus = 0;
    g_focus_link = g_pressed_link = -1;
    g_history_n = g_forward_n = 0;
    g_nav_press = g_nav_over = 0;
    w->scroll_y = 0;
    w->scroll_x = 0;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (section >= 0) {
        w->scroll_y = help_markdown_section(current_text(), cw - 2 * PAD, section);
    }
    measure(w);
    ui_window_raise(idx);
    ui_get()->overlay_win = idx;
    invalidate_help(w);
    ui_cursor_update(ui_get()->mouse_x, ui_get()->mouse_y);
    return idx;
}

void
help_front(void)
{
    UiWindow *w;
    int topic, front;

    front = ui_get()->active_win;
    topic = HELP_DESKTOP;
    if (front >= 0 && front < UI_MAX_WINDOWS && ui_get()->windows[front].in_use) {
        w = &ui_get()->windows[front];
        topic = w->context_tag;
        if (topic < 0) {
            if (w->kind == UI_WK_FOLDER) {
                topic = HELP_FOLDER;
            } else if (w->kind == UI_WK_DOCUMENT) {
                topic = HELP_EDITOR;
            } else if (w->kind == UI_WK_PICTURE) {
                topic = HELP_PICTURE;
            } else {
                topic = HELP_NO_PAGE;
            }
        }
    }
    help_show(topic, -1);
}

/* Pickers offer events here before their private controls. Overlay input
 * uses normal window dispatch while the modal remains open and drawable. */
int
help_route(const UiInputEvent *ev)
{
    UiState *ui;
    UiWindow *w;
    int idx, modal, topic, hit;

    ui = ui_get();
    if (g_inside) return FINDER_FALSE;
    if (ui->dialog_open || ui->progress_open) {
        return ev->type == UI_INPUT_KEY && ev->key == UI_KEY_F1;
    }
    idx = find_help();
    modal = ui->modal.open;
    if (ev->type == UI_INPUT_KEY && ev->key == UI_KEY_F1) {
        if (idx >= 0 && ui->active_win == idx) {
            help_show(HELP_HELP, -1);
        } else if (modal) {
#ifndef FINDER_INSTALL
            topic = fileui_picker_mode() == 1
                        ? HELP_SAVE
                        : (fileui_picker_mode() == 2 ? HELP_PICKDIR : HELP_OPEN);
#else
            topic = HELP_INSTALL;
#endif
            help_show(topic, -1);
        } else {
            help_front();
        }
        return FINDER_TRUE;
    }
    if (!modal || idx < 0) return FINDER_FALSE;
    w = &ui->windows[idx];
    if (ev->type == UI_INPUT_BUTTON || ev->type == UI_INPUT_MOTION) {
#ifndef FINDER_INSTALL
        /* The picker covers background Help, including its hanging list.
         * Keep a gesture with its owner until the button is released. */
        if (ui->active_win != idx && ui->tracking == UI_TRACK_NONE
            && fileui_picker_hits((int)ev->x, (int)ev->y, 1, 1)) {
            return FINDER_FALSE;
        }
#endif
        hit = ui_in_rect((int)ev->x, (int)ev->y, w->x, w->y, w->w, w->h)
              || (w->pop_open
                  && ui_in_rect((int)ev->x, (int)ev->y, w->pop_x, w->pop_y, w->pop_w,
                                w->pop_h));
        if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN) {
            if (hit) {
                ui_window_raise(idx);
            } else if (ui->active_win == idx && ui->tracking == UI_TRACK_NONE) {
                popup_close(w);
                ui->active_win = g_previous;
                ui_window_front();
                if (g_previous >= 0 && g_previous < UI_MAX_WINDOWS) {
                    ui_invalidate_window(&ui->windows[g_previous]);
                }
                invalidate_help(w);
                return FINDER_TRUE;
            }
        }
        if (!hit && ui->tracking == UI_TRACK_NONE) return FINDER_FALSE;
    }
    if (ui->active_win != idx) return FINDER_FALSE;
    if (ev->type != UI_INPUT_KEY && ev->type != UI_INPUT_BUTTON
        && ev->type != UI_INPUT_MOTION)
        return FINDER_FALSE;
    if (ev->type == UI_INPUT_KEY) {
        if (ui_input_keyboard_accept(ev)) {
            ui_keyboard_activity();
            help_event(w, ev);
        }
        return FINDER_TRUE;
    }
    g_inside = FINDER_TRUE;
    ui_input_dispatch_overlay(ev);
    g_inside = FINDER_FALSE;
    return FINDER_TRUE;
}
