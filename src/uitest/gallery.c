/*
 * UI gallery. Menu bar calls each finderui piece so chrome can be
 * debugged without walking the whole Finder.
 *
 *   make run-uitest
 *   make run-uitest ARGS='--800x600'
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mgrx.h>
#include <mgrxkeys.h>

#include "app/types.h"
#include "app/app.h"
#include "app/menus.h"
#include "ui/finderui.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"
#include "editor/editor.h"

#define GUIDE_TITLE  "UI Gallery"

enum {
    G_NONE = 0,
    G_ABOUT,
    G_BOOT,
    G_WAIT,
    G_QUIT,
    G_ALERT,
    G_ALERT_LONG,
    G_CONFIRM,
    G_CONFIRM3,
    G_CONFIRM4,
    G_PROMPT,
    G_DISABLED,
    G_OPEN,
    G_SAVE,
    G_PICK_DIR,
    G_DISC,
    G_COPY,
    G_DISC_COPY,
    G_GUIDE,
    G_FOLDER,
    G_DOC,
    G_WIDGETS,
    G_STACK,
    G_FOLDER_CAP,
    G_WIN_CAP,
    G_CLOSE,
    G_CHECK
};

static int g_quit;
static int g_check;
static char g_status[96];
static char g_doc[240];

static const char *g_guide_lines[] = {
    "Call each piece from the menus.",
    "Alt opens DF. Esc closes a menu.",
    "F1 brings this window back.",
    "Ctrl+Q quits. The info bar and",
    "stderr show the last result.",
    "",
    "Dialogs: alert, long alert,",
    "confirm, three buttons, four",
    "buttons, prompt. Disabled beeps.",
    "",
    "Pickers use the dosroot sandbox.",
    "Open, Save, and Pick folder.",
    "",
    "Progress: Discover, Copy, or both.",
    "Esc or Cancel stops the demo.",
    "",
    "Folder, document, and widgets.",
    "Drag a title. Zoom, grow, scroll.",
    "Click in a folder for a marquee.",
    "Document shows the I-beam. Type",
    "there. Backspace deletes.",
    "",
    "Folder cap and Window cap open",
    "windows until the alert.",
    "",
    "Icons on the right: arrows walk,",
    "Return or double-click reports.",
    "Drag onto Trash, a folder, or",
    "the desktop for the outline.",
    "",
    "DF menu: About, boot screen,",
    "and a held wait cursor.",
    "",
    "Menu check toggles the mark."
};

static const char *g_cells[] = {
    "DOCS", "README.TXT", "NOTES.TXT", "LETTER.TXT",
    "ART", "LOGO.TXT", "SKETCH.TXT", "PHOTO.TXT",
    "SRC", "MAIN.C", "UI.C", "MAKEFILE",
    "BIN", "FINDER.EXE", "HELLO.EXE", "TEST.EXE",
    "TEMP", "OLD.TXT", "NEW.TXT", "DATA.TXT",
    "MISC", "ABOUT.TXT", "LICENSE", "TODO.TXT"
};

static void note(const char *s);
static int find_title(const char *title);
static void open_guide(void);

static void
copy_text(char *dst, int dst_n, const char *src)
{
    int i;

    if (dst == NULL || dst_n <= 0) {
        return;
    }
    if (src == NULL) {
        src = "";
    }
    for (i = 0; i < dst_n - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static int
win_index(const UiWindow *w)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (&ui->windows[i] == w) {
            return i;
        }
    }
    return -1;
}

static void
note(const char *s)
{
    UiWindow *w;
    int idx;

    if (s == NULL) {
        s = "";
    }
    fprintf(stderr, "ui-gallery: %s\n", s);
    copy_text(g_status, (int)sizeof(g_status), s);
    idx = find_title(GUIDE_TITLE);
    if (idx >= 0) {
        w = &ui_get()->windows[idx];
        copy_text(w->info_text, (int)sizeof(w->info_text), g_status);
    }
    ui_mark_dirty();
}

static void
note_code(const char *what, int code)
{
    char buf[80];
    const char *name;

    name = "closed";
    if (code == 1) {
        name = "left (1)";
    } else if (code == 2) {
        name = "right (2)";
    } else if (code == 3) {
        name = "mid (3)";
    } else if (code == 4) {
        name = "mid-left (4)";
    }
    sprintf(buf, "%s -> %s", what, name);
    note(buf);
}

static void
note_path(const char *what, int ok, const char *path)
{
    char buf[UI_PATH_N + 32];

    if (ok && path != NULL) {
        sprintf(buf, "%s -> %s", what, path);
    } else {
        sprintf(buf, "%s cancelled", what);
    }
    note(buf);
}

static int
find_title(const char *title)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use
            && strcmp(ui->windows[i].title, title) == 0) {
            return i;
        }
    }
    return -1;
}

static int
open_window(UiWindowKind kind, const char *title, int x, int y, int w, int h,
            void (*draw)(UiWindow *), int (*on_event)(UiWindow *, GrEvent *),
            int content_w, int content_h, const char *info)
{
    UiWindow *win;
    int idx;

    idx = find_title(title);
    if (idx >= 0) {
        ui_window_raise(idx);
        return idx;
    }
    idx = ui_window_create(kind, title, x, y, w, h);
    if (idx < 0) {
        return -1;
    }
    win = &ui_get()->windows[idx];
    win->draw_content = draw;
    win->event_content = on_event;
    win->content_w = content_w;
    win->content_h = content_h;
    if (info != NULL) {
        copy_text(win->info_text, (int)sizeof(win->info_text), info);
    }
    ui_mark_dirty();
    return idx;
}

static void
draw_guide(UiWindow *w)
{
    int cx, cy, cw, ch, i, n, y;
    const char *line;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    n = (int)(sizeof(g_guide_lines) / sizeof(g_guide_lines[0]));
    for (i = 0; i < n; i++) {
        line = g_guide_lines[i];
        y = cy + 6 + i * 12 - w->scroll_y;
        if (line[0] == '\0') {
            continue;
        }
        ui_text_font(&GrFont_PC8x8, cx + 8 - w->scroll_x, y, line,
                     GrBlack(), GrWhite());
    }
    (void)cw;
    (void)ch;
}

static void
open_guide(void)
{
    int n, idx;
    UiWindow *w;

    n = (int)(sizeof(g_guide_lines) / sizeof(g_guide_lines[0]));
    idx = open_window(UI_WK_FOLDER, GUIDE_TITLE,
                      16, UI_MENUBAR_H + 12, 300, 340,
                      draw_guide, NULL, 260, 8 + n * 12 + 8,
                      g_status[0] ? g_status : "Ready");
    if (idx < 0) {
        return;
    }
    w = &ui_get()->windows[idx];
    if (g_status[0] != '\0') {
        copy_text(w->info_text, (int)sizeof(w->info_text), g_status);
    }
}

static int
folder_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;

    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        ui = ui_get();
        ui->tracking = UI_TRACK_MARQUEE;
        ui->track_win = win_index(w);
        ui->track_orig_x = (int)ev->p2;
        ui->track_orig_y = (int)ev->p3;
        ui->mouse_x = ui->track_orig_x;
        ui->mouse_y = ui->track_orig_y;
        ui_mark_dirty();
        return 1;
    }
    return 0;
}

static void
draw_folder(UiWindow *w)
{
    int cx, cy, cw, ch, i, col, row, x, y;
    const UiIcon *ic;
    const char *name;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    for (i = 0; i < 24; i++) {
        col = i % 4;
        row = i / 4;
        name = g_cells[i];
        x = cx + 12 + col * UI_ICON_GRID_W - w->scroll_x;
        y = cy + 8 + row * UI_ICON_GRID_H - w->scroll_y;
        ic = (strchr(name, '.') != NULL) ? icon_document() : icon_folder();
        ui_icon_blit(x, y, ic, 0);
        ui_draw_label(x + UI_ICON / 2, y + UI_ICON + UI_ICON_LABEL_GAP, name, 0);
    }
    (void)cw;
    (void)ch;
}

static void
open_folder(const char *title, int x, int y, const char *info)
{
    open_window(UI_WK_FOLDER, title, x, y, 300, 220,
                draw_folder, folder_event,
                16 + 4 * UI_ICON_GRID_W, 16 + 6 * UI_ICON_GRID_H, info);
}

static void
draw_doc(UiWindow *w)
{
    int cx, cy, cw, ch, i, y;
    char line[8];

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    ui_text(cx + 8 - w->scroll_x, cy + 8 - w->scroll_y,
            "Type to append. Backspace deletes.", GrBlack(), GrWhite());
    ui_text(cx + 8 - w->scroll_x, cy + 28 - w->scroll_y,
            g_doc[0] ? g_doc : "(empty)", GrBlack(), GrWhite());
    for (i = 0; i < 18; i++) {
        y = cy + 56 + i * 16 - w->scroll_y;
        sprintf(line, "%02d", i + 1);
        ui_text(cx + 8 - w->scroll_x, y, line, GrBlack(), GrWhite());
        ui_text(cx + 36 - w->scroll_x, y,
                "sample line for the vertical scrollbar",
                GrBlack(), GrWhite());
    }
    (void)cw;
    (void)ch;
}

static int
doc_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;
    int k, n;

    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        ui = ui_get();
        ui->tracking = UI_TRACK_CARET;
        ui->track_win = win_index(w);
        ui_mark_dirty();
        return 1;
    }
    if (ev->type != GREV_KEY) {
        return 0;
    }
    k = (int)ev->p1;
    n = (int)strlen(g_doc);
    if (k == GrKey_BackSpace || k == 8) {
        if (n > 0) {
            g_doc[n - 1] = '\0';
            ui_mark_dirty();
        }
        return 1;
    }
    if (k >= 0x20 && k <= 0x7E && n < (int)sizeof(g_doc) - 1) {
        g_doc[n] = (char)k;
        g_doc[n + 1] = '\0';
        ui_mark_dirty();
        return 1;
    }
    return 0;
}

static void
open_doc(void)
{
    open_window(UI_WK_DOCUMENT, "Untitled",
                120, UI_MENUBAR_H + 36, 300, 200,
                draw_doc, doc_event, 640, 56 + 18 * 16, NULL);
}

static void
draw_widgets(UiWindow *w)
{
    int cx, cy, cw, ch, x, y;
    const UiIcon *icons[9];
    const char *names[9];
    int i;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    x = cx + 12 - w->scroll_x;
    y = cy + 12 - w->scroll_y;

    ui_draw_button(x, y, 64, UI_BTN_H, "Plain", 0, 0);
    ui_draw_button(x + 74, y, 64, UI_BTN_H, "Down", 1, 0);
    ui_draw_button(x + 148, y, 84, UI_BTN_H, "Default", 0, 1);
    ui_draw_button(x + 242, y, 64, UI_BTN_H, "Both", 1, 1);

    y += 40;
    ui_text(x, y, "Disabled", GrBlack(), GrWhite());
    ui_draw_disabled_text(x + 80, y, "dotted label");

    y += 24;
    ui_text(x, y, "Glyphs", GrBlack(), GrWhite());
    ui_draw_df_glyph(x + 64, y, 0);
    ui_draw_df_glyph(x + 84, y, 1);
    ui_text(x + 108, y, "Ctrl+Q", GrBlack(), GrWhite());
    ui_draw_check_glyph(x + 188, y, 0);
    ui_draw_check_glyph(x + 208, y, 1);

    y += 28;
    ui_text(x, y, "Labels", GrBlack(), GrWhite());
    ui_draw_label(x + 90, y + 18, "Plain", 0);
    ui_draw_label(x + 180, y + 18, "Selected", 1);

    y += 52;
    ui_text(x, y, "Icons", GrBlack(), GrWhite());
    icons[0] = icon_folder();
    names[0] = "Folder";
    icons[1] = icon_program();
    names[1] = "Exe";
    icons[2] = icon_document();
    names[2] = "Doc";
    icons[3] = icon_disk();
    names[3] = "Hard";
    icons[4] = icon_floppy();
    names[4] = "Floppy";
    icons[5] = icon_cdrom();
    names[5] = "CD-ROM";
    icons[6] = icon_trash();
    names[6] = "Trash";
    icons[7] = icon_alert();
    names[7] = "Alert";
    icons[8] = icon_finder();
    names[8] = "Finder";
    y += 18;
    for (i = 0; i < 9; i++) {
        ui_icon_blit(x + i * 52, y, icons[i], i == 6);
        ui_text_font(&GrFont_PC8x8, x + i * 52, y + 34, names[i],
                     GrBlack(), GrWhite());
        ui_icon_blit16(x + i * 52 + 8, y + 48, icons[i], 0);
    }

    y += 78;
    ui_text(x, y, "Fills", GrBlack(), GrWhite());
    y += 18;
    ui_fill_stripes(x, y, x + 56, y + 22);
    GrBox(x, y, x + 56, y + 22, GrBlack());
    ui_fill_scroll(x + 70, y, x + 126, y + 22);
    GrBox(x + 70, y, x + 126, y + 22, GrBlack());
    ui_fill_desktop(x + 140, y, x + 196, y + 22);
    GrBox(x + 140, y, x + 196, y + 22, GrBlack());
    ui_drop_shadow(x + 214, y, 56, 24);
    ui_fill_white(x + 214, y, x + 214 + 55, y + 23);
    GrBox(x + 214, y, x + 214 + 55, y + 23, GrBlack());
    ui_text_font(&GrFont_PC8x8, x, y + 28, "stripes", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + 70, y + 28, "scroll", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + 140, y + 28, "desktop", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x + 214, y + 28, "shadow", GrBlack(), GrWhite());
    (void)cw;
    (void)ch;
}

static void
open_widgets(void)
{
    open_window(UI_WK_FOLDER, "Widgets",
                48, UI_MENUBAR_H + 28, 360, 260,
                draw_widgets, NULL, 520, 340, "buttons, icons, fills");
}

static int
pump(int ms)
{
    int slice;

    while (ms > 0) {
        if (ui_progress_cancelled()) {
            return 1;
        }
        slice = ms > 40 ? 40 : ms;
        GrSleep(slice);
        ms -= slice;
    }
    return ui_progress_cancelled();
}

static int
demo_discover(int leave_open)
{
    int i;
    char path[UI_PATH_N];

    ui_progress_discover("Copy", NULL, 0, 0);
    for (i = 1; i <= 8; i++) {
        sprintf(path, "C:/DOCUMENTS/PROJECTS/SOURCE/FOLDER/FILE%02d.TXT", i);
        ui_progress_discover("Copy", path, (unsigned long)i * 3,
                             (unsigned long)i);
        if (pump(140)) {
            ui_progress_end();
            note("discover cancelled");
            return 1;
        }
    }
    if (!leave_open) {
        ui_progress_end();
        note("discover done: 24 files, 8 folders");
    }
    return 0;
}

static int
demo_copy(void)
{
    int i;
    char from[UI_PATH_N], to[UI_PATH_N];

    ui_progress_begin("Copy", 100);
    for (i = 1; i <= 12; i++) {
        sprintf(from, "C:/DOCUMENTS/PROJECTS/SOURCE/FOLDER/FILE%02d.TXT", i);
        sprintf(to, "D:/BACKUP/PROJECTS/SOURCE/FOLDER/FILE%02d.TXT", i);
        ui_progress_update(from, to, (unsigned long)i * 100 / 12, 100,
                           (unsigned long)i, 12);
        if (pump(140)) {
            ui_progress_end();
            note("copy cancelled");
            return 1;
        }
    }
    ui_progress_end();
    note("copy done: 12 items");
    return 0;
}

static void
demo_boot(void)
{
    boot_begin();
    boot_step("Setting video mode...", 1, 5);
    boot_step("Starting sandbox...", 2, 5);
    boot_step("Loading icons and cursors...", 3, 5);
    boot_step("Scanning Desktop folder...", 4, 5);
    boot_step("Building desktop...", 5, 5);
    boot_end();
    ui_mark_dirty();
    ui_frame();
    note("boot finished");
}

static void
demo_wait(void)
{
    note("wait cursor for 1.5s");
    ui_frame();
    ui_cursor_begin_wait();
    GrSleep(1500);
    ui_cursor_end_wait();
    note("wait cursor done");
}

static void
demo_fill(UiWindowKind kind, const char *prefix, const char *what)
{
    char title[32];
    char buf[64];
    int i, n, idx;

    n = 0;
    for (i = 0; i < UI_MAX_WINDOWS + 2; i++) {
        sprintf(title, "%s %d", prefix, i + 1);
        idx = ui_window_create(kind, title,
                               24 + (i % 8) * 16,
                               UI_MENUBAR_H + 16 + (i % 5) * 14,
                               168, 110);
        if (idx < 0) {
            break;
        }
        n++;
    }
    sprintf(buf, "%s: opened %d", what, n);
    note(buf);
}

static void
close_all(void)
{
    UiState *ui;
    char buf[48];
    int i, n;

    ui = ui_get();
    n = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use) {
            ui_window_destroy(i);
            n++;
        }
    }
    sprintf(buf, "closed %d windows", n);
    note(buf);
    open_guide();
}

static void
run_command(int cmd)
{
    char field[UI_FIELD_N];
    char path[UI_PATH_N];
    int r;

    switch (cmd) {
    case G_ABOUT:
        app_about();
        note("about window");
        break;
    case G_BOOT:
        demo_boot();
        break;
    case G_WAIT:
        demo_wait();
        break;
    case G_QUIT:
        g_quit = 1;
        break;
    case G_ALERT:
        ui_alert("The Trash is empty.");
        note("alert closed");
        break;
    case G_ALERT_LONG:
        ui_alert("This alert is long enough to wrap across the dialog "
                 "so the line breaks can be checked.\n"
                 "This line follows a newline.");
        note("long alert closed");
        break;
    case G_CONFIRM:
        r = ui_confirm("Are you sure you want to quit?", "Cancel", "Quit");
        note_code("confirm", r);
        break;
    case G_CONFIRM3:
        r = ui_confirm3("Save changes to Untitled?", "No", "Cancel", "Yes");
        note_code("confirm3", r);
        break;
    case G_CONFIRM4:
        r = ui_confirm4("Replace the existing file?",
                        "Cancel", "No to all", "Yes to all", "OK");
        note_code("confirm4", r);
        break;
    case G_PROMPT:
        field[0] = '\0';
        if (ui_prompt("New name:", "OK", "NOTE.TXT", field, (int)sizeof(field))) {
            note_path("prompt", 1, field);
        } else {
            note("prompt cancelled");
        }
        break;
    case G_OPEN:
        path[0] = '\0';
        note_path("open", ui_pick_file(path, (int)sizeof(path)), path);
        break;
    case G_SAVE:
        path[0] = '\0';
        note_path("save", ui_pick_save(path, (int)sizeof(path), "NOTE.TXT"), path);
        break;
    case G_PICK_DIR:
        path[0] = '\0';
        note_path("folder", ui_pick_folder(path, (int)sizeof(path)), path);
        break;
    case G_DISC:
        demo_discover(0);
        break;
    case G_COPY:
        demo_copy();
        break;
    case G_DISC_COPY:
        if (!demo_discover(1)) {
            demo_copy();
        }
        break;
    case G_GUIDE:
        open_guide();
        break;
    case G_FOLDER:
        open_folder("Files", 70, UI_MENUBAR_H + 40, "24 items");
        break;
    case G_DOC:
        open_doc();
        break;
    case G_WIDGETS:
        open_widgets();
        break;
    case G_STACK:
        open_folder("Folder B", 90, UI_MENUBAR_H + 78, "24 items");
        open_folder("Folder A", 40, UI_MENUBAR_H + 48, "24 items");
        break;
    case G_FOLDER_CAP:
        demo_fill(UI_WK_FOLDER, "Folder", "folder cap");
        break;
    case G_WIN_CAP:
        demo_fill(UI_WK_DOCUMENT, "Window", "window cap");
        break;
    case G_CLOSE:
        close_all();
        break;
    case G_CHECK:
        g_check = !g_check;
        note(g_check ? "menu check on" : "menu check off");
        break;
    default:
        break;
    }
}

static void
add_item(UiMenu *m, const char *label, int shortcut, char letter,
         int disabled, int cmd)
{
    UiMenuItem *it;

    if (m->nitems >= UI_MAX_ITEMS) {
        return;
    }
    it = &m->items[m->nitems++];
    memset(it, 0, sizeof(*it));
    if (label != NULL) {
        strncpy(it->label, label, sizeof(it->label) - 1);
    }
    it->shortcut = shortcut;
    it->shortcut_letter = letter;
    it->disabled = disabled;
    it->command = cmd;
}

static void
add_sep(UiMenu *m)
{
    UiMenuItem *it;

    if (m->nitems >= UI_MAX_ITEMS) {
        return;
    }
    it = &m->items[m->nitems++];
    memset(it, 0, sizeof(*it));
    it->separator = 1;
}

static void
build_menus(void)
{
    UiState *ui;
    UiMenu *m;

    ui = ui_get();
    ui->nmenus = 0;

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    m->apple = 1;
    add_item(m, "About DOS Finder...", 0, 0, 0, G_ABOUT);
    add_item(m, "Boot screen", 0, 0, 0, G_BOOT);
    add_sep(m);
    add_item(m, "Hold wait cursor", 0, 0, 0, G_WAIT);
    add_sep(m);
    add_item(m, "Quit", GrKey_Control_Q, 'Q', 0, G_QUIT);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Dialogs");
    add_item(m, "Alert", 0, 0, 0, G_ALERT);
    add_item(m, "Long alert", 0, 0, 0, G_ALERT_LONG);
    add_item(m, "Confirm", 0, 0, 0, G_CONFIRM);
    add_item(m, "Three buttons", 0, 0, 0, G_CONFIRM3);
    add_item(m, "Four buttons", 0, 0, 0, G_CONFIRM4);
    add_item(m, "Prompt", 0, 0, 0, G_PROMPT);
    add_sep(m);
    add_item(m, "Disabled item", 0, 0, 1, G_DISABLED);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Pickers");
    add_item(m, "Open...", 0, 0, 0, G_OPEN);
    add_item(m, "Save...", 0, 0, 0, G_SAVE);
    add_item(m, "Pick folder...", 0, 0, 0, G_PICK_DIR);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Progress");
    add_item(m, "Discover", 0, 0, 0, G_DISC);
    add_item(m, "Copy", 0, 0, 0, G_COPY);
    add_item(m, "Discover + copy", 0, 0, 0, G_DISC_COPY);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Windows");
    add_item(m, "Guide", GrKey_F1, 0, 0, G_GUIDE);
    add_item(m, "Folder", 0, 0, 0, G_FOLDER);
    add_item(m, "Document", 0, 0, 0, G_DOC);
    add_item(m, "Widgets", 0, 0, 0, G_WIDGETS);
    add_item(m, "Two folders", 0, 0, 0, G_STACK);
    add_sep(m);
    add_item(m, "Folder cap", 0, 0, 0, G_FOLDER_CAP);
    add_item(m, "Window cap", 0, 0, 0, G_WIN_CAP);
    add_item(m, "Close all", 0, 0, 0, G_CLOSE);
    add_sep(m);
    add_item(m, "Menu check", 0, 0, 0, G_CHECK);
}

void
menus_init(void)
{
    build_menus();
}

void
menus_apply_front(void)
{
}

int
menus_shortcut_command(int key)
{
    if (key == GrKey_Control_Q) {
        return G_QUIT;
    }
    if (key == GrKey_F1) {
        return G_GUIDE;
    }
    return G_NONE;
}

void
menus_handle_command(int cmd)
{
    run_command(cmd);
}

int
app_view_checked(int cmd)
{
    return cmd == G_CHECK && g_check;
}

void
app_request_quit(void)
{
    g_quit = 1;
}

void
app_deselect_folders(void)
{
}

void
app_deselect_desktop(void)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        ui->desk[i].selected = 0;
    }
    ui_mark_dirty();
}

static int
desk_at(int mx, int my)
{
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        if (ui_in_rect(mx, my, ui->desk[i].x, ui->desk[i].y,
                       UI_ICON, UI_ICON + UI_ICON_LABEL_H)) {
            return i;
        }
    }
    return -1;
}

void
app_open_desk_icon(int idx)
{
    UiState *ui;
    char buf[64];

    ui = ui_get();
    if (idx < 0 || idx >= ui->ndesk) {
        return;
    }
    sprintf(buf, "open %s", ui->desk[idx].label);
    note(buf);
}

void
app_drag_update(int mx, int my)
{
    UiState *ui;
    UiWindow *w;
    int dhit, widx, cx, cy, cw, ch;

    ui = ui_get();
    ui->mouse_x = mx;
    ui->mouse_y = my;
    if (mx - ui->track_wx > 4 || ui->track_wx - mx > 4
        || my - ui->track_wy > 4 || ui->track_wy - my > 4) {
        ui->drag_moved = 1;
    }
    ui->drop_kind = UI_DROP_NONE;
    ui->drop_path[0] = '\0';
    ui->drop_index = -1;
    if (!ui->drag_moved) {
        ui_mark_dirty();
        return;
    }
    dhit = desk_at(mx, my);
    if (dhit >= 0) {
        if (ui->desk[dhit].is_trash) {
            ui->drop_kind = UI_DROP_TRASH;
        } else if (ui->desk[dhit].volume) {
            ui->drop_kind = UI_DROP_VOLUME;
        } else if (ui->desk[dhit].is_folder) {
            ui->drop_kind = UI_DROP_DESK_FOLDER;
        }
        if (ui->drop_kind != UI_DROP_NONE) {
            ui->drop_index = dhit;
            strncpy(ui->drop_path, ui->desk[dhit].path, UI_PATH_N - 1);
        }
        ui_mark_dirty();
        return;
    }
    widx = ui_window_at(mx, my);
    if (widx >= 0 && ui->windows[widx].kind == UI_WK_FOLDER) {
        w = &ui->windows[widx];
        ui_window_content_rect(w, &cx, &cy, &cw, &ch);
        if (ui_in_rect(mx, my, cx, cy, cw, ch)) {
            ui->drop_kind = UI_DROP_FOLDER_WIN;
            strncpy(ui->drop_path, w->title, UI_PATH_N - 1);
        }
    }
    if (ui->drop_kind == UI_DROP_NONE && my >= UI_MENUBAR_H
        && ui_window_at(mx, my) < 0) {
        ui->drop_kind = UI_DROP_DESKTOP;
    }
    ui_mark_dirty();
}

void
app_drag_drop(int mx, int my, int ctrl)
{
    UiState *ui;
    char buf[UI_PATH_N + 24];

    (void)ctrl;
    ui = ui_get();
    app_drag_update(mx, my);
    if (ui->drag_moved && ui->drop_kind != UI_DROP_NONE) {
        if (ui->drop_path[0] != '\0') {
            sprintf(buf, "drop on %s", ui->drop_path);
        } else if (ui->drop_kind == UI_DROP_DESKTOP) {
            sprintf(buf, "drop on desktop");
        } else if (ui->drop_kind == UI_DROP_TRASH) {
            sprintf(buf, "drop on Trash");
        } else {
            sprintf(buf, "drop");
        }
        note(buf);
    }
    ui->tracking = UI_TRACK_NONE;
    ui->drag_from = -2;
    ui->drop_kind = UI_DROP_NONE;
    ui->drop_index = -1;
    ui_mark_dirty();
}

void
app_marquee_update(int mx, int my)
{
    (void)mx;
    (void)my;
    ui_mark_dirty();
}

void
app_marquee_end(int mx, int my)
{
    UiState *ui;
    char buf[64];

    ui = ui_get();
    sprintf(buf, "marquee %d,%d - %d,%d",
            ui->track_orig_x, ui->track_orig_y, mx, my);
    ui->tracking = UI_TRACK_NONE;
    note(buf);
}

void
app_handle_key(GrEvent *ev)
{
    UiState *ui;
    int k, shift, idx, i, next;

    ui = ui_get();
    k = (int)ev->p1;
    shift = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
    if (k == GrKey_Escape || k == 27) {
        app_deselect_desktop();
        return;
    }
    idx = -1;
    for (i = 0; i < ui->ndesk; i++) {
        if (ui->desk[i].selected) {
            idx = i;
        }
    }
    if (k == GrKey_Return) {
        if (idx >= 0) {
            app_open_desk_icon(idx);
        }
        return;
    }
    next = idx;
    if (k == GrKey_Up || k == GrKey_Left) {
        next = idx - 1;
    } else if (k == GrKey_Down || k == GrKey_Right) {
        next = idx + 1;
    } else {
        return;
    }
    if (idx < 0) {
        next = 0;
    }
    if (next < 0 || next >= ui->ndesk) {
        return;
    }
    if (!shift) {
        app_deselect_desktop();
    }
    ui->desk[next].selected = 1;
    ui_mark_dirty();
}

EditorDoc *
editor_front(void)
{
    return NULL;
}

int
editor_front_is_doc(void)
{
    return 0;
}

void
editor_key(EditorDoc *d, UiWindow *w, GrEvent *ev)
{
    (void)d;
    (void)w;
    (void)ev;
}

void
editor_mouse_drag(int mx, int my)
{
    (void)mx;
    (void)my;
}

static void
add_icon(int x, int y, const UiIcon *ic, const char *label,
         int volume, int folder, int trash, const char *path)
{
    UiState *ui;
    UiDeskIcon *d;

    ui = ui_get();
    if (ui->ndesk >= UI_MAX_DESK_ICONS) {
        return;
    }
    d = &ui->desk[ui->ndesk++];
    memset(d, 0, sizeof(*d));
    d->x = x;
    d->y = y;
    d->icon = ic;
    strncpy(d->label, label, sizeof(d->label) - 1);
    d->volume = volume;
    d->is_folder = folder;
    d->is_trash = trash;
    if (path != NULL) {
        strncpy(d->path, path, UI_PATH_N - 1);
    }
}

static void
place_icons(void)
{
    int x, y, cell, trash_y;

    x = UI_SCREEN_W - UI_DESK_RIGHT - UI_ICON;
    y = UI_MENUBAR_H + 8;
    cell = UI_ICON + UI_ICON_LABEL_H + UI_DESK_GAP;
    trash_y = UI_SCREEN_H - UI_ICON - UI_ICON_LABEL_H - 4;
    add_icon(x, y, icon_disk(), "C:", 1, 0, 0, "C:/");
    y += cell;
    add_icon(x, y, icon_folder(), "Projects", 0, 1, 0, "C:/PROJECTS");
    y += cell;
    add_icon(x, y, icon_document(), "Read Me", 0, 0, 0, "C:/README.TXT");
    y += cell;
    add_icon(x, y, icon_program(), "HELLO.EXE", 0, 0, 0, "C:/HELLO.EXE");
    add_icon(x, trash_y, icon_trash(), "Trash", 0, 0, 1, NULL);
}

static void
pick_mode(int argc, char **argv, int *width, int *height)
{
    const char *env;
    int i;

    *width = FINDER_RES_VGA_W;
    *height = FINDER_RES_VGA_H;
    env = getenv("FINDER_RES");
    if (env != NULL && env[0] != '\0') {
        finder_parse_geometry(env, width, height);
    }
    for (i = 1; i < argc; i++) {
        if (argv[i] != NULL) {
            finder_parse_geometry(argv[i], width, height);
        }
    }
}

static void
fail_gfx(void)
{
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
}

int
main(int argc, char **argv)
{
    GrEvent ev;
    UiState *ui;
    int width, height;

    plat_set_exe(argv[0]);
    if (fs_init() != 0) {
        fprintf(stderr, "ui-gallery: fs_init failed\n");
        return 1;
    }
    pick_mode(argc, argv, &width, &height);
    if (!finder_set_mode(width, height)) {
        plat_shutdown();
        return 1;
    }
    finder_init_input();
    finder_restore_gfx();
#ifdef __XWIN__
    {
        char wt[] = "UI Gallery";
        GrSetWindowTitle(wt);
    }
#endif
    if (!ui_init()) {
        fprintf(stderr, "ui-gallery: ui_init failed (backbuffer)\n");
        ui_shutdown();
        fail_gfx();
        return 1;
    }
    plat_clip_init();

    fprintf(stderr,
            "ui-gallery: Alt opens menus. F1 guide. Ctrl+Q quits.\n");
    menus_init();
    place_icons();
    strcpy(g_status, "Ready");
    open_guide();
    ui_frame();

    ui = ui_get();
    while (!g_quit) {
        if (ui->dirty || ui_is_tracking()) {
            GrEventRead(&ev);
        } else {
            long wake, rep;
            wake = ui_clock_wake_ms();
            rep = ui_scroll_repeat_ms();
            if (rep >= 0 && (long)(rep - wake) < 0) {
                wake = rep;
            }
            ui_wait_event(&ev, wake);
        }
        if (ev.type != GREV_NULL) {
            ui_dispatch(&ev);
        }
        ui_scroll_repeat_tick();
        if (ui->dirty || ui_is_tracking()) {
            ui_frame();
        } else {
            ui_clock_refresh();
        }
    }

    ui_shutdown();
    GrMouseEraseCursor();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
    return 0;
}
