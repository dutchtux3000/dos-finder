#include "shell/desktop_model.h"
#include "res/resources.h"
#include "fileui/fileui.h"
#include "shell/window.h"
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
#include "gallery_fonts.h"

#include "shell/types.h"
#include "shell/app.h"
#include "ui/finderui.h"
#include "fs/fs.h"
#include "platform/perf.h"
#include "platform/plat.h"
#include "platform/plat_input.h"
#include "platform/plat_clip.h"

static int g_drop_kind;
static char g_drop_path[UI_PATH_N];

#define GUIDE_TITLE  "UI Gallery"

enum {
    G_NONE = 0,
    G_ABOUT,
    G_BOOT,
    G_WAIT,
    G_QUIT,
    G_ALERT,
    G_ALERT_LONG,
    G_ERROR,
    G_CONFIRM,
    G_CONFIRM3,
    G_CONFIRM4,
    G_PROMPT,
    G_AUTHENTICATE,
    G_OPTIONAL_PROMPT,
    G_FOCUS,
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
    G_ASSETS,
    G_CONTROLS,
    G_CURSORS,
    G_FONTS,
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
static UiTextField g_doc_field;
static int g_doc_editing = 1;

/* One working example of each application control, in a scrolling window. */
#define CTL_WIN_W      620
#define CTL_WIN_H      420
#define CTL_BOX        UI_CHECKBOX_SIZE
#define CTL_TRACK_W    120
#define CTL_SLIDER_N   8
#define CTL_POP_W      160
#define CTL_POP_ROW    16
#define CTL_POP_N      4
#define CTL_SW         16
#define CTL_SW_GAP     3
#define CTL_PW         28
#define CTL_PH         16
#define CTL_PG         4
#define CTL_PREV       64
#define CTL_BAR        7
#define CTL_SQUARE     44
#define CTL_SCROLL_H   56
#define CTL_MIX_H      120
#define CTL_CONTENT_H  1200
#define CTL_STATUS_DY  28
#define CTL_STATUS_W   48
#define CTL_STATUS_H   12

enum {
    CTL_NONE = 0,
    CTL_CHECK,
    CTL_SLIDER,
    CTL_POP,
    CTL_FIELD,
    CTL_COLOR,
    CTL_PAT,
    CTL_TEST,
    CTL_BUTTON,
    CTL_DEFAULT,
    CTL_MINUS,
    CTL_PLUS,
    CTL_LIST,
    CTL_MEDIA_ON,
    CTL_PREVIOUS,
    CTL_PLAY,
    CTL_STOP,
    CTL_NEXT,
    CTL_BACK,
    CTL_FORWARD,
    CTL_BROWSE,
    CTL_VOLUME,
    CTL_MUTE,
    CTL_LINK,
    CTL_AREA,
    CTL_READONLY,
    CTL_STATUS_BTN
};

static const char *g_ctl_items[CTL_POP_N] = {"Folder", "Document", "Picture",
                                             "Archive"};

static const char *const g_ctl_choices[] = {
    "Folder",      "Document",    "Picture",       "Archive",      "Text",
    "Program",     "Batch file",  "Font",          "Palette",      "Bitmap",
    "JPEG",        "PNG",         "GIF",           "TIFF",         "PCX",
    "Photo CD",    "Wave audio",  "MP3 audio",     "MIDI",         "Tracker module",
    "Audio CD",    "ZIP archive", "Disk image",    "Readme",       "Help topic",
    "License",     "Shortcut",    "Configuration", "Network file", "Printer",
    "Floppy disk", "Hard disk",   "CD-ROM",        "Application",
};
#define CTL_CHOICE_N (sizeof(g_ctl_choices) / sizeof(g_ctl_choices[0]))

static int g_ctl_pop_top;
static int g_ctl_media_on;
static int g_ctl_track;
static int g_ctl_playing;
static int g_ctl_history;
static int g_ctl_volume;
static int g_ctl_mute;
static int g_ctl_number;
static int g_ctl_row;
static int g_ctl_on;
static int g_ctl_value;
static int g_ctl_choice;
static int g_ctl_color;
static int g_ctl_pat;
static int g_ctl_sample;
static long g_ctl_sample_t;
static int g_ctl_sample_x;
static int g_ctl_sample_y;
static int g_ctl_hit;
static int g_ctl_focus;
static int g_ctl_over;
static int g_ctl_pop;
static int g_ctl_hilite;
static int g_ctl_arm;
static int g_ctl_skip;
static char g_ctl_text[UI_FIELD_N];
static UiTextField g_ctl_field;
static UiTextArea g_areas[2];

typedef struct {
    int check_x, check_y, check_w, check_h;
    int box_x, box_y;
    int slide_x, slide_y, slide_w, slide_h;
    int track_x, track_y;
    int list_x, list_y, list_w, list_h;
    int pop_x, pop_y;
    int field_x, field_y, field_w, field_h;
    int field_gx, field_gy, field_gw, field_gh;
    int desk_x, desk_y, desk_w, desk_h;
    int color_x, color_y;
    int pat_x, pat_y;
    int prev_x, prev_y;
    int arrow_x, arrow_y, arrow_w, arrow_h;
    int bar_x, bar_y, bar_h;
    int test_gx, test_gy, test_gw, test_gh;
    int test_x, test_y;
    int buttons_x, buttons_y;
    int step_x, step_y;
    int rows_x, rows_y;
    int media_x, media_y;
    int nav_x, nav_y;
    int volume_x, volume_y;
    int mute_x, mute_y;
    int link_x, link_y;
} CtlLay;

static const char *g_guide_lines[] = {
    "Call each piece from the menus.",
    "Alt opens DF. Up and Down move",
    "the row. Return runs it. Esc",
    "closes a menu.",
    "F1 brings this window back.",
    "Ctrl+Q quits. The info bar and",
    "stderr show the last result.",
    "",
    "Dialogs: information, error,",
    "confirm, three and four buttons,",
    "prompt, and Button focus.",
    "Tab, Right, Down: next.",
    "Left, Up, Shift+Tab: back.",
    "Return uses the ring.",
    "Prompt: Tab moves through the field and buttons.",
    "Button focus: OK, then name.",
    "Disabled item beeps.",
    "",
    "Open, Save, and Pick folder.",
    "Tab walks list and buttons.",
    "Double-click opens a folder.",
    "Select confirms that folder.",
    "Enter on the ring runs it.",
    "Save arrows stay in the name.",
    "",
    "Progress: Discover, Copy, or both.",
    "Esc or Cancel stops the demo.",
    "",
    "Folder, document, and graphics",
    "samples. Drag a title. Zoom,",
    "grow, and scroll a window.",
    "Click in a folder for a marquee.",
    "Document shows the I-beam. Type",
    "there. Backspace deletes.",
    "",
    "Controls: one of each. Scroll",
    "for buttons, stepper, selection",
    "list, and a progress bar.",
    "Media buttons simulate 3 tracks.",
    "Enable media tests dotted marks.",
    "Back/forward simulate 3 pages.",
    "Folder opens the folder picker.",
    "Volume and Mute are local demos.",
    "The link opens this guide.",
    "Icons and Glyphs: both icon sizes,",
    "normal/inverted glyphs and fills.",
    "Cursors: select a pointer, then",
    "move over the preview area.",
    "Fonts: every pc and px face.",
    "Light, bold, and italic appear",
    "when that face has the style.",
    "Scroll for samples and glyphs.",
    "",
    "Folder cap and Window cap open",
    "windows until the error.",
    "",
    "Icons on the right: arrows walk,",
    "Return or double-click reports.",
    "Drag onto Trash, a folder, or",
    "the desktop for the outline.",
    "",
    "DF menu: About, boot screen,",
    "and a held wait cursor.",
    "About has a license button.",
    "",
    "Menu check toggles the mark."};

static const char *g_cells[] = {
    "DOCS",       "README.TXT", "NOTES.TXT", "LETTER.TXT", "ART",     "LOGO.TXT",
    "SKETCH.TXT", "PHOTO.TXT",  "SRC",       "MAIN.C",     "UI.C",    "MAKEFILE",
    "BIN",        "FINDER.EXE", "HELLO.EXE", "TEST.EXE",   "TEMP",    "OLD.TXT",
    "NEW.TXT",    "DATA.TXT",   "MISC",      "ABOUT.TXT",  "LICENSE", "TODO.TXT"};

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
        if (ui->windows[i].in_use && strcmp(ui->windows[i].title, title) == 0) {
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
    idx = app_window_create(kind, title, x, y, w, h);
    if (idx < 0) {
        return -1;
    }
    win = &ui_get()->windows[idx];
    win->draw_content = draw;
    win->event_content = on_event ? on_event : ui_scroll_key;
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
        ui_text_font(&GrFont_PC8x8, cx + 8 - w->scroll_x, y, line, GrBlack(),
                     GrWhite());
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
    idx = open_window(UI_WK_FOLDER, GUIDE_TITLE, 16, UI_MENUBAR_H + 12, 300, 340,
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

    if (ev->type == GREV_KEY) return ui_scroll_key(w, ev);
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        ui = ui_get();
        ui->tracking = UI_TRACK_MARQUEE;
        ui->track_win = win_index(w);
        ui->track_orig_x = (int)ev->p2;
        ui->track_orig_y = (int)ev->p3;
        ui->mouse_x = ui->track_orig_x;
        ui->mouse_y = ui->track_orig_y;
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
    open_window(UI_WK_FOLDER, title, x, y, 300, 220, draw_folder, folder_event,
                16 + 4 * UI_ICON_GRID_W, 16 + 6 * UI_ICON_GRID_H, info);
}

static void
doc_field_rect(const UiWindow *w, int *x, int *y, int *width)
{
    int height;

    ui_window_content_rect(w, x, y, width, &height);
    *x += 8 - w->scroll_x;
    *y += 28 - w->scroll_y;
    *width -= 16;
}

static int
doc_ibeam(UiWindow *w, int x, int y)
{
    int cx, cy, cw, ch, fx, fy, fw;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    doc_field_rect(w, &fx, &fy, &fw);
    return ui_in_rect(x, y, cx, cy, cw, ch) && ui_in_rect(x, y, fx, fy, fw, UI_FIELD_H);
}

static void
draw_doc(UiWindow *w)
{
    int cx, cy, cw, ch, i, y, fx, fy, fw;
    char line[8];

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    ui_text(cx + 8 - w->scroll_x, cy + 8 - w->scroll_y,
            "Tab switches between editing and scrolling.", GrBlack(), GrWhite());
    doc_field_rect(w, &fx, &fy, &fw);
    g_doc_field.focused = g_doc_editing && ui_get()->active_win == win_index(w);
    ui_field_draw(fx, fy, fw, UI_FIELD_H, g_doc, &g_doc_field);
    for (i = 0; i < 18; i++) {
        y = cy + 56 + i * 16 - w->scroll_y;
        sprintf(line, "%02d", i + 1);
        ui_text(cx + 8 - w->scroll_x, y, line, GrBlack(), GrWhite());
        ui_text(cx + 36 - w->scroll_x, y, "sample line for the vertical scrollbar",
                GrBlack(), GrWhite());
    }
}

static int
doc_capture(UiWindow *w, GrEvent *ev)
{
    if (ev->type != GREV_KEY) return 0;
    if (ui_tab_direction(ev)) {
        g_doc_editing = !g_doc_editing;
        if (g_doc_editing) {
            w->scroll_x = w->scroll_y = 0;
        }
    } else if (!g_doc_editing || !ui_field_event(g_doc, &g_doc_field, ev)) {
        return 0;
    }
    ui_invalidate_window(w);
    return 1;
}

static int
doc_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;
    int fx, fy, fw, x, y;

    if (ev->type == GREV_KEY) return !g_doc_editing && ui_scroll_key(w, ev);
    ui = ui_get();
    x = (int)ev->p2;
    y = (int)ev->p3;
    doc_field_rect(w, &fx, &fy, &fw);
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        g_doc_editing = doc_ibeam(w, x, y);
        if (g_doc_editing) {
            ui_field_press(g_doc, &g_doc_field, x, y, ui_field_text_x(fx), ev->time,
                           (ev->kbstat & GRKBS_SHIFT) != 0);
            ui->tracking = UI_TRACK_CARET;
            ui->track_win = win_index(w);
        }
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type == GREV_MMOVE && ui->tracking == UI_TRACK_CARET
        && ui->track_win == win_index(w) && g_doc_editing) {
        ui_field_drag(g_doc, &g_doc_field, x, ui_field_text_x(fx));
        return 1;
    }
    return 0;
}

static void
open_doc(void)
{
    int idx;
    UiWindow *w;

    idx = open_window(UI_WK_DOCUMENT, "Untitled", 120, UI_MENUBAR_H + 36, 300, 200,
                      draw_doc, doc_event, 640, 56 + 18 * 16, NULL);
    if (idx < 0) {
        return;
    }
    w = &ui_get()->windows[idx];
    w->ibeam_at = doc_ibeam;
    w->capture_key = doc_capture;
    g_doc_field.maxlen = sizeof(g_doc) - 1;
}

/* Keep glyph samples in labeled cells, within the scrollable width. */
static const struct {
    const char *name;
    void (*draw)(int x, int y, int invert);
} g_asset_glyphs[] = {{"DF", ui_draw_df_glyph},
                      {"Check", ui_draw_check_glyph},
                      {"Down", ui_draw_down_glyph},
                      {"Submenu", ui_draw_submenu_glyph},
                      {"Folder lock", ui_draw_folder_lock},
                      {"Folder trash", ui_draw_folder_trash},
                      {"Icon lock 16", ui_draw_icon_lock_16},
                      {"Icon lock 32", ui_draw_icon_lock},
                      {"Previous", ui_draw_prev_glyph},
                      {"Play", ui_draw_play_glyph},
                      {"Pause", ui_draw_pause_glyph},
                      {"Stop", ui_draw_stop_glyph},
                      {"Next", ui_draw_next_glyph},
                      {"Help back", ui_draw_help_back_glyph},
                      {"Help forward", ui_draw_help_forward_glyph},
                      {"Move up", ui_draw_move_up_glyph},
                      {"Move down", ui_draw_move_down_glyph},
                      {"Reload", ui_draw_reload_glyph},
                      {"Refresh", ui_draw_refresh_glyph},
                      {"Bookmark", ui_draw_bookmark_empty_glyph},
                      {"Bookmarked", ui_draw_bookmark_glyph},
                      {"Add tab", ui_draw_tab_add_glyph},
                      {"Close tab", ui_draw_tab_close_glyph}};

#define G_ASSET_GLYPH_N ((int)(sizeof(g_asset_glyphs) / sizeof(g_asset_glyphs[0])))
#define G_ASSET_GLYPH_ROWS ((G_ASSET_GLYPH_N + 2) / 3)
#define G_ASSET_ICON_N 32
#define G_ASSET_ICON_ROWS ((G_ASSET_ICON_N + 5) / 6)
#define G_ASSET_W 564
#define G_ASSET_H (228 + G_ASSET_GLYPH_ROWS * 40 + G_ASSET_ICON_ROWS * 78)

static void
draw_assets(UiWindow *w)
{
    int cx, cy, cw, ch, x, y, gx, gy;
    const UiIcon *icons[G_ASSET_ICON_N];
    const char *names[G_ASSET_ICON_N];
    int i;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    x = cx + 12 - w->scroll_x;
    y = cy + 12 - w->scroll_y;

    ui_text(x, y, "Glyphs: normal / inverted", GrBlack(), GrWhite());
    y += 24;
    for (i = 0; i < G_ASSET_GLYPH_N; i++) {
        gx = x + (i % 3) * 180;
        gy = y + (i / 3) * 40;
        ui_text_font(&GrFont_PC8x8, gx, gy, g_asset_glyphs[i].name, GrBlack(),
                     GrWhite());
        g_asset_glyphs[i].draw(gx, gy + 18, 0);
        GrFilledBox(gx + 38, gy + 16, gx + 70, gy + 37, GrBlack());
        g_asset_glyphs[i].draw(gx + 40, gy + 18, 1);
    }
    y += G_ASSET_GLYPH_ROWS * 40 + 12;
    ui_text(x, y, "List sort arrows", GrBlack(), GrWhite());
    ui_draw_list_heading(x, y + 20, x + 120, "Ascending", 1, 0);
    ui_draw_list_heading(x + 132, y + 20, x + 252, "Descending", 1, 1);
    ui_draw_list_heading(x + 264, y + 20, x + 384, "Unsorted", 0, 0);
    y += 44;
    ui_text(x, y, "Labels", GrBlack(), GrWhite());
    ui_draw_label(x + 90, y + 18, "Plain", 0);
    ui_draw_label(x + 180, y + 18, "Selected", 1);

    y += 52;
    ui_text(x, y, "Icons", GrBlack(), GrWhite());
    icons[0] = icon_folder();
    names[0] = "Folder";
    icons[1] = icon_apps();
    names[1] = "Apps";
    icons[2] = icon_program();
    names[2] = "Exe";
    icons[3] = icon_app();
    names[3] = "App";
    icons[4] = icon_document();
    names[4] = "Doc";
    icons[5] = icon_file();
    names[5] = "File";
    icons[6] = icon_image();
    names[6] = "Image";
    icons[7] = icon_zip();
    names[7] = "Zip";
    icons[8] = icon_disk();
    names[8] = "Hard";
    icons[9] = icon_floppy();
    names[9] = "Floppy";
    icons[10] = icon_cdrom();
    names[10] = "CD-ROM";
    icons[11] = icon_track();
    names[11] = "Track";
    icons[12] = icon_trash();
    names[12] = "Trash";
    icons[13] = icon_trash_full();
    names[13] = "Full";
    icons[14] = icon_alert();
    names[14] = "Alert";
    icons[15] = icon_info();
    names[15] = "Info";
    icons[16] = icon_error();
    names[16] = "Error";
    icons[17] = icon_finder();
    names[17] = "Finder";
    icons[18] = icon_sound();
    names[18] = "Sound";
    icons[19] = icon_midi();
    names[19] = "MIDI";
    icons[20] = icon_search();
    names[20] = "Search";
    y += 18;
    for (i = 0; i < 7; i++) {
        icons[21 + i] = icon_settings(i);
    }
    names[21] = "General";
    names[22] = "Apps";
    names[23] = "Screen";
    names[24] = "Mouse";
    names[25] = "Keys";
    names[26] = "Date/Time";
    names[27] = "Network";
    icons[28] = icon_power();
    names[28] = "Computer";
    icons[29] = icon_movie();
    names[29] = "Movie";
    icons[30] = icon_key();
    names[30] = "Key";
    icons[31] = icon_folder();
    names[31] = "Hidden";
    for (i = 0; i < G_ASSET_ICON_N; i++) {
        ui_icon_draw(x + (i % 6) * 88, y + (i / 6) * 78, icons[i], ICON_SIZE, 0,
                     i == 31);
        ui_text_font(&GrFont_PC8x8, x + (i % 6) * 88, y + (i / 6) * 78 + 34, names[i],
                     GrBlack(), GrWhite());
        ui_icon_draw(x + (i % 6) * 88 + 8, y + (i / 6) * 78 + 48, icons[i], ICON_SMALL,
                     0, i == 31);
    }

    y += G_ASSET_ICON_ROWS * 78;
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
open_assets(void)
{
    open_window(UI_WK_FOLDER, "Icons and Glyphs", 48, UI_MENUBAR_H + 28, 520, 340,
                draw_assets, NULL, G_ASSET_W, G_ASSET_H,
                "28 icons in both sizes; glyphs, labels, fills");
}

static void
ctl_lay(const UiWindow *w, CtlLay *L)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cw;
    (void)ch;
    cx -= w->scroll_x;
    cy -= w->scroll_y;

    L->check_x = cx + 12;
    L->check_y = cy + 14;
    L->check_w = 280;
    L->check_h = 80;
    L->box_y = L->check_y + 36;
    L->box_x = L->check_x + 16;

    L->slide_x = cx + 304;
    L->slide_y = cy + 14;
    L->slide_w = 284;
    L->slide_h = 80;
    L->track_x = L->slide_x + 48;
    L->track_y = L->slide_y + 32;

    L->list_x = cx + 12;
    L->list_y = cy + 102;
    L->list_w = 280;
    L->list_h = 76;
    L->pop_x = L->list_x + 16;
    L->pop_y = L->list_y + 28;

    L->field_gx = cx + 304;
    L->field_gy = cy + 102;
    L->field_gw = 284;
    L->field_gh = 76;
    L->field_x = L->field_gx + 16;
    L->field_y = L->field_gy + 30;
    L->field_w = 168;
    L->field_h = UI_FIELD_H;

    L->desk_x = cx + 12;
    L->desk_y = cy + 206;
    L->desk_w = 576;
    L->desk_h = 104;
    L->color_x = L->desk_x + 64;
    L->color_y = L->desk_y + 22;
    L->pat_x = L->color_x;
    L->pat_y = L->desk_y + 56;
    L->prev_x = L->desk_x + L->desk_w - 16 - CTL_PREV;
    L->prev_y = L->desk_y + 22;

    L->arrow_x = cx + 12;
    L->arrow_y = cy + 318;
    L->arrow_w = 250;
    L->arrow_h = 80;
    L->bar_h = CTL_SCROLL_H;
    L->bar_y = L->arrow_y + 8;
    L->bar_x = L->arrow_x + 16;

    L->test_gx = cx + 274;
    L->test_gy = cy + 318;
    L->test_gw = 314;
    L->test_gh = 80;
    L->test_x = L->test_gx + 16;
    L->test_y = L->test_gy + 14;
    L->buttons_x = cx + 28;
    L->buttons_y = cy + 438;
    L->step_x = cx + 324;
    L->step_y = cy + 438;
    L->rows_x = cx + 28;
    L->rows_y = cy + 518;
    L->media_x = cx + 28;
    L->media_y = cy + 662;
    L->nav_x = cx + 28;
    L->nav_y = cy + 762;
    L->volume_x = cx + 60;
    L->volume_y = cy + 854;
    L->mute_x = cx + 44;
    L->mute_y = cy + 1006;
    L->link_x = cx + 320;
    L->link_y = cy + 870;
}

static int
ctl_font8(const char *s)
{
    if (s == NULL) {
        return 0;
    }
    return GrFontStringWidth(&GrFont_PC8x8, s, (int)strlen(s), GR_BYTE_TEXT);
}

static void
ctl_draw_check(int x, int y, int on, int down)
{
    ui_draw_checkbox(x, y, CTL_BOX, on, down);
}

static int
ctl_slider_value(int mx, int track_x)
{
    return (int)ui_slider_value_at(mx - track_x, CTL_TRACK_W, CTL_SLIDER_N, 1);
}

static void
ctl_draw_slider(int x, int y, int value)
{
    ui_draw_slider(x, y, CTL_TRACK_W, 0, value, CTL_SLIDER_N);
}

static void
ctl_draw_preview(int x, int y)
{
    patterns_preview(x + 1, y + 1, x + CTL_PREV - 2, y + CTL_PREV - 2, g_ctl_color,
                     g_ctl_pat);
    ui_fill_white(x + 1, y + 1, x + CTL_PREV - 2, y + CTL_BAR - 1);
    GrLine(x + 1, y + CTL_BAR, x + CTL_PREV - 2, y + CTL_BAR, GrBlack());
    GrBox(x, y, x + CTL_PREV - 1, y + CTL_PREV - 1, GrBlack());
}

static void
ctl_draw_test(const CtlLay *L)
{
    const char *result;
    int tw;
    GrColor fg, bg;

    if (g_ctl_sample == 2) {
        ui_fill_black(L->test_x, L->test_y, L->test_x + CTL_SQUARE - 1,
                      L->test_y + CTL_SQUARE - 1);
        fg = GrWhite();
        bg = GrBlack();
        result = "Double-click";
    } else {
        ui_fill_white(L->test_x, L->test_y, L->test_x + CTL_SQUARE - 1,
                      L->test_y + CTL_SQUARE - 1);
        fg = GrBlack();
        bg = GrWhite();
        result = (g_ctl_sample == 1) ? "Click" : "Click twice";
    }
    GrBox(L->test_x, L->test_y, L->test_x + CTL_SQUARE - 1, L->test_y + CTL_SQUARE - 1,
          GrBlack());
    tw = ctl_font8("Test");
    ui_text_font(&GrFont_PC8x8, L->test_x + (CTL_SQUARE - tw) / 2,
                 L->test_y + (CTL_SQUARE - 8) / 2, "Test", fg, bg);
    ui_text_font(&GrFont_PC8x8, L->test_x + CTL_SQUARE + 10,
                 L->test_y + (CTL_SQUARE - 8) / 2, result, GrBlack(), GrWhite());
}

static int
ctl_pop_count(void)
{
    return g_ctl_pop ? CTL_CHOICE_N : 0;
}

static int
ctl_pop_rect(const CtlLay *L, int *x, int *y, int *pw, int *ph)
{
    UiBox box;
    int rows;

    box.x = L->pop_x;
    box.y = L->pop_y;
    box.w = CTL_POP_W;
    rows = ui_choice_popup_layout(&box, UI_SCREEN_W, UI_SCREEN_H, CTL_POP_ROW,
                                  CTL_CHOICE_N);
    *x = box.x;
    *y = box.y;
    *pw = box.w;
    *ph = box.h;
    return rows;
}

static int
ctl_pop_row(const CtlLay *L, int mx, int my)
{
    UiBox box;
    int rows;

    if (!g_ctl_pop) return -1;
    rows = ctl_pop_rect(L, &box.x, &box.y, &box.w, &box.h);
    return ui_choice_popup_hit(&box, CTL_POP_ROW, CTL_CHOICE_N, g_ctl_pop_top, rows, mx,
                               my);
}

static const char *
choice_label(void *ctx, int index)
{
    (void)ctx;
    return g_ctl_choices[index];
}

static void
ctl_draw_pop(const CtlLay *L)
{
    int x, y, pw, ph, rows;

    if (!g_ctl_pop) return;
    rows = ctl_pop_rect(L, &x, &y, &pw, &ph);
    ui_draw_choice_list(x, y, pw, CTL_POP_ROW, CTL_CHOICE_N, g_ctl_pop_top, rows,
                        g_ctl_choice, g_ctl_hilite, choice_label, NULL);
}

static void
ctl_popup_draw(UiWindow *w)
{
    CtlLay L;

    ctl_lay(w, &L);
    ctl_pop_rect(&L, &w->pop_x, &w->pop_y, &w->pop_w, &w->pop_h);
    ctl_draw_pop(&L);
}

static int
ctl_enabled(int hit)
{
    if (hit == CTL_PREVIOUS) return g_ctl_media_on && g_ctl_track > 0;
    if (hit == CTL_NEXT) return g_ctl_media_on && g_ctl_track < 2;
    if (hit == CTL_PLAY || hit == CTL_STOP) return g_ctl_media_on;
    if (hit == CTL_BACK) return g_ctl_history > 0;
    if (hit == CTL_FORWARD) return g_ctl_history < 2;
    return 1;
}

static void
ctl_glyph_button(int x, int y, int hit, int glyph, int gw, int gh, int focus)
{
    int pressed;

    pressed = ctl_enabled(hit) && g_ctl_hit == hit && g_ctl_over;
    ui_draw_glyph_button(x, y, 32, UI_BTN_H, g_asset_glyphs[glyph].draw, gw, gh,
                         pressed, !ctl_enabled(hit), focus == hit);
}

static UiTabHit g_tab_press;
static int g_tab_selected = 1;

static UiTabs
ctl_tabs(const CtlLay *l)
{
    static const UiTab items[] = {{1, "Protocol"}, {2, "Connection"}, {3, "Dialing"}};

    return (UiTabs){l->media_x, l->volume_y + 209, 420, 120, items,
                    3,          g_tab_selected,    1,   1,   1};
}

static void
ctl_draw_new(const CtlLay *L, int focus)
{
    UiTabs tabs = ctl_tabs(L);
    int pressed;
    char text[64];

    ui_draw_tabs(&tabs, g_tab_press);
    ui_draw_group(L->media_x - 16, L->media_y - 24, 576, 90,
                  "Media buttons (simulation)");
    ctl_glyph_button(L->media_x, L->media_y, CTL_PREVIOUS, 6, ui_prev_glyph_w(),
                     ui_prev_glyph_h(), focus);
    ctl_glyph_button(L->media_x + 44, L->media_y, CTL_PLAY, g_ctl_playing == 1 ? 8 : 7,
                     g_ctl_playing == 1 ? ui_pause_glyph_w() : ui_play_glyph_w(),
                     g_ctl_playing == 1 ? ui_pause_glyph_h() : ui_play_glyph_h(),
                     focus);
    ctl_glyph_button(L->media_x + 88, L->media_y, CTL_STOP, 9, ui_stop_glyph_w(),
                     ui_stop_glyph_h(), focus);
    ctl_glyph_button(L->media_x + 132, L->media_y, CTL_NEXT, 10, ui_next_glyph_w(),
                     ui_next_glyph_h(), focus);
    sprintf(text, "Track %d/3: %s", g_ctl_track + 1,
            g_ctl_playing == 1   ? "Playing"
            : g_ctl_playing == 2 ? "Paused"
                                 : "Stopped");
    ui_text(L->media_x + 184, L->media_y + 3, text, GrBlack(), GrWhite());
    ctl_draw_check(L->media_x, L->media_y + 36, g_ctl_media_on,
                   g_ctl_hit == CTL_MEDIA_ON && g_ctl_over);
    ui_text(L->media_x + 20, L->media_y + 35, "Enable media", GrBlack(), GrWhite());

    ui_draw_group(L->nav_x - 16, L->nav_y - 24, 576, 86,
                  "Navigation and folder button");
    ctl_glyph_button(L->nav_x, L->nav_y, CTL_BACK, 11, ui_help_back_glyph_w(),
                     ui_help_back_glyph_h(), focus);
    ctl_glyph_button(L->nav_x + 44, L->nav_y, CTL_FORWARD, 12,
                     ui_help_forward_glyph_w(), ui_help_forward_glyph_h(), focus);
    sprintf(text, "Page %d/3", g_ctl_history + 1);
    ui_text(L->nav_x + 92, L->nav_y + 3, text, GrBlack(), GrWhite());
    pressed = g_ctl_hit == CTL_BROWSE && g_ctl_over;
    ui_draw_button(L->nav_x + 300, L->nav_y, UI_BTN_H, UI_BTN_H, "", pressed,
                   focus == CTL_BROWSE);
    ui_icon_blit16(L->nav_x + 302, L->nav_y + 2, icon_folder(), pressed);
    ui_text(L->nav_x + 328, L->nav_y + 3, "Browse...", GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, L->nav_x, L->nav_y + 36,
                 "Dotted marks are disabled; browse opens Select.", GrBlack(),
                 GrWhite());

    ui_draw_group(L->check_x, L->volume_y - 16, 280, 204, "Volume (simulation)");
    ui_draw_slider(L->volume_x, L->volume_y, CTL_MIX_H, 1, 31 - g_ctl_volume, 31);
    sprintf(text, "%d / 31", g_ctl_volume);
    ui_text(L->volume_x + 40, L->volume_y + 50, text, GrBlack(), GrWhite());
    ctl_draw_check(L->mute_x, L->mute_y, g_ctl_mute,
                   g_ctl_hit == CTL_MUTE && g_ctl_over);
    ui_text(L->mute_x + 20, L->mute_y - 1, "Mute", GrBlack(), GrWhite());

    ui_draw_group(L->field_gx, L->volume_y - 16, 284, 100, "Link");
    ui_text(L->link_x, L->link_y, "Open gallery guide", GrBlack(), GrWhite());
    GrLine(L->link_x, L->link_y + 14,
           L->link_x + ui_text_width("Open gallery guide") - 1, L->link_y + 14,
           GrBlack());
    ui_text_font(&GrFont_PC8x8, L->link_x, L->link_y + 28,
                 "Point for hand; click to open.", GrBlack(), GrWhite());

    ui_draw_group(L->field_gx, L->volume_y + 104, 284, 84, "Disabled pulldown");
    ui_draw_popup_disabled(L->link_x, L->volume_y + 128, CTL_POP_W, UI_BTN_H,
                           "No items");
}

static UiBox
ctl_area_box(const UiWindow *w, int i)
{
    UiBox box = {0};
    int width, height;

    ui_window_content_rect(w, &box.x, &box.y, &width, &height);
    box.x += 24 + i * 292 - w->scroll_x;
    box.y += 1128 - w->scroll_y;
    box.w = 256;
    box.h = 48;
    return box;
}

static void
draw_controls(UiWindow *w)
{
    CtlLay L;
    char num[8];
    int i, tw, focus;

    ctl_lay(w, &L);
    focus = ui_get()->active_win == win_index(w) ? g_ctl_focus : CTL_NONE;
    g_ctl_field.focused = focus == CTL_FIELD;
    ui_draw_group(L.check_x, L.check_y, L.check_w, L.check_h, "Checkbox");
    ui_draw_group(L.slide_x, L.slide_y, L.slide_w, L.slide_h, "Slider and progress");
    ui_draw_group(L.list_x, L.list_y, L.list_w, L.list_h, "Pulldown");
    ui_draw_group(L.field_gx, L.field_gy, L.field_gw, L.field_gh, "Field");
    ui_draw_group(L.desk_x, L.desk_y, L.desk_w, L.desk_h, "Desktop");
    ui_draw_group(L.arrow_x, L.arrow_y, L.arrow_w, L.arrow_h, "Scrollbar");
    ui_draw_group(L.test_gx, L.test_gy, L.test_gw, L.test_gh, "Double-click");

    ctl_draw_check(L.box_x, L.box_y, g_ctl_on, g_ctl_hit == CTL_CHECK && g_ctl_over);
    ui_text(L.box_x + CTL_BOX + 6, L.box_y - 1, "Checkbox", GrBlack(), GrWhite());

    ui_text_font(&GrFont_PC8x8, L.track_x - 16, L.track_y + 6, "0", GrBlack(),
                 GrWhite());
    ctl_draw_slider(L.track_x, L.track_y, g_ctl_value);
    ui_text_font(&GrFont_PC8x8, L.track_x + CTL_TRACK_W + 8, L.track_y + 6, "8",
                 GrBlack(), GrWhite());
    sprintf(num, "%d", g_ctl_value);
    ui_text(L.track_x + CTL_TRACK_W + 28, L.track_y + 2, num, GrBlack(), GrWhite());

    GrBox(L.track_x, L.track_y + 26, L.track_x + CTL_TRACK_W - 1, L.track_y + 39,
          GrBlack());
    if (g_ctl_value > 0) {
        ui_fill_black(L.track_x + 2, L.track_y + 28,
                      L.track_x + 1 + g_ctl_value * (CTL_TRACK_W - 4) / CTL_SLIDER_N,
                      L.track_y + 37);
    }
    ui_text_font(&GrFont_PC8x8, L.track_x + CTL_TRACK_W + 12, L.track_y + 29,
                 "Progress", GrBlack(), GrWhite());

    if (!g_ctl_pop) {
        ui_draw_popup(L.pop_x, L.pop_y, CTL_POP_W, UI_BTN_H,
                      g_ctl_choices[g_ctl_choice], 0, focus == CTL_POP);
    }
    ui_field_draw(L.field_x, L.field_y, L.field_w, L.field_h, g_ctl_text, &g_ctl_field);

    ui_text(L.desk_x + 6, L.color_y + 1, "Color", GrBlack(), GrWhite());
    for (i = 0; i < 16; i++) {
        ui_draw_swatch(L.color_x + i * (CTL_SW + CTL_SW_GAP), L.color_y, CTL_SW, CTL_SW,
                       i, -1, i == g_ctl_color, focus == CTL_COLOR && i == g_ctl_color);
    }
    ui_text(L.desk_x + 6, L.pat_y + 1, "Pattern", GrBlack(), GrWhite());
    for (i = 0; i < UI_DESK_PATTERNS; i++) {
        ui_draw_swatch(L.pat_x + i * (CTL_PW + CTL_PG), L.pat_y, CTL_PW, CTL_PH,
                       g_ctl_color, i, i == g_ctl_pat,
                       focus == CTL_PAT && i == g_ctl_pat);
    }
    tw = ctl_font8("Preview");
    ui_text_font(&GrFont_PC8x8, L.prev_x + (CTL_PREV - tw) / 2, L.prev_y - 12,
                 "Preview", GrBlack(), GrWhite());
    ctl_draw_preview(L.prev_x, L.prev_y);

    ui_draw_vscroll(L.bar_x, L.bar_y, L.bar_h, 12, 40, 120, 0);
    ui_text(L.bar_x + 28, L.bar_y + 12, "Scrollbar", GrBlack(), GrWhite());
    ui_draw_group(L.check_x, L.buttons_y - 20, 280, 72, "Buttons");
    ui_draw_button(L.buttons_x, L.buttons_y, 96, UI_BTN_H, "Button",
                   g_ctl_hit == CTL_BUTTON && g_ctl_over, focus == CTL_BUTTON);
    ui_draw_button(L.buttons_x + 124, L.buttons_y, 96, UI_BTN_H, "Default",
                   g_ctl_hit == CTL_DEFAULT && g_ctl_over, focus == CTL_DEFAULT);
    ui_draw_button_font(L.buttons_x, L.buttons_y + CTL_STATUS_DY, CTL_STATUS_W,
                        CTL_STATUS_H, "Next", g_ctl_hit == CTL_STATUS_BTN && g_ctl_over,
                        focus == CTL_STATUS_BTN, &GrFont_PC6x8);
    ui_draw_button_font_disabled(L.buttons_x + CTL_STATUS_W + 8,
                                 L.buttons_y + CTL_STATUS_DY, 28, CTL_STATUS_H, "KB",
                                 &GrFont_PC6x8);
    ui_draw_group(L.field_gx, L.step_y - 20, 284, 72, "Number stepper");
    ui_draw_button(L.step_x, L.step_y, 24, UI_BTN_H, "-",
                   g_ctl_hit == CTL_MINUS && g_ctl_over, focus == CTL_MINUS);
    sprintf(num, "%d", g_ctl_number);
    ui_text(L.step_x + 40, L.step_y + 3, num, GrBlack(), GrWhite());
    ui_draw_button(L.step_x + 80, L.step_y, 24, UI_BTN_H, "+",
                   g_ctl_hit == CTL_PLUS && g_ctl_over, focus == CTL_PLUS);
    ui_draw_group(L.check_x, L.rows_y - 20, 280, 110, "Selection list");
    GrBox(L.rows_x - 1, L.rows_y - 1, L.rows_x + 239, L.rows_y + 64, GrBlack());
    for (i = 0; i < CTL_POP_N; i++) {
        if (i == g_ctl_row) {
            ui_fill_black(L.rows_x, L.rows_y + i * 16, L.rows_x + 238,
                          L.rows_y + i * 16 + 15);
        }
        ui_text(L.rows_x + 4, L.rows_y + i * 16 + 1, g_ctl_items[i],
                i == g_ctl_row ? GrWhite() : GrBlack(),
                i == g_ctl_row ? GrBlack() : GrWhite());
    }
    ctl_draw_test(&L);
    ctl_draw_new(&L, focus);
    for (i = 0; i < 2; i++) {
        UiBox box = ctl_area_box(w, i);

        ui_draw_group(box.x - 12, box.y - 16, 280, 76,
                      i ? "Read-only text" : "Multiline text");
        ui_area_draw(&g_areas[i], box, focus == CTL_AREA + i);
    }
    if (focus == CTL_CHECK) {
        ui_draw_focus_outline(L.box_x, L.box_y, CTL_BOX, CTL_BOX, UI_DEFAULT_RING);
    }
    if (focus == CTL_SLIDER) {
        ui_draw_focus_outline(L.track_x, L.track_y, CTL_TRACK_W, 20, UI_DEFAULT_RING);
    }
    if (focus == CTL_MEDIA_ON) {
        ui_draw_focus_outline(L.media_x, L.media_y + 36, CTL_BOX, CTL_BOX,
                              UI_DEFAULT_RING);
    }
    if (focus == CTL_VOLUME) {
        ui_draw_focus_outline(L.volume_x, L.volume_y, 20, CTL_MIX_H, UI_DEFAULT_RING);
    }
    if (focus == CTL_MUTE) {
        ui_draw_focus_outline(L.mute_x, L.mute_y, CTL_BOX, CTL_BOX, UI_DEFAULT_RING);
    }
    if (focus == CTL_LINK) {
        ui_draw_focus_outline(L.link_x, L.link_y, ui_text_width("Open gallery guide"),
                              16, 2);
    }
}

static void
ctl_pop_close(UiWindow *w)
{
    g_ctl_pop = 0;
    g_ctl_hilite = -1;
    g_ctl_arm = 0;
    g_ctl_skip = 0;
    if (w != NULL) {
        w->pop_open = 0;
        w->pop_w = 0;
    }
    ui_mark_dirty();
}

static void
ctl_pop_dismiss(UiWindow *w)
{
    ctl_pop_close(w);
}

static int g_ctl_blink_row;
static UiWindow *g_ctl_blink_win;

static void
ctl_blink_paint(int inverted, void *ctx)
{
    CtlLay L;
    int x, y, pw, ph;

    (void)ctx;
    g_ctl_hilite = inverted ? g_ctl_blink_row : -1;
    if (g_ctl_blink_win == NULL) {
        ui_mark_dirty();
        return;
    }
    ctl_lay(g_ctl_blink_win, &L);
    ctl_pop_rect(&L, &x, &y, &pw, &ph);
    ui_invalidate(x, y, pw + UI_SHADOW, ph + UI_SHADOW);
}

static void
ctl_choose(UiWindow *w, int row)
{
    char buf[48];

    if (row < 0 || row >= (int)CTL_CHOICE_N) {
        ctl_pop_close(w);
        return;
    }
    g_ctl_blink_row = row;
    g_ctl_blink_win = w;
    g_ctl_hilite = row;
    ui_choice_blink(ctl_blink_paint, NULL);
    g_ctl_choice = row;
    ctl_pop_close(w);
    sprintf(buf, "list %s", g_ctl_choices[row]);
    note(buf);
}

static void
ctl_open_pop(UiWindow *w, int opening_press)
{
    UiState *ui;
    CtlLay L;
    int rows;

    g_ctl_pop = 1;
    g_ctl_pop_top = 0;
    g_ctl_hilite = -1;
    g_ctl_arm = g_ctl_skip = opening_press;
    g_ctl_hit = CTL_NONE;
    g_ctl_over = 0;
    if (w != NULL) {
        w->pop_open = 1;
        w->pop_dismiss = ctl_pop_dismiss;
        ctl_lay(w, &L);
        rows = ctl_pop_rect(&L, &w->pop_x, &w->pop_y, &w->pop_w, &w->pop_h);
        ui_choice_popup_reveal(g_ctl_choice, rows, &g_ctl_pop_top);
    }
    ui = ui_get();
    if (opening_press) {
        ui->tracking = UI_TRACK_BTN;
        ui->track_win = win_index(w);
    }
    ui_mark_dirty();
}

static void
ctl_blur_field(void)
{
    if (!g_ctl_field.focused) {
        return;
    }
    g_ctl_field.focused = 0;
    note_path("field", 1, g_ctl_text);
}

static int
ctl_hit(const CtlLay *L, int mx, int my, int *idx)
{
    int i, x, lw;

    *idx = 0;
    lw = ui_text_width("Checkbox");
    if (ui_in_rect(mx, my, L->box_x - 2, L->box_y - 2, CTL_BOX + 8 + lw, 18)) {
        return CTL_CHECK;
    }
    if (ui_in_rect(mx, my, L->track_x, L->track_y, CTL_TRACK_W, 20)) {
        return CTL_SLIDER;
    }
    if (ui_in_rect(mx, my, L->pop_x, L->pop_y, CTL_POP_W, UI_BTN_H)) {
        return CTL_POP;
    }
    if (ui_in_rect(mx, my, L->field_x, L->field_y, L->field_w, L->field_h)) {
        return CTL_FIELD;
    }
    for (i = 0; i < 16; i++) {
        x = L->color_x + i * (CTL_SW + CTL_SW_GAP);
        if (ui_in_rect(mx, my, x, L->color_y, CTL_SW, CTL_SW)) {
            *idx = i;
            return CTL_COLOR;
        }
    }
    for (i = 0; i < UI_DESK_PATTERNS; i++) {
        x = L->pat_x + i * (CTL_PW + CTL_PG);
        if (ui_in_rect(mx, my, x, L->pat_y, CTL_PW, CTL_PH)) {
            *idx = i;
            return CTL_PAT;
        }
    }
    if (ui_in_rect(mx, my, L->test_x, L->test_y, CTL_SQUARE, CTL_SQUARE)) {
        return CTL_TEST;
    }
    if (ui_in_rect(mx, my, L->buttons_x, L->buttons_y, 96, UI_BTN_H)) {
        return CTL_BUTTON;
    }
    if (ui_in_rect(mx, my, L->buttons_x + 124, L->buttons_y, 96, UI_BTN_H)) {
        return CTL_DEFAULT;
    }
    if (ui_in_rect(mx, my, L->buttons_x, L->buttons_y + CTL_STATUS_DY, CTL_STATUS_W,
                   CTL_STATUS_H)) {
        return CTL_STATUS_BTN;
    }
    if (ui_in_rect(mx, my, L->step_x, L->step_y, 24, UI_BTN_H)) {
        return CTL_MINUS;
    }
    if (ui_in_rect(mx, my, L->step_x + 80, L->step_y, 24, UI_BTN_H)) {
        return CTL_PLUS;
    }
    if (ui_in_rect(mx, my, L->rows_x, L->rows_y, 239, 64)) {
        *idx = (my - L->rows_y) / 16;
        return CTL_LIST;
    }
    if (ui_in_rect(mx, my, L->media_x, L->media_y + 34, 116, 18)) return CTL_MEDIA_ON;
    for (i = 0; i < 4; i++) {
        if (ui_in_rect(mx, my, L->media_x + i * 44, L->media_y, 32, UI_BTN_H)) {
            return CTL_PREVIOUS + i;
        }
    }
    if (ui_in_rect(mx, my, L->nav_x, L->nav_y, 32, UI_BTN_H)) return CTL_BACK;
    if (ui_in_rect(mx, my, L->nav_x + 44, L->nav_y, 32, UI_BTN_H)) return CTL_FORWARD;
    if (ui_in_rect(mx, my, L->nav_x + 300, L->nav_y, UI_BTN_H, UI_BTN_H)) {
        return CTL_BROWSE;
    }
    if (ui_in_rect(mx, my, L->volume_x, L->volume_y, 20, CTL_MIX_H)) return CTL_VOLUME;
    if (ui_in_rect(mx, my, L->mute_x, L->mute_y - 2, 70, 18)) return CTL_MUTE;
    if (ui_in_rect(mx, my, L->link_x, L->link_y, ui_text_width("Open gallery guide"),
                   16)) {
        return CTL_LINK;
    }
    return CTL_NONE;
}

static void
ctl_track(UiWindow *w)
{
    UiState *ui;

    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = win_index(w);
}

static void
ctl_sample(int mx, int my, long t)
{
    int dx, dy;
    long dt;
    char buf[32];

    dx = mx - g_ctl_sample_x;
    dy = my - g_ctl_sample_y;
    dt = t - g_ctl_sample_t;
    if (g_ctl_sample_t != 0 && dt >= 0 && dt < (long)ui_dblclick_ms() && dx < 4
        && dx > -4 && dy < 4 && dy > -4) {
        g_ctl_sample = 2;
        sprintf(buf, "double-click");
    } else {
        g_ctl_sample = 1;
        sprintf(buf, "click");
    }
    g_ctl_sample_t = t;
    g_ctl_sample_x = mx;
    g_ctl_sample_y = my;
    note(buf);
}

static int
ctl_pop_key(UiWindow *w, long k)
{
    CtlLay L;
    UiBox box;
    int rows, n, previous = g_ctl_hilite;

    g_ctl_arm = 0;
    g_ctl_skip = 0;
    n = ctl_pop_count();
    if (k == GrKey_Escape || k == 27) {
        ctl_pop_close(w);
        return 1;
    }
    if (ui_choice_navigate(k, n, &g_ctl_hilite)) {
        if (previous != g_ctl_hilite) {
            ctl_lay(w, &L);
            rows = ctl_pop_rect(&L, &box.x, &box.y, &box.w, &box.h);
            ui_choice_popup_reveal(g_ctl_hilite, rows, &g_ctl_pop_top);
            ui_mark_dirty();
        }
        return 1;
    }
    if (k == GrKey_Return || k == '\n' || k == '\r') {
        if (g_ctl_hilite >= 0) {
            ctl_choose(w, g_ctl_hilite);
        }
        return 1;
    }
    return 1;
}

static void
ctl_volume_move(const CtlLay *L, int my)
{
    g_ctl_volume = 31 - (int)ui_slider_value_at(my - L->volume_y, CTL_MIX_H, 31, 1);
}

static UiCursorKind
controls_cursor(UiWindow *w, int x, int y)
{
    CtlLay L;
    int idx, cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (w->pop_open || !ui_in_rect(x, y, cx, cy, cw, ch)) return UI_CUR_NORMAL;
    ctl_lay(w, &L);
    if (ui_area_ibeam(&g_areas[0], ctl_area_box(w, 0), x, y)) return UI_CUR_IBEAM;
    if (ctl_hit(&L, x, y, &idx) == CTL_LINK) return UI_CUR_HAND;
    if (ui_in_rect(x, y, L.field_x, L.field_y, L.field_w, L.field_h)) {
        return UI_CUR_IBEAM;
    }
    return UI_CUR_NORMAL;
}

static void
ctl_press(UiWindow *w, int mx, int my, long t, int shift)
{
    CtlLay L;
    UiBox box;
    int idx, hit, row, rows;

    ctl_lay(w, &L);
    if (g_ctl_pop) {
        row = ctl_pop_row(&L, mx, my);
        rows = ctl_pop_rect(&L, &box.x, &box.y, &box.w, &box.h);
        if (ui_choice_popup_scroll(row, CTL_CHOICE_N, rows, &g_ctl_pop_top)) {
            g_ctl_hilite = -1;
            ui_popup_invalidate(w);
            return;
        }
        if (row >= 0) {
            g_ctl_hilite = row;
            g_ctl_arm = 1;
            g_ctl_skip = 0;
            g_ctl_hit = CTL_NONE;
            ctl_track(w);
            ui_mark_dirty();
            return;
        }
        ctl_pop_close(w);
        return;
    }

    {
        UiTabs tabs = ctl_tabs(&L);

        g_tab_press = ui_tabs_hit(&tabs, mx, my);
        if (g_tab_press.part) {
            ctl_blur_field();
            ctl_track(w);
            ui_mark_dirty();
            return;
        }
    }
    hit = ctl_hit(&L, mx, my, &idx);
    if (hit != CTL_FIELD) {
        ctl_blur_field();
    }
    if (hit == CTL_NONE || !ctl_enabled(hit)) {
        ui_mark_dirty();
        return;
    }
    g_ctl_focus = hit;
    if (hit == CTL_POP) {
        ctl_open_pop(w, 1);
        return;
    }

    g_ctl_hit = hit;
    g_ctl_over = 1;
    ctl_track(w);
    if (hit == CTL_VOLUME) {
        ctl_volume_move(&L, my);
    } else if (hit == CTL_LIST) {
        g_ctl_row = idx;
    } else if (hit == CTL_COLOR) {
        g_ctl_color = idx;
    } else if (hit == CTL_PAT) {
        g_ctl_pat = idx;
    } else if (hit == CTL_SLIDER) {
        g_ctl_value = ctl_slider_value(mx, L.track_x);
    } else if (hit == CTL_TEST) {
        ctl_sample(mx, my, t);
    } else if (hit == CTL_FIELD) {
        ui_field_press(g_ctl_text, &g_ctl_field, mx, my, ui_field_text_x(L.field_x), t,
                       shift);
    }
    ui_mark_dirty();
}

static void
ctl_move(UiWindow *w, int mx, int my)
{
    CtlLay L;
    int row;

    ctl_lay(w, &L);
    if (g_ctl_pop) {
        row = ctl_pop_row(&L, mx, my);
        if (row < 0
            || (g_ctl_skip
                && (row == g_ctl_pop_top
                    || ui_in_rect(mx, my, L.pop_x, L.pop_y, CTL_POP_W, UI_BTN_H)))) {
            row = -1;
        }
        if (row != g_ctl_hilite) {
            g_ctl_hilite = row;
            ui_mark_dirty();
        }
        return;
    }
    if (g_ctl_hit == CTL_VOLUME) {
        ctl_volume_move(&L, my);
        ui_mark_dirty();
        return;
    }
    if (g_ctl_hit == CTL_SLIDER) {
        g_ctl_value = ctl_slider_value(mx, L.track_x);
        ui_mark_dirty();
        return;
    }
    if (g_ctl_hit == CTL_CHECK || g_ctl_hit == CTL_BUTTON || g_ctl_hit == CTL_DEFAULT
        || g_ctl_hit == CTL_MINUS || g_ctl_hit == CTL_PLUS
        || g_ctl_hit >= CTL_MEDIA_ON) {
        g_ctl_over = ctl_hit(&L, mx, my, &row) == g_ctl_hit;
        ui_mark_dirty();
        return;
    }
    if (g_ctl_hit == CTL_FIELD) {
        ui_field_drag(g_ctl_text, &g_ctl_field, mx, ui_field_text_x(L.field_x));
    }
}

static void
ctl_activate(int hit)
{
    char folder[260];

    if (hit >= CTL_MEDIA_ON && ctl_enabled(hit)) {
        switch (hit) {
        case CTL_MEDIA_ON:
            g_ctl_media_on = !g_ctl_media_on;
            g_ctl_playing = 0;
            break;
        case CTL_PREVIOUS:
            g_ctl_track--;
            break;
        case CTL_NEXT:
            g_ctl_track++;
            break;
        case CTL_PLAY:
            g_ctl_playing = g_ctl_playing == 1 ? 2 : 1;
            break;
        case CTL_STOP:
            g_ctl_playing = 0;
            break;
        case CTL_BACK:
            g_ctl_history--;
            break;
        case CTL_FORWARD:
            g_ctl_history++;
            break;
        case CTL_MUTE:
            g_ctl_mute = !g_ctl_mute;
            break;
        case CTL_LINK:
            open_guide();
            break;
        case CTL_STATUS_BTN:
            note("status button");
            break;
        case CTL_BROWSE:
            if (fileui_pick_folder_at("C:/", folder, sizeof(folder))) {
                note_path("folder", 1, folder);
            }
            break;
        default:
            break;
        }
    } else if (hit >= CTL_BUTTON && hit <= CTL_PLUS) {
        if (hit == CTL_MINUS && g_ctl_number > 0) {
            g_ctl_number--;
        } else if (hit == CTL_PLUS && g_ctl_number < 99) {
            g_ctl_number++;
        }
        note(hit == CTL_DEFAULT ? "default button" : "button");
    } else if (hit == CTL_CHECK) {
        g_ctl_on = !g_ctl_on;
        note(g_ctl_on ? "check on" : "check off");
    }
}

static void
ctl_release(UiWindow *w, int mx, int my)
{
    CtlLay L;
    int row, on_btn, hit;
    char buf[32];

    ctl_lay(w, &L);
    if (g_tab_press.part) {
        UiTabs tabs = ctl_tabs(&L);
        UiTabHit tab = ui_tabs_release(&tabs, &g_tab_press, mx, my);

        if (tab.part == UI_TAB_SELECT) {
            g_tab_selected = tab.id;
        } else if (tab.part) {
            note(tab.part == UI_TAB_ADD ? "Add tab" : "Close tab");
        }
        ui_mark_dirty();
        return;
    }
    if (g_ctl_pop && g_ctl_arm) {
        row = ctl_pop_row(&L, mx, my);
        on_btn = ui_in_rect(mx, my, L.pop_x, L.pop_y, CTL_POP_W, UI_BTN_H);
        g_ctl_arm = 0;
        row =
            ui_choice_release(row < 0 ? row : row - g_ctl_pop_top, g_ctl_skip, on_btn);
        g_ctl_skip = 0;
        if (row >= 0) {
            ctl_choose(w, row + g_ctl_pop_top);
        } else if (row != UI_CHOICE_KEEP) {
            ctl_pop_close(w);
        }
        g_ctl_hit = CTL_NONE;
        g_ctl_over = 0;
        ui_mark_dirty();
        return;
    }

    hit = g_ctl_hit;
    g_ctl_hit = CTL_NONE;
    g_ctl_over = 0;
    if (ctl_hit(&L, mx, my, &row) == hit) {
        ctl_activate(hit);
    }
    if (hit == CTL_SLIDER) {
        sprintf(buf, "slider %d", g_ctl_value);
        note(buf);
    } else if (hit == CTL_COLOR) {
        sprintf(buf, "color %d", g_ctl_color);
        note(buf);
    } else if (hit == CTL_PAT) {
        sprintf(buf, "pattern %d", g_ctl_pat);
        note(buf);
    }
    ui_mark_dirty();
}

static void
ctl_reveal_focus(UiWindow *w)
{
    CtlLay L;
    int cx, cy, cw, ch, x, y, width, h;

    ctl_lay(w, &L);
    width = h = UI_BTN_H;
    switch (g_ctl_focus) {
    case CTL_AREA:
    case CTL_READONLY: {
        UiBox b = ctl_area_box(w, g_ctl_focus - CTL_AREA);

        x = b.x;
        y = b.y;
        width = b.w;
        h = b.h;
        break;
    }
    case CTL_CHECK:
        x = L.box_x;
        y = L.box_y;
        width = 90;
        break;
    case CTL_SLIDER:
        x = L.track_x;
        y = L.track_y;
        width = CTL_TRACK_W;
        break;
    case CTL_POP:
        x = L.pop_x;
        y = L.pop_y;
        width = CTL_POP_W;
        break;
    case CTL_FIELD:
        x = L.field_x;
        y = L.field_y;
        width = L.field_w;
        break;
    case CTL_COLOR:
        x = L.color_x + g_ctl_color * (CTL_SW + CTL_SW_GAP);
        y = L.color_y;
        break;
    case CTL_PAT:
        x = L.pat_x + g_ctl_pat * (CTL_PW + CTL_PG);
        y = L.pat_y;
        break;
    case CTL_BUTTON:
    case CTL_DEFAULT:
        x = L.buttons_x + (g_ctl_focus == CTL_DEFAULT ? 124 : 0);
        y = L.buttons_y;
        width = 96;
        break;
    case CTL_STATUS_BTN:
        x = L.buttons_x;
        y = L.buttons_y + CTL_STATUS_DY;
        width = CTL_STATUS_W;
        h = CTL_STATUS_H;
        break;
    case CTL_MINUS:
    case CTL_PLUS:
        x = L.step_x + (g_ctl_focus == CTL_PLUS ? 80 : 0);
        y = L.step_y;
        break;
    case CTL_LIST:
        x = L.rows_x;
        y = L.rows_y;
        width = 239;
        h = 64;
        break;
    case CTL_PREVIOUS:
    case CTL_PLAY:
    case CTL_STOP:
    case CTL_NEXT:
        x = L.media_x + (g_ctl_focus - CTL_PREVIOUS) * 44;
        y = L.media_y;
        width = 32;
        break;
    case CTL_MEDIA_ON:
        x = L.media_x;
        y = L.media_y + 34;
        width = 116;
        break;
    case CTL_BACK:
    case CTL_FORWARD:
        x = L.nav_x + (g_ctl_focus == CTL_FORWARD ? 44 : 0);
        y = L.nav_y;
        width = 32;
        break;
    case CTL_BROWSE:
        x = L.nav_x + 300;
        y = L.nav_y;
        break;
    case CTL_VOLUME:
        x = L.volume_x;
        y = L.volume_y;
        h = CTL_MIX_H;
        break;
    case CTL_MUTE:
        x = L.mute_x;
        y = L.mute_y;
        width = 70;
        break;
    case CTL_LINK:
        x = L.link_x;
        y = L.link_y;
        width = ui_text_width("Open gallery guide");
        break;
    default:
        return;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (x - UI_DEFAULT_RING < cx) {
        w->scroll_x += x - UI_DEFAULT_RING - cx;
    } else if (x + width + UI_DEFAULT_RING > cx + cw) {
        w->scroll_x += x + width + UI_DEFAULT_RING - cx - cw;
    }
    if (y - UI_DEFAULT_RING < cy) {
        w->scroll_y += y - UI_DEFAULT_RING - cy;
    } else if (y + h + UI_DEFAULT_RING > cy + ch) {
        w->scroll_y += y + h + UI_DEFAULT_RING - cy - ch;
    }
    w->scroll_x =
        plat_clamp_int(w->scroll_x, 0, w->content_w > cw ? w->content_w - cw : 0);
    w->scroll_y =
        plat_clamp_int(w->scroll_y, 0, w->content_h > ch ? w->content_h - ch : 0);
}

static int
controls_event(UiWindow *w, GrEvent *ev)
{
    static const int candidates[] = {
        CTL_CHECK,  CTL_SLIDER,   CTL_POP,      CTL_FIELD,      CTL_COLOR,
        CTL_PAT,    CTL_BUTTON,   CTL_DEFAULT,  CTL_STATUS_BTN, CTL_MINUS,
        CTL_PLUS,   CTL_LIST,     CTL_PREVIOUS, CTL_PLAY,       CTL_STOP,
        CTL_NEXT,   CTL_MEDIA_ON, CTL_BACK,     CTL_FORWARD,    CTL_BROWSE,
        CTL_VOLUME, CTL_MUTE,     CTL_LINK,     CTL_AREA,       CTL_READONLY};
    int order[sizeof(candidates) / sizeof(candidates[0])];
    int i, n, step;
    long key;
    unsigned long value;

    if (ev->type == GREV_KEY) {
        key = ev->p1;
        if (g_ctl_pop) {
            ctl_pop_key(w, key);
            return 1;
        }
        step = ui_tab_direction(ev);
        if (step != 0) {
            n = 0;
            for (i = 0; i < (int)(sizeof(candidates) / sizeof(candidates[0])); i++) {
                if (ctl_enabled(candidates[i])) {
                    order[n++] = candidates[i];
                }
            }
            g_ctl_focus = ui_focus_next(order, n, g_ctl_focus, step);
            g_ctl_field.focused = g_ctl_focus == CTL_FIELD;
            ctl_reveal_focus(w);
        } else if (g_ctl_focus == CTL_AREA || g_ctl_focus == CTL_READONLY) {
            i = g_ctl_focus - CTL_AREA;
            if (!ui_area_event(&g_areas[i], ctl_area_box(w, i), ev)) return 0;
        } else if (g_ctl_field.focused) {
            if (key == GrKey_Escape || key == 27) {
                ctl_blur_field();
            } else if (!ui_field_event(g_ctl_text, &g_ctl_field, ev)) {
                return 0;
            }
        } else if (g_ctl_focus == CTL_SLIDER) {
            value = g_ctl_value;
            if (!ui_slider_key(key, CTL_SLIDER_N, 1, &value)) return 0;
            g_ctl_value = (int)value;
        } else if (g_ctl_focus == CTL_VOLUME) {
            value = g_ctl_volume;
            if (key == GrKey_Up) {
                key = GrKey_Right;
            }
            if (key == GrKey_Down) {
                key = GrKey_Left;
            }
            if (!ui_slider_key(key, 31, 1, &value)) return 0;
            g_ctl_volume = (int)value;
        } else if (g_ctl_focus == CTL_LIST) {
            if (!ui_choice_navigate(key, CTL_POP_N, &g_ctl_row)) return 0;
        } else if (g_ctl_focus == CTL_COLOR || g_ctl_focus == CTL_PAT) {
            int *index = g_ctl_focus == CTL_COLOR ? &g_ctl_color : &g_ctl_pat;
            int count = g_ctl_focus == CTL_COLOR ? 16 : UI_DESK_PATTERNS;
            if (!ui_swatch_key(key, count, index)) return 0;
            ctl_reveal_focus(w);
        } else if (key == GrKey_Return || key == '\r' || key == ' ') {
            if (g_ctl_focus == CTL_POP) {
                ctl_open_pop(w, 0);
            } else {
                ctl_activate(g_ctl_focus);
            }
        } else {
            return 0;
        }
        ui_invalidate_window(w);
        return 1;
    }
    for (i = 0; !g_ctl_pop && i < 2; i++) {
        if (ui_area_event(&g_areas[i], ctl_area_box(w, i), ev)) {
            g_ctl_field.focused = 0;
            g_ctl_focus = CTL_AREA + i;
            if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) ctl_track(w);
            ui_invalidate_window(w);
            return 1;
        }
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        ctl_press(w, (int)ev->p2, (int)ev->p3, ev->time,
                  (ev->kbstat & GRKBS_SHIFT) != 0);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        ctl_release(w, (int)ev->p2, (int)ev->p3);
        return 1;
    }
    if (ev->type == GREV_MMOVE) {
        ctl_move(w, (int)ev->p2, (int)ev->p3);
        return 1;
    }
    return 0;
}

static int
controls_capture(UiWindow *w, GrEvent *ev)
{
    if (g_ctl_pop) return controls_event(w, ev);
    if (!g_ctl_field.focused && g_ctl_focus != CTL_AREA && g_ctl_focus != CTL_READONLY
        && (ev->kbstat & (GRKBS_CTRL | GRKBS_ALT)))
        return 0;
    return controls_event(w, ev);
}

static int
controls_ibeam(UiWindow *w, int x, int y)
{
    CtlLay L;

    ctl_lay(w, &L);
    return ui_in_rect(x, y, L.field_x, L.field_y, L.field_w, L.field_h);
}

static void
open_controls(void)
{
    UiWindow *w;
    int idx, x, y;

    idx = find_title("Controls");
    if (idx >= 0) {
        ui_window_raise(idx);
        return;
    }
    x = (UI_SCREEN_W - CTL_WIN_W) / 2;
    y = (UI_SCREEN_H - CTL_WIN_H) / 2;
    if (y < UI_MENUBAR_H) {
        y = UI_MENUBAR_H;
    }
    g_ctl_media_on = 1;
    g_ctl_track = 0;
    g_ctl_playing = 0;
    g_ctl_history = 0;
    g_ctl_volume = 24;
    g_ctl_mute = 0;
    g_ctl_number = 5;
    g_ctl_row = 0;
    g_ctl_on = 0;
    g_ctl_value = 3;
    g_ctl_choice = 0;
    g_ctl_color = 15;
    g_ctl_pat = 0;
    g_ctl_sample = 0;
    g_ctl_sample_t = 0;
    g_ctl_focus = CTL_CHECK;
    g_ctl_hit = CTL_NONE;
    g_ctl_over = 0;
    g_ctl_pop = 0;
    g_ctl_hilite = -1;
    g_ctl_arm = 0;
    g_ctl_skip = 0;
    memset(&g_ctl_field, 0, sizeof(g_ctl_field));
    ui_area_set(&g_areas[0], "Edit this text.\nEnter starts a new line.", 0);
    ui_area_set(&g_areas[1],
                "Read only\nSelect and copy\nScroll for more\nFourth line\nFifth line",
                1);
    fileui_field_short_set(g_ctl_text, &g_ctl_field, "NOTE.TXT", 1);
    idx = open_window(UI_WK_FOLDER, "Controls", x, y, CTL_WIN_W, CTL_WIN_H,
                      draw_controls, controls_event, 600, CTL_CONTENT_H,
                      "One of each control; scroll for more");
    if (idx < 0) {
        return;
    }
    w = &ui_get()->windows[idx];
    w->min_w = 300;
    w->min_h = 180;
    w->capture_key = controls_capture;
    w->ibeam_at = controls_ibeam;
    w->cursor_at = controls_cursor;
    w->draw_popup = ctl_popup_draw;
    w->pop_dismiss = ctl_pop_dismiss;
    note("controls");
}

/* Cursor selection is local to this preview window. Normal chrome and
 * modal dialogs keep the toolkit's automatic pointer policy. */
static int g_cursor_choice;
static const char *g_cursor_names[] = {"Arrow", "Wait", "I-beam", "Progress", "Hand"};
static const UiCursorKind g_cursor_kinds[] = {UI_CUR_NORMAL, UI_CUR_WAIT, UI_CUR_IBEAM,
                                              UI_CUR_PROGRESS, UI_CUR_HAND};
#define G_CURSOR_N ((int)(sizeof(g_cursor_kinds) / sizeof(g_cursor_kinds[0])))

static void
draw_cursors(UiWindow *w)
{
    int cx, cy, cw, ch, i, x, y;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    x = cx + 12 - w->scroll_x;
    y = cy + 12 - w->scroll_y;
    for (i = 0; i < G_CURSOR_N; i++) {
        ui_draw_button(x + i * 80, y, 72, UI_BTN_H, g_cursor_names[i], 0,
                       i == g_cursor_choice);
    }
    GrBox(x, y + 44, x + 419, y + 183, GrBlack());
    ui_text(x + 12, y + 60, "Move here to try the selected cursor.", GrBlack(),
            GrWhite());
    ui_text(x + 12, y + 84, g_cursor_names[g_cursor_choice], GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, x, y + 200, "Left/Right also select a cursor.",
                 GrBlack(), GrWhite());
}

static int
cursors_event(UiWindow *w, GrEvent *ev)
{
    int cx, cy, cw, ch, i, step;

    if (ev->type == GREV_KEY) {
        step = ui_tab_direction(ev);
        if (ev->p1 == GrKey_Left) {
            step = -1;
        }
        if (ev->p1 == GrKey_Right) {
            step = 1;
        }
        if (step == 0) return 0;
        g_cursor_choice = (g_cursor_choice + step + G_CURSOR_N) % G_CURSOR_N;
        ui_mark_dirty();
        return 1;
    }
    if (ev->type != GREV_MOUSE || ev->p1 != GRMOUSE_LB_PRESSED) {
        return 0;
    }
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    for (i = 0; i < G_CURSOR_N; i++) {
        if (ui_in_rect((int)ev->p2, (int)ev->p3, cx + 12 + i * 80 - w->scroll_x,
                       cy + 12 - w->scroll_y, 72, UI_BTN_H)) {
            g_cursor_choice = i;
            ui_mark_dirty();
            return 1;
        }
    }
    return 0;
}

static UiCursorKind
cursors_cursor(UiWindow *w, int mx, int my)
{
    int cx, cy, cw, ch, idx;
    UiState *ui;

    ui = ui_get();
    idx = (int)(w - ui->windows);
    if (idx != ui->active_win || ui->tracking != UI_TRACK_NONE) return UI_CUR_NORMAL;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (ui_in_rect(mx, my, cx, cy, cw, ch)
        && ui_in_rect(mx, my, cx + 12 - w->scroll_x, cy + 56 - w->scroll_y, 420, 140)) {
        return g_cursor_kinds[g_cursor_choice];
    }
    return UI_CUR_NORMAL;
}

static void
open_cursors(void)
{
    int idx;

    idx = open_window(UI_WK_FOLDER, "Cursors", 60, UI_MENUBAR_H + 30, 470, 300,
                      draw_cursors, cursors_event, 450, 230,
                      "Select a cursor for the preview area");
    if (idx >= 0) {
        ui_get()->windows[idx].cursor_at = cursors_cursor;
    }
}

static const char g_font_sample[] = "The quick brown fox jumps over the lazy dog.";
static const char g_font_digits[] = "0123456789 !?.,:; +-*/= ()[]{}";

static const struct {
    GrFont *base;
    const char *name;
    int cvt;
} g_font_spec[] = {
    {&GrFont_PC6x8, "PC6x8 regular - icon captions and compact lists", GR_FONTCVT_NONE},
    {&GrFont_PC6x8, "PC6x8 italic - synthesized", GR_FONTCVT_ITALICIZE},
    {&g_embed_pc6x14.font, "PC6x14 regular", GR_FONTCVT_NONE},
    {&g_embed_pc6x14.font, "PC6x14 italic - synthesized", GR_FONTCVT_ITALICIZE},
    {&GrFont_PC8x8, "PC8x8 regular - small labels and status text", GR_FONTCVT_NONE},
    {&g_embed_pc8x8t.font, "PC8x8 light - pc8x8t", GR_FONTCVT_NONE},
    {&GrFont_PC8x8, "PC8x8 bold - synthesized", GR_FONTCVT_BOLDIFY},
    {&GrFont_PC8x8, "PC8x8 italic - synthesized", GR_FONTCVT_ITALICIZE},
    {&GrFont_PC8x14, "PC8x14 regular - menus, titles, and dialogs", GR_FONTCVT_NONE},
    {&g_embed_pc8x14t.font, "PC8x14 light - editor and license text", GR_FONTCVT_NONE},
    {&GrFont_PC8x14, "PC8x14 bold - synthesized", GR_FONTCVT_BOLDIFY},
    {&GrFont_PC8x14, "PC8x14 italic - synthesized", GR_FONTCVT_ITALICIZE},
    {&GrFont_PC8x16, "PC8x16 regular", GR_FONTCVT_NONE},
    {&GrFont_PC8x16, "PC8x16 bold - synthesized", GR_FONTCVT_BOLDIFY},
    {&GrFont_PC8x16, "PC8x16 italic - synthesized", GR_FONTCVT_ITALICIZE},
    {&g_embed_pc850_14.font, "PC850-14 regular - code page 850", GR_FONTCVT_NONE},
    {&g_embed_pc850_14.font, "PC850-14 bold - synthesized", GR_FONTCVT_BOLDIFY},
    {&g_embed_pc850_14.font, "PC850-14 italic - synthesized", GR_FONTCVT_ITALICIZE},
    {&g_embed_pc850_16.font, "PC850-16 regular - code page 850", GR_FONTCVT_NONE},
    {&g_embed_pc850_16.font, "PC850-16 bold - synthesized", GR_FONTCVT_BOLDIFY},
    {&g_embed_pc850_16.font, "PC850-16 italic - synthesized", GR_FONTCVT_ITALICIZE},
    {&g_embed_pc850_19.font, "PC850-19 regular - code page 850", GR_FONTCVT_NONE},
    {&g_embed_pc850_19.font, "PC850-19 bold - synthesized", GR_FONTCVT_BOLDIFY},
    {&g_embed_pc850_19.font, "PC850-19 italic - synthesized", GR_FONTCVT_ITALICIZE},
    {&GrFont_PX8x18, "PX8x18 regular - CP437 plus Latin-1", GR_FONTCVT_NONE},
    {&GrFont_PX8x18, "PX8x18 bold - synthesized", GR_FONTCVT_BOLDIFY},
    {&GrFont_PX8x18, "PX8x18 italic - synthesized", GR_FONTCVT_ITALICIZE},
    {&GrFont_PX11x22, "PX11x22 regular - CP437 plus Latin-1", GR_FONTCVT_NONE},
    {&GrFont_PX11x22, "PX11x22 bold - synthesized", GR_FONTCVT_BOLDIFY},
    {&GrFont_PX11x22, "PX11x22 italic - synthesized", GR_FONTCVT_ITALICIZE},
    {&GrFont_PX14x28, "PX14x28 regular - CP437 plus Latin-1", GR_FONTCVT_NONE},
    {&GrFont_PX14x28, "PX14x28 bold - synthesized", GR_FONTCVT_BOLDIFY},
    {&GrFont_PX14x28, "PX14x28 italic - synthesized", GR_FONTCVT_ITALICIZE},
    {&g_embed_px16x36.font, "PX16x36 regular - CP437 plus Latin-1", GR_FONTCVT_NONE},
    {&g_embed_px16x36b.font, "PX16x36 bold - px16x36b", GR_FONTCVT_NONE},
    {&g_embed_px16x36.font, "PX16x36 italic - synthesized", GR_FONTCVT_ITALICIZE}};
#define G_FONT_N ((int)(sizeof(g_font_spec) / sizeof(g_font_spec[0])))

static GrFont *g_fonts[sizeof(g_font_spec) / sizeof(g_font_spec[0])];
static int g_fonts_ready;

static int
font_rows(const GrFont *font)
{
    int n;

    n = (int)font->h.numchars;
    if (n < 1) {
        n = 1;
    }
    return (n + 15) / 16;
}

static int
font_line(const GrFont *font)
{
    return (int)font->h.height + 4;
}

static int
font_cell(const GrFont *font)
{
    int cell;

    cell = (int)font->maxwidth;
    if (cell < (int)font->h.width) {
        cell = (int)font->h.width;
    }
    return cell;
}

static int
font_section_height(const GrFont *font)
{
    return 36 + (2 + font_rows(font)) * font_line(font) + 16;
}

static int
font_section_width(const GrFont *font)
{
    int cell, grid, sample;

    cell = font_cell(font);
    grid = 52 + 16 * (cell + 6);
    sample = 12 + cell * (int)strlen(g_font_sample);
    return (grid > sample ? grid : sample) + 16;
}

static void
fonts_prepare(void)
{
    int i;
    GrFont *made;

    if (g_fonts_ready) {
        return;
    }
    for (i = 0; i < G_FONT_N; i++) {
        if (g_font_spec[i].cvt == GR_FONTCVT_NONE) {
            g_fonts[i] = g_font_spec[i].base;
            continue;
        }
        made =
            GrBuildConvertedFont(g_font_spec[i].base, g_font_spec[i].cvt, 0, 0, 0, 0);
        if (made == NULL) {
            made = g_font_spec[i].base;
        }
        g_fonts[i] = made;
    }
    g_fonts_ready = 1;
}

static void
draw_fonts(UiWindow *w)
{
    int cx, cy, cw, ch, x, y, i, row, col, fh, fw, rows, span;
    char label[80], code[16];
    unsigned short glyph;
    unsigned int gcode;
    GrFont *font;
    GrTextOption opt;

    fonts_prepare();
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    x = cx + 12 - w->scroll_x;
    y = cy + 12 - w->scroll_y;
    memset(&opt, 0, sizeof(opt));
    opt.txo_fgcolor = GrBlack();
    opt.txo_bgcolor = GrWhite();
    opt.txo_chrtype = GR_WORD_TEXT;
    opt.txo_direct = GR_TEXT_RIGHT;
    opt.txo_xalign = GR_ALIGN_LEFT;
    opt.txo_yalign = GR_ALIGN_TOP;
    for (i = 0; i < G_FONT_N; i++) {
        font = g_fonts[i];
        fh = font_line(font);
        fw = font_cell(font) + 6;
        rows = font_rows(font);
        span = font_section_width(font);
        if (y + font_section_height(font) >= cy && y < cy + ch) {
            ui_text(x, y, g_font_spec[i].name, GrBlack(), GrWhite());
            sprintf(label, "%u x %u pixels; %u glyphs; widest %u", font->h.width,
                    font->h.height, font->h.numchars, font->maxwidth);
            ui_text_font(&GrFont_PC8x8, x, y + 20, label, GrBlack(), GrWhite());
            ui_text_font(font, x, y + 36, g_font_sample, GrBlack(), GrWhite());
            ui_text_font(font, x, y + 36 + fh, g_font_digits, GrBlack(), GrWhite());
            opt.txo_font = font;
            for (row = 0; row < rows; row++) {
                sprintf(code, "%03X", row * 16);
                ui_text_font(&GrFont_PC8x8, x, y + 36 + (row + 2) * fh, code, GrBlack(),
                             GrWhite());
                for (col = 0; col < 16; col++) {
                    gcode = (unsigned int)(row * 16 + col);
                    if (gcode >= font->h.minchar + font->h.numchars) {
                        break;
                    }
                    if (GrFontCharPresent(font, gcode)) {
                        glyph = (unsigned short)gcode;
                        GrDrawString(&glyph, 1, x + 40 + col * fw,
                                     y + 36 + (row + 2) * fh, &opt);
                    }
                }
            }
        }
        y += font_section_height(font);
        GrHLine(x, x + span - 12, y - 8, GrBlack());
    }
    (void)cw;
}

static void
open_fonts(void)
{
    int i, height, width, span;

    fonts_prepare();
    height = 24;
    width = 320;
    for (i = 0; i < G_FONT_N; i++) {
        height += font_section_height(g_fonts[i]);
        span = font_section_width(g_fonts[i]);
        if (span > width) {
            width = span;
        }
    }
    open_window(UI_WK_FOLDER, "Fonts", 24, UI_MENUBAR_H + 12, 600, 410, draw_fonts,
                NULL, width, height,
                "pc and px faces; light, bold, and italic when the face has one");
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
        plat_pause_ms(slice);
        ms -= slice;
    }
    return ui_progress_cancelled();
}

static int
demo_discover(int leave_open)
{
    int i;
    char path[UI_PATH_N];

    fileui_progress_discover("Copy", NULL, 0, 0);
    for (i = 1; i <= 8; i++) {
        sprintf(path, "C:/DOCUMENTS/PROJECTS/SOURCE/FOLDER/FILE%02d.TXT", i);
        fileui_progress_discover("Copy", path, (unsigned long)i * 3, (unsigned long)i);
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

    fileui_progress_begin("Copy", 100);
    for (i = 1; i <= 12; i++) {
        sprintf(from, "C:/DOCUMENTS/PROJECTS/SOURCE/FOLDER/FILE%02d.TXT", i);
        sprintf(to, "D:/BACKUP/PROJECTS/SOURCE/FOLDER/FILE%02d.TXT", i);
        fileui_progress_update(from, to, (unsigned long)i * 100 / 12, 100,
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
    boot_step("Setting video mode...", 1, 6);
    boot_step("Starting sandbox...", 2, 6);
    boot_step("Loading icons and cursors...", 3, 6);
    boot_step("Scanning Desktop folder...", 4, 6);
    boot_step("Scanning Applications folder...", 5, 6);
    boot_step("Building desktop...", 6, 6);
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
    plat_pause_ms(1500);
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
        idx = app_window_create(kind, title, 24 + (i % 8) * 16,
                                UI_MENUBAR_H + 16 + (i % 5) * 14, 168, 110);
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

/* Live keyboard sample. One chain: Cancel, No, Yes, OK, the name
 * field, Name Cancel, Name OK, then back to Cancel. */
#define FOC_TITLE  "Button focus"
#define FOC_WIN_W  460
#define FOC_WIN_H  240

static const char *g_row_labs[4] = {"Cancel", "No", "Yes", "OK"};

/* 0 Cancel, 1 No, 2 Yes, 3 OK, 4 name field, 5 name Cancel, 6 name OK. */
static int g_slot;
static int g_press;
static int g_over;
static char g_name_text[UI_FIELD_N];
static UiTextField g_name_field;
static char g_focus_line[64];

typedef struct {
    int row_x[4];
    int row_w[4];
    int row_y;
    int field_x, field_y, field_w, field_h;
    int name_x[2];
    int name_w[2];
    int name_y;
    int line_y;
} FocLay;

static int
foc_btn_w(const char *label)
{
    int w;

    w = ui_text_width(label) + 16;
    if (w < UI_BTN_W) {
        w = UI_BTN_W;
    }
    return w;
}

static void
foc_set(const char *s)
{
    copy_text(g_focus_line, (int)sizeof(g_focus_line), s);
    note(s);
}

static void
foc_lay(const UiWindow *w, FocLay *L)
{
    int cx, cy, cw, ch, i, x;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)ch;
    x = cx + 16;
    L->row_y = cy + 22;
    for (i = 0; i < 4; i++) {
        L->row_w[i] = foc_btn_w(g_row_labs[i]);
        L->row_x[i] = x;
        x += L->row_w[i] + 12;
    }
    L->field_x = cx + 16;
    L->field_y = cy + 92;
    L->field_w = cw - 32;
    if (L->field_w < 80) {
        L->field_w = 80;
    }
    L->field_h = UI_FIELD_H;
    L->name_y = cy + 120;
    L->name_w[0] = foc_btn_w("Cancel");
    L->name_w[1] = foc_btn_w("OK");
    L->name_x[0] = L->field_x;
    L->name_x[1] = L->field_x + L->field_w - L->name_w[1];
    L->line_y = cy + 176;
}

static int
foc_hit(const FocLay *L, int mx, int my)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (ui_in_rect(mx, my, L->row_x[i], L->row_y, L->row_w[i], UI_BTN_H)) {
            return i + 1;
        }
    }
    if (ui_in_rect(mx, my, L->field_x, L->field_y, L->field_w, L->field_h)) {
        return 5;
    }
    if (ui_in_rect(mx, my, L->name_x[0], L->name_y, L->name_w[0], UI_BTN_H)) {
        return 6;
    }
    if (ui_in_rect(mx, my, L->name_x[1], L->name_y, L->name_w[1], UI_BTN_H)) {
        return 7;
    }
    return 0;
}

static void
foc_set_slot(int slot)
{
    char buf[64];

    if (slot < 0) {
        slot = 6;
    }
    if (slot > 6) {
        slot = 0;
    }
    g_slot = slot;
    if (slot <= 3) {
        g_name_field.focused = 0;
        sprintf(buf, "buttons -> %s", g_row_labs[slot]);
        foc_set(buf);
        return;
    }
    if (slot == 4) {
        g_name_field.focused = 1;
        foc_set("name field");
        return;
    }
    g_name_field.focused = 0;
    foc_set(slot == 5 ? "name -> Cancel" : "name -> OK");
}

static int
foc_tab_key(long k)
{
    return k == '\t' || k == GrKey_Tab;
}

static int
foc_next_key(long k)
{
    return foc_tab_key(k) || k == GrKey_Right || k == GrKey_Down;
}

static int
foc_prev_key(long k)
{
    return k == GrKey_BackTab || k == GrKey_Left || k == GrKey_Up;
}

static void
draw_focus(UiWindow *w)
{
    FocLay L;
    int i, ring, down;

    foc_lay(w, &L);
    ui_text(L.row_x[0], L.row_y - 18, "Buttons", GrBlack(), GrWhite());
    for (i = 0; i < 4; i++) {
        ring = (g_slot == i);
        down = (g_press == i + 1 && g_over);
        ui_draw_button(L.row_x[i], L.row_y, L.row_w[i], UI_BTN_H, g_row_labs[i], down,
                       ring);
    }
    ui_text_font(&GrFont_PC8x8, L.row_x[0], L.row_y + UI_BTN_H + 6,
                 "Tab, Right, Down: next. Left, Up: back.", GrBlack(), GrWhite());

    ui_text(L.field_x, L.field_y - 18, "Name", GrBlack(), GrWhite());
    g_name_field.focused = (g_slot == 4);
    ui_field_draw(L.field_x, L.field_y, L.field_w, L.field_h, g_name_text,
                  &g_name_field);
    ring = (g_slot == 5);
    down = (g_press == 6 && g_over);
    ui_draw_button(L.name_x[0], L.name_y, L.name_w[0], UI_BTN_H, "Cancel", down, ring);
    ring = (g_slot == 6);
    down = (g_press == 7 && g_over);
    ui_draw_button(L.name_x[1], L.name_y, L.name_w[1], UI_BTN_H, "OK", down, ring);
    ui_text_font(&GrFont_PC8x8, L.field_x, L.name_y + UI_BTN_H + 8,
                 "Next from OK is the name. Tab and Down leave it.", GrBlack(),
                 GrWhite());
    if (g_focus_line[0] != '\0') {
        ui_text(L.field_x, L.line_y, g_focus_line, GrBlack(), GrWhite());
    }
}

static void
foc_track(UiWindow *w)
{
    UiState *ui;

    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = win_index(w);
}

static int
focus_event(UiWindow *w, GrEvent *ev)
{
    FocLay L;
    long k;
    int extend, hit;
    char buf[64];

    foc_lay(w, &L);
    if (ev->type == GREV_KEY) {
        if (ev->p2 != GRKEY_KEYCODE && ev->p2 > 1) {
            return 1;
        }
        extend = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
        k = ui_field_map_nav(ev->p1, &extend);
        if (k == GrKey_Escape || k == 27) {
            return 1;
        }
        if (g_slot == 4) {
            /* Left and Right edit. Tab and Down continue the chain.
             * Up and Shift+Tab return to OK. */
            if (foc_tab_key(k) || k == GrKey_Down) {
                foc_set_slot(5);
                return 1;
            }
            if (k == GrKey_BackTab || k == GrKey_Up) {
                foc_set_slot(3);
                return 1;
            }
            if (k == GrKey_Return || k == '\n' || k == '\r') {
                if (g_name_text[0] == '\0' || !fs_valid_83(g_name_text)) {
                    plat_beep();
                    foc_set("name rejected");
                } else {
                    snprintf(buf, sizeof(buf), "name -> %.12s", g_name_text);
                    foc_set(buf);
                }
                return 1;
            }
            if (ui_field_event(g_name_text, &g_name_field, ev)) {
                ui_mark_dirty();
            }
            return 1;
        }
        if (k == GrKey_Return || k == '\n' || k == '\r') {
            if (g_slot <= 3) {
                sprintf(buf, "buttons -> %s", g_row_labs[g_slot]);
                foc_set(buf);
            } else {
                foc_set(g_slot == 5 ? "name -> Cancel" : "name -> OK");
            }
            return 1;
        }
        if (foc_next_key(k)) {
            foc_set_slot(g_slot + 1);
            return 1;
        }
        if (foc_prev_key(k)) {
            foc_set_slot(g_slot - 1);
            return 1;
        }
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        hit = foc_hit(&L, (int)ev->p2, (int)ev->p3);
        g_press = hit;
        g_over = (hit != 0);
        if (hit >= 1 && hit <= 4) {
            foc_set_slot(hit - 1);
            foc_track(w);
        } else if (hit == 5) {
            foc_set_slot(4);
            ui_field_press(g_name_text, &g_name_field, (int)ev->p2, (int)ev->p3,
                           ui_field_text_x(L.field_x), ev->time, 0);
            foc_track(w);
        } else if (hit == 6) {
            foc_set_slot(5);
            foc_track(w);
        } else if (hit == 7) {
            foc_set_slot(6);
            foc_track(w);
        }
        ui_mark_dirty();
        return 1;
    }
    if (ev->type == GREV_MMOVE) {
        if (g_press == 5) {
            ui_field_drag(g_name_text, &g_name_field, (int)ev->p2,
                          ui_field_text_x(L.field_x));
            return 1;
        }
        if (g_press != 0) {
            hit = foc_hit(&L, (int)ev->p2, (int)ev->p3);
            g_over = (hit == g_press);
            ui_mark_dirty();
        }
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        g_press = 0;
        g_over = 0;
        ui_mark_dirty();
        return 1;
    }
    return 0;
}

static int
focus_ibeam(UiWindow *w, int x, int y)
{
    FocLay L;

    foc_lay(w, &L);
    return ui_in_rect(x, y, L.field_x, L.field_y, L.field_w, L.field_h);
}

static void
open_focus(void)
{
    UiWindow *w;
    int idx, x, y;

    idx = find_title(FOC_TITLE);
    if (idx >= 0) {
        ui_window_raise(idx);
        return;
    }
    g_slot = 3;
    g_press = 0;
    g_over = 0;
    g_focus_line[0] = '\0';
    memset(&g_name_field, 0, sizeof(g_name_field));
    fileui_field_short_set(g_name_text, &g_name_field, "NOTE.TXT", 1);
    g_name_field.focused = 0;
    x = (UI_SCREEN_W - FOC_WIN_W) / 2;
    y = (UI_SCREEN_H - FOC_WIN_H) / 2;
    if (y < UI_MENUBAR_H) {
        y = UI_MENUBAR_H;
    }
    idx = open_window(UI_WK_DIALOG, FOC_TITLE, x, y, FOC_WIN_W, FOC_WIN_H, draw_focus,
                      focus_event, 0, 0, NULL);
    if (idx < 0) {
        return;
    }
    w = &ui_get()->windows[idx];
    w->min_w = FOC_WIN_W;
    w->min_h = FOC_WIN_H;
    w->ibeam_at = focus_ibeam;
    foc_set_slot(3);
}

static void
note_choice(const char *what, int code, const char *left, const char *midleft,
            const char *mid, const char *right)
{
    const char *name;
    char buf[80];

    name = "closed";
    if (code == 1 && left != NULL && left[0] != '\0') {
        name = left;
    } else if (code == 4 && midleft != NULL && midleft[0] != '\0') {
        name = midleft;
    } else if (code == 3 && mid != NULL && mid[0] != '\0') {
        name = mid;
    } else if (code == 2 && right != NULL && right[0] != '\0') {
        name = right;
    }
    sprintf(buf, "%s -> %s", what, name);
    note(buf);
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
    case G_ERROR:
        ui_error("The item could not be found.");
        note("error closed");
        break;
    case G_CONFIRM:
        r = ui_confirm("Are you sure you want to quit?", "Cancel", "Quit");
        note_choice("confirm", r, "Cancel", NULL, NULL, "Quit");
        break;
    case G_CONFIRM3:
        r = ui_confirm3("Save changes to Untitled?", "No", "Cancel", "Yes");
        note_choice("confirm3", r, "No", NULL, "Cancel", "Yes");
        break;
    case G_CONFIRM4:
        r = ui_confirm4("Replace the existing file?", "Cancel", "No to all",
                        "Yes to all", "OK");
        note_choice("confirm4", r, "Cancel", "No to all", "Yes to all", "OK");
        break;
    case G_FOCUS:
        open_focus();
        break;
    case G_AUTHENTICATE: {
        char user[64], password[64];

        note(ui_authenticate("Authentication required", "Realm: Example account",
                             "demo", user, sizeof(user), password, sizeof(password),
                             NULL, NULL)
                 ? "Login chosen"
                 : "Login cancelled");
        memset(user, 0, sizeof(user));
        memset(password, 0, sizeof(password));
        break;
    }
    case G_OPTIONAL_PROMPT:
        strcpy(field, "Example");
        if (ui_question_checked("Optional label\n\nLeave blank for no label.", 1, field,
                                sizeof(field), NULL, NULL)) {
            note(*field ? field : "Empty answer accepted");
        } else {
            note("prompt cancelled");
        }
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
        note_path("open", fileui_pick_file(path, (int)sizeof(path)), path);
        break;
    case G_SAVE:
        path[0] = '\0';
        note_path("save", fileui_pick_save(path, (int)sizeof(path), "NOTE.TXT"), path);
        break;
    case G_PICK_DIR:
        path[0] = '\0';
        note_path("folder", fileui_pick_folder(path, (int)sizeof(path)), path);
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
    case G_ASSETS:
        open_assets();
        break;
    case G_CONTROLS:
        open_controls();
        break;
    case G_CURSORS:
        open_cursors();
        break;
    case G_FONTS:
        open_fonts();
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
add_item(UiMenu *m, const char *label, int shortcut, char letter, int disabled, int cmd)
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
    m->glyph.draw = ui_draw_df_glyph;
    m->glyph.w = ui_df_glyph_w();
    m->glyph.h = ui_df_glyph_h();
    add_item(m, "About DOS Finder", 0, 0, 0, G_ABOUT);
    add_item(m, "Boot screen", 0, 0, 0, G_BOOT);
    add_sep(m);
    add_item(m, "Hold wait cursor", 0, 0, 0, G_WAIT);
    add_sep(m);
    add_item(m, "Quit", GrKey_Control_Q, 'Q', 0, G_QUIT);

    m = &ui->menus[ui->nmenus++];
    memset(m, 0, sizeof(*m));
    strcpy(m->title, "Dialogs");
    add_item(m, "Information", 0, 0, 0, G_ALERT);
    add_item(m, "Long information", 0, 0, 0, G_ALERT_LONG);
    add_item(m, "Error", 0, 0, 0, G_ERROR);
    add_item(m, "Confirm", 0, 0, 0, G_CONFIRM);
    add_item(m, "Three buttons", 0, 0, 0, G_CONFIRM3);
    add_item(m, "Four buttons", 0, 0, 0, G_CONFIRM4);
    add_item(m, "Prompt", 0, 0, 0, G_PROMPT);
    add_item(m, "Authenticate", 0, 0, 0, G_AUTHENTICATE);
    add_item(m, "Optional prompt", 0, 0, 0, G_OPTIONAL_PROMPT);
    add_item(m, "Button focus", 0, 0, 0, G_FOCUS);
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
    add_item(m, "Icons and Glyphs", 0, 0, 0, G_ASSETS);
    add_item(m, "Controls", 0, 0, 0, G_CONTROLS);
    add_item(m, "Cursors", 0, 0, 0, G_CURSORS);
    add_item(m, "Fonts", 0, 0, 0, G_FONTS);
    add_item(m, "Two folders", 0, 0, 0, G_STACK);
    add_sep(m);
    add_item(m, "Folder cap", 0, 0, 0, G_FOLDER_CAP);
    add_item(m, "Window cap", 0, 0, 0, G_WIN_CAP);
    add_item(m, "Close all", 0, 0, 0, G_CLOSE);
    add_sep(m);
    add_item(m, "Menu check", 0, 0, 0, G_CHECK);
}

static int
gallery_shortcut_command(int key)
{
    if (key == GrKey_Control_Q) {
        return G_QUIT;
    }
    if (key == GrKey_F1) {
        return G_GUIDE;
    }
    return G_NONE;
}

static void
gallery_handle_command(int cmd)
{
    run_command(cmd);
}

static int
gallery_view_checked(int cmd)
{
    return cmd == G_CHECK && g_check;
}

static void
gallery_request_quit(void)
{
    g_quit = 1;
}

static void
gallery_deselect_desktop(void)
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
    int i, x, y, w, h;

    ui = ui_get();
    for (i = 0; i < ui->ndesk; i++) {
        ui_icon_bounds(ui->desk[i].x, ui->desk[i].y, ui->desk[i].label, UI_SCREEN_W, &x,
                       &y, &w, &h);
        if (ui_in_rect(mx, my, x, y, w, h)) {
            return i;
        }
    }
    return -1;
}

static void
gallery_open_desk_icon(int idx)
{
    UiState *ui;
    char buf[UI_FIELD_N + 8];

    ui = ui_get();
    if (idx < 0 || idx >= ui->ndesk) {
        return;
    }
    sprintf(buf, "open %s", ui->desk[idx].label);
    note(buf);
}

static void
inval_desk(UiState *ui, int idx)
{
    if (idx < 0 || idx >= ui->ndesk) {
        return;
    }
    ui_invalidate_icon_at(ui->desk[idx].x, ui->desk[idx].y, ui->desk[idx].label,
                          UI_SCREEN_W);
}

static void
gallery_drag_update(int mx, int my)
{
    UiState *ui;
    UiWindow *w;
    int dhit, widx, cx, cy, cw, ch, prev;

    ui = ui_get();
    prev = ui->drop_desk;
    ui->mouse_x = mx;
    ui->mouse_y = my;
    if (mx - ui->track_wx > 4 || ui->track_wx - mx > 4 || my - ui->track_wy > 4
        || ui->track_wy - my > 4) {
        ui->drag_moved = 1;
    }
    g_drop_kind = UI_DROP_NONE;
    g_drop_path[0] = '\0';
    ui->drop_desk = -1;
    if (!ui->drag_moved) {
        if (prev != ui->drop_desk) {
            inval_desk(ui, prev);
        }
        return;
    }
    dhit = desk_at(mx, my);
    if (dhit >= 0) {
        if (app_desktop_item(dhit)->is_trash) {
            g_drop_kind = UI_DROP_TRASH;
        } else if (app_desktop_item(dhit)->volume) {
            g_drop_kind = UI_DROP_VOLUME;
        } else if (app_desktop_item(dhit)->is_folder) {
            g_drop_kind = UI_DROP_DESK_FOLDER;
        }
        if (g_drop_kind != UI_DROP_NONE) {
            ui->drop_desk = dhit;
            strncpy(g_drop_path, app_desktop_item(dhit)->path, UI_PATH_N - 1);
        }
        if (ui->drop_desk != prev) {
            inval_desk(ui, prev);
            inval_desk(ui, ui->drop_desk);
        }
        return;
    }
    widx = ui_window_at(mx, my);
    if (widx >= 0 && ui->windows[widx].kind == UI_WK_FOLDER) {
        w = &ui->windows[widx];
        ui_window_content_rect(w, &cx, &cy, &cw, &ch);
        if (ui_in_rect(mx, my, cx, cy, cw, ch)) {
            g_drop_kind = UI_DROP_FOLDER_WIN;
            strncpy(g_drop_path, w->title, UI_PATH_N - 1);
        }
    }
    if (g_drop_kind == UI_DROP_NONE && my >= UI_MENUBAR_H && ui_window_at(mx, my) < 0) {
        g_drop_kind = UI_DROP_DESKTOP;
    }
    if (ui->drop_desk != prev) {
        inval_desk(ui, prev);
        inval_desk(ui, ui->drop_desk);
    }
}

static void
gallery_drag_drop(int mx, int my, int ctrl)
{
    UiState *ui;
    char buf[UI_PATH_N + 24];
    int highlighted;

    (void)ctrl;
    ui = ui_get();
    gallery_drag_update(mx, my);
    highlighted = ui->drop_desk;
    if (ui->drag_moved && g_drop_kind != UI_DROP_NONE) {
        if (g_drop_path[0] != '\0') {
            sprintf(buf, "drop on %s", g_drop_path);
        } else if (g_drop_kind == UI_DROP_DESKTOP) {
            sprintf(buf, "drop on desktop");
        } else if (g_drop_kind == UI_DROP_TRASH) {
            sprintf(buf, "drop on Trash");
        } else {
            sprintf(buf, "drop");
        }
        note(buf);
    }
    ui->tracking = UI_TRACK_NONE;
    ui->drag_from = -2;
    g_drop_kind = UI_DROP_NONE;
    ui->drop_desk = -1;
    inval_desk(ui, highlighted);
}

static void
gallery_marquee_update(int mx, int my)
{
    (void)mx;
    (void)my;
}

static void
gallery_marquee_end(int mx, int my)
{
    UiState *ui;
    char buf[64];

    ui = ui_get();
    sprintf(buf, "marquee %d,%d - %d,%d", ui->track_orig_x, ui->track_orig_y, mx, my);
    ui->tracking = UI_TRACK_NONE;
    note(buf);
}

static void
gallery_handle_key(GrEvent *ev)
{
    UiState *ui;
    int k, shift, idx, i, next;

    ui = ui_get();
    k = (int)ev->p1;
    shift = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
    if (k == GrKey_Escape || k == 27) {
        gallery_deselect_desktop();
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
            gallery_open_desk_icon(idx);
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
        gallery_deselect_desktop();
    }
    ui->desk[next].selected = 1;
    ui_mark_dirty();
}

static void
gallery_window_pressed(UiWindow *w)
{
    if (w->kind == UI_WK_FOLDER) {
        gallery_deselect_desktop();
    }
}

static void
gallery_ui_handlers(void)
{
    UiHandlers handlers;

    memset(&handlers, 0, sizeof(handlers));
    handlers.shortcut_command = gallery_shortcut_command;
    handlers.command = gallery_handle_command;
    handlers.command_checked = gallery_view_checked;
    handlers.request_quit = gallery_request_quit;
    handlers.window_pressed = gallery_window_pressed;
    handlers.desktop_open = gallery_open_desk_icon;
    handlers.drag_update = gallery_drag_update;
    handlers.drag_drop = gallery_drag_drop;
    handlers.marquee_update = gallery_marquee_update;
    handlers.marquee_end = gallery_marquee_end;
    handlers.key = gallery_handle_key;
    ui_set_handlers(&handlers);
}

static void
add_icon(int x, int y, const UiIcon *ic, const char *label, int volume, int folder,
         int trash, const char *path)
{
    UiState *ui;
    UiDeskIcon *d;

    ui = ui_get();
    if (ui->ndesk >= UI_MAX_DESK_ICONS) {
        return;
    }
    d = &ui->desk[ui->ndesk++];
    memset(d, 0, sizeof(*d));
    memset(app_desktop_data(d), 0, sizeof(AppDesktopItem));
    d->x = x;
    d->y = y;
    d->icon = ic;
    strncpy(d->label, label, sizeof(d->label) - 1);
    app_desktop_data(d)->volume = volume;
    app_desktop_data(d)->is_folder = folder;
    app_desktop_data(d)->is_trash = trash;
    if (path != NULL) {
        strncpy(app_desktop_data(d)->path, path, UI_PATH_N - 1);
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

    fprintf(
        stderr,
        "ui-gallery: Alt opens menus. Up and Down move, Return runs. F1 guide. Ctrl+Q quits.\n");
    gallery_ui_handlers();
    build_menus();
    place_icons();
    strcpy(g_status, "Ready");
    open_guide();
    ui_frame();

    ui = ui_get();
    while (!g_quit) {
        perf_loop_begin();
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
        }
        perf_loop_end();
        ui_clock_refresh();
    }

    ui_shutdown();
    GrMouseEraseCursor();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
    return 0;
}
