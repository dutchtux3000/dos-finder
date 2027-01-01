#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/help/topics.h"
#include "apps/kyushiki/bookmarks.h"
#include "apps/kyushiki/internal.h"
#include "host/app_module.h"
#include "host/menuutil.h"
#include "res/resources.h"
#include "shell/types.h"
#include "shell/window.h"
#include "ui/ui_metrics.h"

enum { ADD, REMOVE, EDIT, UP, DOWN, LIST };
enum { NAME, URL, SAVE, CANCEL };
enum {
    FRAME_W = 520,
    HEADING = UI_INFOSTRIP_H,
    CHROME_H = 2 * UI_FRAME + UI_TITLEBAR_H + HEADING + UI_LIST_HEADER_H,
    FRAME_H = CHROME_H + 12 * UI_LIST_ROW_H,
    QUICK = 5
};
static const char *const buttons[] = {"Add", "Remove", "Edit"};
static const int widths[] = {34, 52, 40};

typedef struct {
    int focus, pressed, inside;
} Controls;

typedef struct {
    KyuBookmark draft;
    UiTextField fields[2];
    UiLongHistory history;
    Controls controls;
    int row;
} Form;

/* One list per browser, independent of the current renderer and tab. */
static UiWindow *browser, *manager, *dialog;
static KyuBookmarks books;
static Controls bar;
static int selected, last_row, read_error, last_height;
static unsigned long last_click;

static int
slot(UiWindow *w)
{
    return (int)(w - ui_get()->windows);
}

UiWindow *
kyu_books_window(void)
{
    return manager;
}

void
kyu_books_init(UiWindow *owner)
{
    browser = owner;
    read_error = kyu_bookmarks_load(&books);
}

int
kyu_books_ready(void)
{
    return browser && !read_error && !dialog;
}

int
kyu_books_current_row(void)
{
    const char *url = kyu_current_url();
    int i;

    if (!url) return -1;
    for (i = 0; i < books.count; i++) {
        if (!strcmp(books.rows[i].url, url)) return i;
    }
    return -1;
}

static int
close_form(UiWindow *w)
{
    free(w->model);
    w->model = NULL;
    dialog = NULL;
    if (browser && browser->in_use) {
        ui_invalidate_window(browser);
    }
    if (manager && manager->in_use) {
        ui_invalidate_window(manager);
    }
    return FINDER_TRUE;
}

void
kyu_books_dispose(void)
{
    if (dialog && dialog->modal_owner == manager) {
        ui_close_window(slot(dialog));
    }
    manager = NULL;
}

void
kyu_books_shutdown(void)
{
    if (dialog) {
        ui_close_window(slot(dialog));
    }
    if (manager) {
        ui_window_destroy(slot(manager));
    }
    free(books.rows);
    memset(&books, 0, sizeof(books));
    browser = NULL;
}

void
kyu_books_menu(UiMenu *m)
{
    int i, ready = kyu_books_ready();

    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Bookmarks");
    menu_add_item(m, "Add as bookmark", UI_KEY_CONTROL_D, 'D',
                  !ready || !kyu_current_url(), CMD_KYU_BOOK_ADD);
    menu_add_item(m, "Bookmarks", 0, 0, 0, CMD_KYU_BOOKMARKS);
    if (books.count) {
        menu_add_sep(m);
    }
    for (i = 0; i < QUICK && i < books.count; i++) {
        const char *name = books.rows[i].name;
        size_t length = strlen(name);
        char label[32];

        if (length >= sizeof(label)) {
            snprintf(label, sizeof(label), "%.14s...%s", name, name + length - 14);
            name = label;
        }
        menu_add_item(m, name, 0, 0, !ready || !kyu_can_visit(), CMD_KYU_BOOK_0 + i);
    }
}

void
kyu_books_visit(int row)
{
    if (kyu_books_ready() && row >= 0 && row < books.count && kyu_can_visit()) {
        kyu_visit(books.rows[row].url);
    }
}

static int
enabled(int part)
{
    if (!kyu_books_ready()) return FINDER_FALSE;
    if (part == ADD) return FINDER_TRUE;
    if (!books.count) return FINDER_FALSE;
    if (part == UP) return selected > 0;
    if (part == DOWN) return selected + 1 < books.count;
    return part >= REMOVE && part <= LIST;
}

static int
body_height(const UiWindow *w)
{
    int x, y, width, h;

    ui_window_scroll_rect(w, &x, &y, &width, &h);
    return h;
}

static void
reveal_selection(UiWindow *w, int h)
{
    int top = selected * UI_LIST_ROW_H;
    int max = w->content_h - h;

    if (w->scroll_y > max) {
        w->scroll_y = max > 0 ? max : 0;
    }
    if (top < w->scroll_y) {
        w->scroll_y = top;
    } else if (top + UI_LIST_ROW_H > w->scroll_y + h) {
        w->scroll_y = top + UI_LIST_ROW_H - h;
    }
    last_height = h;
    last_row = -1;
}

static void
select_row(int row)
{
    if (!manager) return;
    if (row >= books.count) {
        row = books.count - 1;
    }
    selected = row < 0 ? 0 : row;
    manager->content_h = books.count * UI_LIST_ROW_H;
    reveal_selection(manager, body_height(manager));
    bar.focus = books.count ? LIST : ADD;
    ui_invalidate_window(manager);
}

static int
change(int row, const KyuBookmark *entry, int move)
{
    int error = kyu_bookmarks_change(&books, row, entry, move);

    if (error) {
        char message[UI_MSG_N];

        snprintf(message, sizeof(message), "Cannot save BOOKMARK.INI. %s",
                 strerror(error));
        ui_error(message);
        return FINDER_FALSE;
    }
    select_row(row + move);
    ui_invalidate_window(browser);
    return FINDER_TRUE;
}

static UiBox
box(UiWindow *w, int part)
{
    int x, y, width, h, i;

    ui_window_content_rect(w, &x, &y, &width, &h);
    if (w == manager) {
        if (part == UP || part == DOWN) {
            /* The fixed header spans the scrollbar too. */
            x += width + UI_SCROLL_W - (DOWN - part + 1) * 27;
            return (UiBox){x, y + 1, 23, 15, NULL};
        }
        x += 4;
        for (i = 0; i < part; i++) {
            x += widths[i] + 4;
        }
        return (UiBox){x, y + 3, widths[part], 12, NULL};
    }
    if (part <= URL) return (UiBox){x + 60, y + 12 + part * 30, width - 74, 22, NULL};
    return (UiBox){x + width - (part == SAVE ? 172 : 86), y + h - 34, 72, UI_BTN_H,
                   NULL};
}

static int
hit(UiWindow *w, int x, int y)
{
    int i;

    for (i = 0; i < (w == manager ? LIST : CANCEL + 1); i++) {
        UiBox b = box(w, i);

        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return i;
    }
    return -1;
}

/* Preserve the initial 204 px name column and share extra space with URL. */
static int
name_width(int width)
{
    return width * 204 / (FRAME_W - 2 * UI_FRAME - UI_SCROLL_W);
}

static void
header(UiWindow *w)
{
    int x, y, width, h, i, split;

    ui_window_content_rect(w, &x, &y, &width, &h);
    for (i = 0; i < LIST; i++) {
        UiBox b = box(w, i);
        int pressed = bar.pressed == i && bar.inside, off = !enabled(i);

        if (i == UP || i == DOWN) {
            ui_draw_glyph_button(
                b.x, b.y, b.w, b.h,
                i == UP ? ui_draw_move_up_glyph : ui_draw_move_down_glyph,
                i == UP ? ui_move_up_glyph_w() : ui_move_down_glyph_w(),
                i == UP ? ui_move_up_glyph_h() : ui_move_down_glyph_h(),
                pressed && !off, off, bar.focus == i && !off);
        } else if (off) {
            ui_draw_button_face_disabled(b.x, b.y, b.w, b.h, buttons[i], UI_FONT_PC6X8);
        } else {
            ui_draw_button_face(b.x, b.y, b.w, b.h, buttons[i], pressed, FINDER_FALSE,
                                UI_FONT_PC6X8);
            if (bar.focus == i) {
                ui_draw_focus_outline(b.x, b.y, b.w, b.h, 2);
            }
        }
    }
    split = name_width(width);
    y += HEADING;
    ui_fill_black(x, y - 3, x + width + UI_SCROLL_W - 1, y - 3);
    ui_fill_black(x, y - 1, x + width + UI_SCROLL_W - 1, y - 1);
    ui_vline(x + split, y, y + UI_LIST_HEADER_H - 1, ui_color_black());
    ui_draw_list_heading(x, y, x + split, "Name", FINDER_FALSE, FINDER_FALSE);
    ui_draw_list_heading(x + split, y, x + width + UI_SCROLL_W, "URL", FINDER_FALSE,
                         FINDER_FALSE);
}

static void
cell(int x, int y, int width, const char *text, int invert)
{
    UiColor black = ui_color_black(), white = ui_color_white();
    char label[KYU_URL_N];
    int n = (width - 8) / 6;

    if ((int)strlen(text) > n) {
        memcpy(label, text, n - 3);
        strcpy(label + n - 3, "...");
        text = label;
    }
    ui_text_face(UI_FONT_PC6X8, x + 4, y + 4, text, invert ? white : black,
                 invert ? black : white);
}

static void
draw_list(UiWindow *w)
{
    int x, y, width, h, i, split;

    ui_window_scroll_rect(w, &x, &y, &width, &h);
    if (last_height != h) {
        reveal_selection(w, h);
    }
    split = name_width(width);
    ui_vline(x + split, y, y + h - 1, ui_color_black());
    if (!books.count) {
        cell(x, y, split, "No bookmarks", FINDER_FALSE);
    }
    for (i = w->scroll_y / UI_LIST_ROW_H; i < books.count; i++) {
        int top = y + i * UI_LIST_ROW_H - w->scroll_y, invert = selected == i;

        if (top >= y + h) break;
        if (invert) {
            ui_fill_black(x, top, x + width - 1, top + UI_LIST_ROW_H - 1);
        }
        cell(x, top, split, books.rows[i].name, invert);
        cell(x + split, top, width - split, books.rows[i].url, invert);
    }
}

static char *
field_text(Form *f, int part)
{
    return part == NAME ? f->draft.name : f->draft.url;
}

static void
focus(Form *f, int part)
{
    f->controls.focus = part;
    f->fields[NAME].focused = part == NAME;
    f->fields[URL].focused = part == URL;
}

static const UiTextField *
edit_field(const UiWindow *w)
{
    Form *f = w->model;
    int part = f->controls.focus;

    return part <= URL ? &f->fields[part] : NULL;
}

static int
ibeam(UiWindow *w, int x, int y)
{
    int part = hit(w, x, y);

    return part == NAME || part == URL;
}

static void
draw_form(UiWindow *w)
{
    Form *f = w->model;
    int i;

    for (i = NAME; i <= CANCEL; i++) {
        UiBox b = box(w, i);

        if (i <= URL) {
            ui_text_face(UI_FONT_PC8X14, b.x - 48, b.y + 4, i == NAME ? "Name" : "URL",
                         ui_color_black(), ui_color_white());
            ui_field_draw(b.x, b.y, b.w, b.h, field_text(f, i), &f->fields[i]);
        } else {
            ui_draw_button(b.x, b.y, b.w, b.h, i == SAVE ? "Save" : "Cancel",
                           f->controls.pressed == i && f->controls.inside, i == SAVE);
            if (i == f->controls.focus) {
                ui_draw_focus_outline(b.x, b.y, b.w, b.h, 2);
            }
        }
    }
}

static void
trim(char *s)
{
    size_t start = strspn(s, " \t"), n;

    memmove(s, s + start, strlen(s + start) + 1);
    n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = 0;
    }
}

static void
submit(UiWindow *w)
{
    Form *f = w->model;
    KyuBookmark value = f->draft;

    trim(value.name);
    trim(value.url);
    if (!kyu_bookmark_name(value.name)) {
        focus(f, NAME);
        ui_error("Enter a bookmark name.");
    } else if (!kyu_bookmark_url(value.url)) {
        focus(f, URL);
        ui_error("Enter an HTTP or HTTPS address without login details.");
    } else if (change(f->row, &value, 0)) {
        ui_close_window(slot(w));
        return;
    }
    ui_invalidate_window(w);
}

static int pointer(UiWindow *w, const UiInputEvent *ev);

static int
form_key(UiWindow *w, const UiInputEvent *ev)
{
    Form *f = w->model;
    int part = f->controls.focus, step = ui_input_tab_direction(ev);
    int activate =
        ev->key == UI_KEY_RETURN || (ev->key == UI_KEY_SPACE && part >= SAVE);

    if (step) {
        focus(f, (part + step + 4) % 4);
    } else if (ev->key == UI_KEY_ESCAPE || (activate && part == CANCEL)) {
        ui_close_window(slot(w));
        return FINDER_TRUE;
    } else if (activate) {
        submit(w);
        return FINDER_TRUE;
    } else if (part > URL
               || !ui_field_input(field_text(f, part), &f->fields[part], ev)) {
        return ev->key == UI_KEY_UP || ev->key == UI_KEY_DOWN;
    }
    ui_invalidate_window(w);
    return FINDER_TRUE;
}

static void
open_form(UiWindow *owner, int row, const char *name, const char *url)
{
    int id, x = owner->x + (owner->w - 432) / 2, y = owner->y + (owner->h - 136) / 2;
    Form *f;

    if (!kyu_books_ready()) return;
    f = calloc(1, sizeof(*f));
    if (!f) {
        ui_error("Cannot open the bookmark form.");
        return;
    }
    id = app_window_create(UI_WK_DIALOG,
                           row == books.count ? "Add bookmark" : "Edit bookmark", x, y,
                           432, 136);
    if (id < 0) {
        free(f);
        return;
    }
    dialog = &ui_get()->windows[id];
    ui_window_clamp_frame(dialog);
    dialog->modal_owner = owner;
    dialog->model = f;
    dialog->context_tag = HELP_BOOKMARKS;
    dialog->close_query = close_form;
    dialog->draw_content = draw_form;
    dialog->edit_field = edit_field;
    dialog->ibeam_at = ibeam;
    dialog->content_cursor = UI_CUR_NORMAL;
    ui_window_set_input(dialog, pointer);
    ui_window_set_key_input(dialog, form_key);
    f->row = row;
    f->controls.pressed = -1;
    ui_field_set(f->draft.name, &f->fields[NAME], name, FINDER_TRUE,
                 sizeof(f->draft.name));
    ui_field_set_long(f->draft.url, &f->fields[URL], url, FINDER_FALSE,
                      sizeof(f->draft.url), &f->history);
    focus(f, NAME);
    ui_invalidate_window(dialog);
    ui_invalidate_window(browser);
    if (manager) {
        ui_invalidate_window(manager);
    }
}

void
kyu_books_add(void)
{
    const char *url = kyu_current_url(), *title = kyu_current_title();

    if (!url || !kyu_books_ready()) return;
    if (!title || !*title) {
        title = strlen(url) < sizeof(books.rows[0].name) ? url : "";
    }
    open_form(manager && ui_window_front() == slot(manager) ? manager : browser,
              books.count, title, url);
}

static void
remove_row(int row)
{
    char msg[UI_MSG_N];

    snprintf(msg, sizeof(msg), "Remove \"%.80s\"?", books.rows[row].name);
    if (ui_confirm(msg, "Cancel", "Remove") == 2) {
        change(row, NULL, 0);
    }
}

void
kyu_books_toggle(void)
{
    int row;

    if (!kyu_books_ready()) return;
    row = kyu_books_current_row();
    if (row < 0) {
        kyu_books_add();
    } else {
        remove_row(row);
    }
}

static void
activate(int part)
{
    if (dialog || !enabled(part)) return;
    if (part == ADD) {
        open_form(manager, books.count, "", "");
    } else if (part == EDIT) {
        open_form(manager, selected, books.rows[selected].name,
                  books.rows[selected].url);
    } else if (part == REMOVE) {
        remove_row(selected);
    } else if (part == LIST) {
        kyu_books_visit(selected);
    } else if (change(selected, NULL, part == UP ? -1 : 1) && enabled(part)) {
        bar.focus = part;
    }
}

static int
list_key(UiWindow *w, const UiInputEvent *ev)
{
    int step = ui_input_tab_direction(ev), key = ev->key;

    if (key == UI_KEY_ESCAPE || key == UI_KEY_CONTROL_W) {
        ui_close_window(slot(w));
        return FINDER_TRUE;
    }
    if (dialog) {
        ui_window_raise(slot(dialog));
        return FINDER_TRUE;
    }
    last_row = -1;
    if (step) {
        do {
            bar.focus = (bar.focus + step + LIST + 1) % (LIST + 1);
        } while (!enabled(bar.focus));
        if (bar.focus == LIST) {
            select_row(selected);
        }
    } else if (key == UI_KEY_RETURN || (key == UI_KEY_SPACE && bar.focus != LIST)) {
        activate(bar.focus);
    } else if (bar.focus != LIST) {
        return FINDER_FALSE;
    } else if (key == UI_KEY_DELETE) {
        activate(REMOVE);
    } else if (key == UI_KEY_UP || key == UI_KEY_DOWN) {
        select_row(selected + (key == UI_KEY_UP ? -1 : 1));
    } else if (key == UI_KEY_PAGE_DOWN || key == UI_KEY_PAGE_UP) {
        int rows = body_height(w) / UI_LIST_ROW_H;

        select_row(selected + (key == UI_KEY_PAGE_UP ? -rows : rows));
    } else if (key == UI_KEY_HOME || key == UI_KEY_END) {
        select_row(key == UI_KEY_HOME ? 0 : books.count - 1);
    } else {
        return FINDER_FALSE;
    }
    ui_invalidate_window(w);
    return FINDER_TRUE;
}

static int
pointer(UiWindow *w, const UiInputEvent *ev)
{
    Form *f = w == manager ? NULL : w->model;
    Controls *c = f ? &f->controls : &bar;
    int part = hit(w, ev->x, ev->y);
    UiState *ui = ui_get();

    if (!f && dialog) return FINDER_TRUE;
    if (ev->type == UI_INPUT_MOTION && ui->tracking == UI_TRACK_BTN) {
        c->inside = part == c->pressed;
    } else if (ev->type == UI_INPUT_MOTION && f && ui->tracking == UI_TRACK_CARET
               && c->focus <= URL) {
        ui_field_drag(field_text(f, c->focus), &f->fields[c->focus], ev->x,
                      ui_field_text_x(box(w, c->focus).x));
    } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_DOWN) {
        if (!f && part < 0) {
            int x, y, width, h, row;

            ui_window_scroll_rect(w, &x, &y, &width, &h);
            if (ev->x < x || ev->x >= x + width || ev->y < y || ev->y >= y + h) {
                return FINDER_FALSE;
            }
            row = (ev->y - y + w->scroll_y) / UI_LIST_ROW_H;
            if (row >= books.count) return FINDER_TRUE;
            if (last_row == row
                && (unsigned long)ev->time - last_click
                       < (unsigned long)ui_dblclick_ms()) {
                last_row = -1;
                kyu_books_visit(row);
            } else {
                select_row(row);
                last_row = row;
                last_click = ev->time;
            }
            return FINDER_TRUE;
        }
        if (part < 0 || (!f && !enabled(part))) return FINDER_FALSE;
        last_row = -1;
        if (f) {
            focus(f, part);
        } else {
            c->focus = part;
        }
        ui->track_win = slot(w);
        if (f && part <= URL) {
            ui->tracking = UI_TRACK_CARET;
            ui_field_press(field_text(f, part), &f->fields[part], ev->x, ev->y,
                           ui_field_text_x(box(w, part).x), ev->time,
                           (ev->modifiers & UI_MOD_SHIFT) != 0);
        } else {
            ui->tracking = UI_TRACK_BTN;
            c->pressed = part;
            c->inside = FINDER_TRUE;
        }
    } else if (ev->type == UI_INPUT_BUTTON && ev->button == UI_BUTTON_LEFT_UP) {
        int pressed = c->pressed;

        c->pressed = -1;
        if (part >= 0 && pressed == part) {
            if (!f) {
                activate(part);
            } else if (part == SAVE) {
                submit(w);
                return FINDER_TRUE;
            } else {
                ui_close_window(slot(w));
                return FINDER_TRUE;
            }
        }
    } else {
        return FINDER_FALSE;
    }
    ui_invalidate_window(w);
    return FINDER_TRUE;
}

static int
scroll_rows(UiWindow *w, int direction, int page)
{
    int h = body_height(w);
    int old = w->scroll_y, max = w->content_h - h;

    w->scroll_y += direction * (page ? h / UI_LIST_ROW_H - 1 : 1) * UI_LIST_ROW_H;
    if (w->scroll_y > max) {
        w->scroll_y = max;
    }
    if (w->scroll_y < 0) {
        w->scroll_y = 0;
    }
    return old != w->scroll_y;
}

static int
wheel(UiWindow *w, int mx, int my, int dx, int dy)
{
    (void)mx;
    (void)dx;
    if (my >= w->y + UI_FRAME + UI_TITLEBAR_H + HEADING
        && scroll_rows(w, dy * 3, FINDER_FALSE)) {
        ui_invalidate_window(w);
    }
    return FINDER_TRUE;
}

void
kyu_books_open(void)
{
    int id;

    if (dialog || manager) {
        ui_window_raise(slot(dialog ? dialog : manager));
        return;
    }
    if (read_error) {
        read_error = kyu_bookmarks_load(&books);
        if (read_error) {
            ui_error("Cannot read BOOKMARK.INI. Check the file and try again.");
            return;
        }
        ui_invalidate_window(browser);
    }
    id =
        app_window_create(UI_WK_DIALOG, "Bookmarks", (UI_SCREEN_W - FRAME_W) / 2,
                          (UI_SCREEN_H + UI_MENUBAR_H - FRAME_H) / 2, FRAME_W, FRAME_H);
    if (id < 0) return;
    if (app_module_bind_window(id)) {
        ui_window_destroy(id);
        ui_error("Cannot open Bookmarks.");
        return;
    }
    manager = &ui_get()->windows[id];
    manager->context_tag = HELP_BOOKMARKS;
    manager->has_grow = FINDER_TRUE;
    manager->has_zoom = FINDER_TRUE;
    manager->min_w = 320;
    manager->min_h = CHROME_H + 5 * UI_LIST_ROW_H;
    manager->has_scroll = FINDER_TRUE;
    manager->scroll_vertical_only = FINDER_TRUE;
    manager->fixed_top = HEADING + UI_LIST_HEADER_H;
    manager->draw_header = header;
    manager->draw_content = draw_list;
    manager->step_vertical = scroll_rows;
    manager->on_wheel = wheel;
    manager->content_cursor = UI_CUR_NORMAL;
    ui_window_set_input(manager, pointer);
    ui_window_set_key_input(manager, list_key);
    bar.pressed = -1;
    select_row(0);
}
