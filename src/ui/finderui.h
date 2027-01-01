#ifndef FINDER_UI_H
#define FINDER_UI_H

#include "ui/datetime.h"
#include "ui/input.h"

#include <mgrx.h>
#include "ui/ui_metrics.h"

/* The toolkit owns display pixels. Their interpretation depends on the mode. */
typedef unsigned int UiColor;
#define UI_COLOR_TRANSPARENT ((UiColor)0x01000000u)

#define UI_MAX_WINDOWS          32
#define UI_MAX_MENUS            8
#define UI_MAX_ITEMS            (UI_MAX_WINDOWS + 3) /* Window commands and separator. */
#define UI_MAX_DESK_ICONS       32
#define UI_MAX_MODALS           4
#define UI_TITLE_N              260
#define UI_PATH_N               260
#define UI_MSG_N                240
#define UI_FIELD_N              256
#define UI_FIELD_HISTORY        8

#define ICON_SIZE     32
#define ICON_SMALL    16

/* px: ICON_SIZE*ICON_SIZE. px16: ICON_SMALL*ICON_SMALL.
 * 0 = transparent, 1..16 = EGA index + 1. */
typedef struct {
    char name[16];
    const unsigned char *px;
    const unsigned char *px16;
} UiIcon;

/* Opaque application tag; capabilities determine toolkit behavior. */
typedef int UiWindowKind;

typedef enum {
    UI_TRACK_NONE = 0,
    UI_TRACK_TITLE,
    UI_TRACK_GROW,
    UI_TRACK_SCROLL_V,
    UI_TRACK_SCROLL_H,
    UI_TRACK_MENU,
    UI_TRACK_MARQUEE,
    UI_TRACK_BTN,
    UI_TRACK_DRAG_ICON,
    UI_TRACK_CARET,
    UI_TRACK_CLOSEBOX,
    UI_TRACK_ZOOMBOX
} UiTracking;

typedef enum {
    UI_CUR_NORMAL = 0,
    UI_CUR_WAIT,
    UI_CUR_IBEAM,
    UI_CUR_PROGRESS,
    UI_CUR_HAND
} UiCursorKind;

typedef void (*UiGlyphDraw)(int x, int y, int invert);
typedef struct {
    int w, h;
    UiGlyphDraw draw;
} UiGlyph;

typedef struct UiWindow UiWindow;
typedef int (*UiInputHandler)(UiWindow *w, const UiInputEvent *event);
typedef struct UiTextField UiTextField;
enum { UI_HEADER_DOUBLE, UI_HEADER_SINGLE, UI_HEADER_CUSTOM };

struct UiWindow {
    int in_use;
    int context_tag; /* Opaque application metadata; -1 is unset. */
    int z;
    UiWindowKind kind;
    char title[UI_TITLE_N];
    char info_text[80];
    UiGlyph info_mark; /* Optional mark beside the leading information text. */
    int x, y, w, h;
    int min_w, min_h;
    /* 0 leaves the screen as the only limit. A positive value is the
     * largest frame, and it never shrinks the window below min_w/min_h. */
    int max_w, max_h;
    /* 0 leaves the frame free. Positive values are the content aspect.
     * Grow and clamp shrink a frame so the content matches. They do not
     * grow it, and the window minimum still wins. */
    int aspect_w, aspect_h;
    int has_close;
    int has_grow;
    int has_info;
    int has_scroll;
    int scroll_vertical_only;
    int scroll_horizontal_only;
    /* Nonzero shares the fixed footer with the horizontal scrollbar. */
    int footer_scroll_left;
    int wheel_step_x, wheel_step_y;
    UiCursorKind content_cursor;
    /* Fixed content header, including its bottom rule. */
    int fixed_top;
    int fixed_top_rule; /* UI_HEADER_CUSTOM lets draw_header paint the rule. */
    void (*draw_header)(UiWindow *w);
    /* Fixed footer under the scroll viewport. 0 keeps the page on the frame. */
    int fixed_bottom;
    void (*draw_footer)(UiWindow *w);
    int has_zoom;
    int zoomed;
    int rest_x, rest_y, rest_w, rest_h;
    /* Where this window opened from. Close uses it when the icon is gone. */
    int zoom_set;
    int zoom_sx, zoom_sy, zoom_sw, zoom_sh;
    UiWindow *modal_owner; /* This window blocks input to its owner while open. */
    int scroll_x, scroll_y;
    int content_w, content_h;
    void *model;
    /* Optional application location metadata; the toolkit does not interpret it. */
    const char *(*location)(UiWindow *w);
    /* Drawing may run in several disjoint visible clips per frame. */
    void (*draw_content)(UiWindow *w);
    /* Optional screen-sized presentation with the frame kept in place. */
    void (*draw_fullscreen)(UiWindow *w);
    /* Deprecated raw callbacks. Bind new input with ui_window_set_input and
     * ui_window_set_key_input. Keep these slots for native ABI 1. */
    int (*event_content)(UiWindow *w, GrEvent *ev);
    int (*capture_key)(UiWindow *w, GrEvent *ev);
    /* The editable field at the current local focus, if there is one. */
    const UiTextField *(*edit_field)(const UiWindow *w);
    /* Overrides the default document/text cursor within this window. */
    int (*ibeam_at)(UiWindow *w, int x, int y);
    /* Optional cursor override, after modal/menu/popup policy. */
    UiCursorKind (*cursor_at)(UiWindow *w, int x, int y);
    int (*close_query)(UiWindow *w);
    void (*deactivate)(UiWindow *w);
    /* Sticky popup. While set, idle mouse moves reach event_content.
     * A click outside the window calls pop_dismiss, unless it lands
     * in the list rectangle below. */
    int pop_open;
    void (*pop_dismiss)(UiWindow *w);
    /* List that may hang past the frame. pop_w == 0 keeps the list
     * inside the window. draw_popup paints that rectangle after the
     * content clip has been popped. */
    int pop_x, pop_y, pop_w, pop_h;
    void (*draw_popup)(UiWindow *w);
    /* Notch over this window. dx/dy are -1, 0, or +1.
     * Positive dy is down. Positive dx is right.
     * Return 1 when the window took the notch, including a no-op. */
    int (*on_wheel)(UiWindow *w, int mx, int my, int dx, int dy);
    /* Variable-length rows can step independently of the thumb scale.
     * Return nonzero if the viewport moved. */
    int (*step_vertical)(UiWindow *w, int direction, int page);
};

enum { UI_SUBMENU_DEFAULT = 1, UI_SUBMENU_ALTERNATE = 2 };

typedef struct {
    char label[32];
    int shortcut;
    char shortcut_letter;
    int disabled;
    int separator;
    int command;
    /* A nonzero submenu kind draws the arrow and selects its panel. */
    int submenu;
} UiMenuItem;

typedef struct {
    char title[16];
    UiGlyph glyph; /* Optional menu title mark instead of text. */
    int nitems;
    /* When set, every row is more[0..nitems). nitems may pass UI_MAX_ITEMS.
     * NULL keeps rows in items[] and nitems at most UI_MAX_ITEMS. */
    UiMenuItem *more;
    UiMenuItem items[UI_MAX_ITEMS];
} UiMenu;

/* Rows live in more[0..nitems) when more is set, otherwise in items[]. */
#define ui_menu_row(m, i) \
    ((m)->more != NULL ? &(m)->more[(i)] : &(m)->items[(i)])

typedef struct {
    int x, y;
    const UiIcon *icon;
    char label[UI_FIELD_N];
    int selected;
    int dithered;
    UiGlyph badge; /* Optional mark in the lower right. */
} UiDeskIcon;

typedef struct {
    char text[UI_FIELD_N];
    unsigned short caret, sel_a, sel_b;
} UiFieldSnapshot;

/* Only long fields supply additional undo storage. */
#define UI_LONG_FIELD_N 512
#define UI_AREA_N 4097
typedef struct {
    char text[UI_FIELD_HISTORY][UI_LONG_FIELD_N];
} UiLongHistory;

struct UiTextField {
    int x, y, w, h;
    char text[64];
    int caret;
    int sel_a, sel_b;
    int focused;
    int maxlen;   /* Capacity excluding NUL. */
    int byte_max; /* Highest printable byte; zero uses 255. */
    int masked;   /* Draw asterisks and disable copying to the clipboard. */
    int (*accept)(void *ctx, const char *text); /* Optional partial-text filter. */
    void *accept_ctx;
    int scroll; /* First visible character. */
    int columns;
    /* Legacy backend pointer. Use ui_field_set_face in applications.
     * NULL face and zero cells keep PC8x14 at 8 by 14. */
    GrFont *face;
    int cell_w;
    int cell_h;
    /* Fixed storage keeps edits independent of allocator and window lifetime. */
    UiFieldSnapshot history[UI_FIELD_HISTORY];
    UiLongHistory *long_history;
    char (*area_history)[UI_AREA_N];
    int readonly;
    int undo_count, undo_pos, undo_group, undo_caret;
};

typedef struct {
    int x, y, w, h;
    const UiIcon *icon;
    char message[UI_MSG_N];
    char btn_left[16];    /* result 1 */
    char btn_midleft[16]; /* result 4, between left and mid */
    char btn_mid[16];     /* result 3 */
    char btn_right[16];   /* result 2 */
    int default_right;
    int esc_result; /* if nonzero, Esc returns this */
    int result;
    /* Keyboard focus: 1 left, 4 mid-left, 3 mid, 2 right.
     * 0 means the prompt field owns the keys. */
    int focus_btn;
    int has_field, allow_empty;
    char field[UI_FIELD_N];
    UiTextField edit;
    int (*validate)(void *ctx, const char *text);
    void *validate_ctx;
} UiDialog;

typedef struct {
    const void *owner;
    char lines[3][UI_PATH_N];
    int nlines;
    unsigned long done, total;
    int cancelled;
    int x, y, w, h;
    int indeterminate;
    unsigned long animation_ms;
    int animation_phase;
    int cancel_off;
    int cancel_pressed, cancel_over;
} UiProgress;

typedef struct UiBox {
    int x, y, w, h;
    /* Icon pixels, or NULL for a rectangle. 0 in the mask is transparent.
     * The outline is each opaque pixel that touches transparency. */
    const unsigned char *mask;
} UiBox;

typedef struct {
    UiTextField field;
    char text[UI_AREA_N];
    char history[UI_FIELD_HISTORY][UI_AREA_N];
    int top, dragging;
} UiTextArea;

void ui_area_set(UiTextArea *area, const char *text, int readonly);
void ui_area_draw(UiTextArea *area, UiBox box, int focus);
int ui_area_event(UiTextArea *area, UiBox box, GrEvent *ev);
int ui_area_wheel(UiTextArea *area, UiBox box, int dy);
int ui_area_ibeam(UiTextArea *area, UiBox box, int x, int y);

/* Application policy is optional. Register after ui_init; NULL clears it.
 * The table is copied. Missing callbacks do nothing; shortcut returns 0
 * for no command. Window content receives keys after menu shortcuts. */
typedef struct {
    /* Runs before the pending damage is collected for painting. */
    void (*prepare_frame)(void);
    /* Optional application event interception, including private modal loops. */
    int (*event_filter)(GrEvent *ev);
    int (*shortcut_command)(int key);
    void (*command)(int command);
    void (*menu_prepare)(int index);
    void (*window_destroyed)(int slot);
    int (*command_checked)(int command);
    void (*request_quit)(void);
    /* After raising a pressed window, before dispatching its gesture. */
    void (*window_pressed)(UiWindow *w);
    /* A desktop selection may need to clear application selections. */
    void (*desktop_selected)(void);
    void (*desktop_open)(int index);
    void (*drag_update)(int mx, int my);
    void (*drag_drop)(int mx, int my, int ctrl);
    /* Icon-drag ghosts in screen pixels. Return how many were written.
     * None leaves one box centered on the pointer.
     * A folder window supplies these; the desktop uses its own icons. */
    int (*drag_ghosts)(int mx, int my, UiBox *out, int max);
    void (*marquee_update)(int mx, int my);
    void (*marquee_end)(int mx, int my);
    /* Only keys unclaimed by dialogs, captures, menus, or content. */
    void (*key)(GrEvent *ev);
    /* Dialogs, the folder picker, and progress run outside the main loop.
     * NULL does nothing. idle_wake may return an earlier GrMsecTime. */
    void (*idle_tick)(void);
    long (*idle_wake)(long until);
    /* Before close_query, arm ui_zoom_from with the icon to shrink toward.
     * NULL keeps the rectangle remembered when the window opened. */
    void (*zoom_close)(UiWindow *w);
} UiHandlers;

typedef struct {
    UiHandlers handlers;
    /* Optional window painted above modals while it has focus. -1 is none. */
    int overlay_win;
    UiWindow windows[UI_MAX_WINDOWS];
    UiMenu menus[UI_MAX_MENUS];
    /* Child panel for a row whose submenu flag is set. Not a bar title. */
    UiMenu submenu, alternate_submenu;
    char menu_context[64];
    int nmenus;
    int menu_open;
    int menu_hilite;
    int menu_sub;        /* 1 while that child panel is open. */
    int menu_sub_hilite; /* -1 is none. */
    int menu_sub_item;   /* Parent row that opened it. */
    UiDeskIcon desk[UI_MAX_DESK_ICONS];
    int ndesk;
    UiTracking tracking;
    int track_wx, track_wy;
    int track_win;
    int track_orig_x, track_orig_y, track_orig_w, track_orig_h;
    int drop_desk; /* Highlighted desktop icon index, or -1. */
    UiDialog dialog;
    int dialog_open;
    UiProgress progress;
    GrContext *back;
    int dirty;
    int active_win;
    UiWindow *fullscreen;
    /* Startup restoration builds windows behind the boot screen. */
    int hold_frames;
    int zseq;
    int last_click_x, last_click_y;
    long last_click_time;
    int last_click_icon;
    int btn_press; /* 0 none, 1 left, 2 right, 3 mid, 4 mid-left */
    int progress_open;
    /* Optional application-owned modal surface. */
    struct {
        int open;
        void (*draw)(void);
        /* Optional bounded repaint for fields and other shared controls. */
        void (*invalidate)(void);
        int (*hits)(int x, int y, int w, int h);
        UiCursorKind (*cursor)(int x, int y);
        void (*wheel)(int x, int y, int dy);
    } modal;
    int modal_input_suspended;
    int mouse_x, mouse_y;
    int drag_from; /* -2 none, -1 desktop, >=0 window */
    int drag_moved;
    int kb_ctrl;
    /* Shift on the last key or mouse event. A shortcut sees only the key. */
    int kb_shift;
    /* Desktop Shift-click ranges from this icon. -1 is none. */
    int desk_anchor;
    unsigned long fullscreen_pointer_idle_ms;
} UiState;

static inline int
ui_menubar_visible(const UiState *ui)
{
    return ui->fullscreen == NULL || ui->mouse_y < UI_MENUBAR_H || ui->menu_open >= 0;
}

static inline const UiTextField *
ui_active_edit_field(const UiState *ui)
{
    const UiWindow *w;

    if (ui->active_win < 0 || ui->active_win >= UI_MAX_WINDOWS) return NULL;
    w = &ui->windows[ui->active_win];
    return w->in_use && w->edit_field ? w->edit_field(w) : NULL;
}

UiState *ui_get(void);
void ui_pointer_position(int mx, int my);
int ui_init(void);
void ui_set_handlers(const UiHandlers *handlers);
void ui_shutdown(void);
int ui_recreate_backbuffer(void);
void ui_clamp_windows(void);
void ui_frame(void);
/* Cumulative Finder frame costs while logging, including overlays. */
typedef struct {
    unsigned long paint_ms, transfer_ms, transfers;
    unsigned long long pixels;
} UiPaintTotals;
void ui_paint_totals(UiPaintTotals *totals);
void ui_dispatch(GrEvent *ev);
/* Route an overlay gesture without suspending or repainting its modal surface. */
void ui_dispatch_overlay(GrEvent *ev);
int ui_filter_event(GrEvent *ev);
void ui_draw_overlay(void);
/* Whole framebuffer. Use ui_invalidate for a region that is enough. */
void ui_mark_dirty(void);
/* Screen-only redraw diagnostics. No invalidations or backbuffer writes. */
void ui_redraw_debug_set(int on);
void ui_redraw_debug_hide(void);
void ui_redraw_debug_show(void);
void ui_redraw_debug_tick(void);
long ui_redraw_debug_wake(long until);
/* Start the requested meters and enable their shortcuts for this run. */
void ui_meters_configure(int perf, int mem);
/* F11 with no Ctrl, Alt, or Shift toggles the performance meter.
 * Returns 1 when that key is consumed, including a held repeat. */
int ui_perf_key(const GrEvent *ev);
/* F10 with no Ctrl, Alt, or Shift toggles the memory meter.
 * Returns 1 when that key is consumed, including a held repeat. */
int ui_mem_key(const GrEvent *ev);
/* Sample program memory and redraw the panel when the figures change. */
void ui_mem_refresh(void);

void ui_invalidate(int x, int y, int w, int h);
/* Window rectangle plus its drop shadow. A window whose rectangle and
 * shadow lie inside higher windows adds nothing. */
void ui_invalidate_window(const UiWindow *w);
/* Bitmap union the caption plate. screen_w > 0 slides a desktop
 * caption onto that width. 0 leaves a folder caption centered. */
void ui_icon_bounds(int ix, int iy, const char *label, int screen_w, int *x, int *y,
                    int *w, int *h);
/* Dirty the bitmap and the caption plate. Same screen_w as ui_icon_bounds. */
void ui_invalidate_icon_at(int ix, int iy, const char *label, int screen_w);
int ui_is_tracking(void);
void ui_set_dblclick_ms(int ms);
int ui_dblclick_ms(void);
/* Reinstall the mouse event hook after GrEventInit clears it. */
void ui_mouse_init(void);
void ui_set_swap_buttons(int on);
/* 1: a title drag moves the window every frame. 0: XOR outline. */
void ui_set_live_drag(int on);
int ui_live_drag(void);
/* 1: a scrollbar thumb moves the content on every step.
 * 0: the thumb moves, and the content catches up when the button is released.
 * Applies to windows with scrollbars. */
void ui_set_live_scroll(int on);
int ui_live_scroll(void);
/* 1: a notch scrolls the view under the pointer. 0 drops the event.
 * The default is 1, before FINDER.INI is read. */
void ui_set_wheel(int on);
int ui_wheel_on(void);
/* 1 inverts chrome black and white. 0 is the default. */
void ui_set_dark(int on);
int ui_dark(void);
/* A mode change restores real black and white. Call before icons_init. */
void ui_colors_reset(void);
/* Theme black and white follow the current dark-mode setting. */
UiColor ui_color_black(void);
UiColor ui_color_white(void);
/* Unswapped black and white. XOR outlines use white. The saver uses black.
 * The mouse pointer uses both and does not follow a dark-mode swap. */
UiColor ui_hw_white(void);
UiColor ui_hw_black(void);
typedef struct {
    unsigned colors;
    int indexed;
} UiColorMode;

/* Copy the current display mode. Returns zero when graphics are unavailable. */
int ui_get_color_mode(UiColorMode *mode);
/* On an indexed display each successful acquisition holds a shared reference. */
int ui_color_acquire(int r, int g, int b, UiColor *color);
void ui_color_release(UiColor color);
/* Writable cells are reserved up to capacity. Release only the returned count. */
int ui_palette_reserve(UiColor *cells, int capacity);
void ui_palette_set(UiColor cell, int r, int g, int b);
void ui_palette_release(const UiColor *cells, int count);
/* Map RGBA samples in the current direct-color mode, ignoring alpha. */
void ui_color_map_rgba(UiColor *dst, const unsigned char *rgba, unsigned count);
/* Pack opaque RGBA rows into display pixels. The 16-bit form needs a 16-bit mode. */
void ui_color_pack_rgba(UiColor *dst, const unsigned char *rgba, unsigned count);
void ui_color_pack_rgba16(unsigned short *dst, const unsigned char *rgba,
                          unsigned count);
/* Wheel count from a driver: negative is up, positive is down. */
int ui_wheel_dir(int count);
/* Move a row list by three rows. enabled 0 leaves top where it is. */
int ui_wheel_rows(int top, int n, int vis, int dir, int enabled);
/* 1 when ev is a wheel press or release and has been taken. */
int ui_wheel_dispatch(GrEvent *ev);
/* Screen-only dotted XOR rectangle, the same 1-on/1-off checker as the
 * window zoom. A screen blit must suspend it first. */
void ui_outline_set(int x, int y, int w, int h);
void ui_outline_clear(void);
void ui_outline_suspend(void);
void ui_outline_resume(void);
/* 1 when the XOR outline intersects the rectangle. */
int ui_outline_covers(int x, int y, int w, int h);
/* Next new window zooms from this rectangle. Cleared when the window
 * opens, when the open is abandoned, or when an existing window is raised. */
void ui_zoom_from(int x, int y, int w, int h);
void ui_zoom_cancel(void);
/* 1 skips the zoom. Startup restore uses this. */
void ui_zoom_suppress(int on);
/* Dotted zoom from the armed rectangle, or from the pointer, to x,y,w,h.
 * No screen, or a suppressed zoom, returns without drawing. */
void ui_zoom_open(int x, int y, int w, int h);
/* Copy the source of the zoom just played onto this new window.
 * NULL discards it. A window that did not zoom stores nothing. */
void ui_zoom_store(UiWindow *w);
/* Ask close_query, remove the window, then zoom from its frame back to
 * the armed icon, the remembered open rectangle, or the window center.
 * 1 when the window closed. 0 when close_query refused or idx is idle. */
int ui_close_window(int idx);

/* Information. One OK button. Icon is info.png. */
void ui_alert(const char *msg);
/* Failure. One OK button. Icon is error.png. */
void ui_error(const char *msg);
int ui_confirm(const char *msg, const char *cancel, const char *ok);
/* The mid (Cancel) argument is displayed first; results stay 3, 1, 2. */
int ui_confirm3(const char *msg, const char *left, const char *mid, const char *right);
/* Left to right. Results are 1, 4, 3, 2. Esc returns 1, Enter returns 2. */
int ui_confirm4(const char *msg, const char *b0, const char *b1, const char *b2,
                const char *b3);
#ifndef FINDER_INSTALL
/* Optional in/out field accepts an empty answer. Return 1 on OK, 0 on Cancel
 * or when keep_open withdraws the question during idle. */
int ui_question_checked(const char *message, int cancel, char *value, int capacity,
                        int (*keep_open)(void *), void *ctx);
/* initial_user may be NULL or alias user. Focus starts in Password when
 * Username is populated, otherwise in Username. Password starts blank and
 * displays a star per character. Return 1 on Login. Optional keep_open runs during idle. */
int ui_authenticate(const char *title, const char *description,
                    const char *initial_user, char *user, int user_n, char *password,
                    int password_n, int (*keep_open)(void *), void *ctx);
#endif
int ui_prompt(const char *msg, const char *ok, const char *def, char *out, int n);
int ui_prompt_field(const char *msg, const char *ok, const char *def, char *out, int n,
                    const UiTextField *options, int (*validate)(void *, const char *),
                    void *ctx);

int ui_window_create(UiWindowKind kind, const char *title, int x, int y, int w, int h);
void ui_window_destroy(int idx);
void ui_window_raise(int idx);
void ui_window_end_fullscreen(void);
void ui_window_toggle_fullscreen(UiWindow *w);
void ui_focus_desktop(void);
int ui_window_front(void);
int ui_window_capture_key(GrEvent *ev);
/* Optional raw pointer stream for the active document, including idle
 * motion and auxiliary buttons. Return zero to use normal chrome routing. */
void ui_window_set_pointer_input(UiWindow *w, UiInputHandler callback);
int ui_window_pointer_event(const GrEvent *event);
void ui_window_set_input(UiWindow *w, UiInputHandler callback);
void ui_window_set_key_input(UiWindow *w, UiInputHandler callback);
int ui_count_kind(UiWindowKind kind);
int ui_window_has_scroll(const UiWindow *w);
void ui_window_content_rect(const UiWindow *w, int *cx, int *cy, int *cw, int *ch);
/* Scrolling body below any fixed content header. */
void ui_window_scroll_rect(const UiWindow *w, int *cx, int *cy, int *cw, int *ch);
int ui_window_at(int x, int y);
int ui_window_input_allowed(int idx);
int ui_hit_closebox(const UiWindow *w, int x, int y);
int ui_hit_zoombox(const UiWindow *w, int x, int y);
int ui_hit_growbox(const UiWindow *w, int x, int y);
int ui_hit_title(const UiWindow *w, int x, int y);
/* Apply a frame already constrained to the screen and window minimums.
 * A content aspect may shrink that frame so the content matches. */
void ui_window_set_frame(UiWindow *w, int x, int y, int width, int height);
void ui_window_zoom_toggle(UiWindow *w);
void ui_window_unzoom_for_drag(UiWindow *w, int mx, int my);
/* Shrink nw and nh so the content matches aspect_w:aspect_h.
 * Zero leaves the size alone. Never grows the frame. */
void ui_window_fit_aspect(const UiWindow *w, int *nw, int *nh);
/* Keep one frame inside the screen, its minimum, and max_w/max_h.
 * A content aspect shrinks the frame so the content matches.
 * A zoomed window is placed again. */
void ui_window_clamp_frame(UiWindow *w);
/* Close every window popup. Safe when none is open. */
void ui_dismiss_popups(void);

void ui_draw_desktop_layer(void);
void ui_draw_desktop_in(int x, int y, int w, int h);
void ui_draw_windows(void);
void ui_draw_windows_in(int x, int y, int w, int h);
void ui_draw_menubar(void);
/* While a menu is open, damage its pulldown so enablement stays current. */
void ui_menu_invalidate_open(void);
void ui_draw_pulldown(void);
/* Menu-bar clock. Default is the time; a click toggles the date.
 * A tick redraws only that rectangle. */
void ui_clock_paint(void);
void ui_clock_set_seconds(int on);
int ui_clock_seconds(void);
/* Absolute GrMsecTime when the shown clock text can next change. */
long ui_clock_wake_ms(void);
/* Blit the clock if its text changed. Does not mark the screen dirty. */
void ui_clock_refresh(void);
/* Milliseconds on the event loop's clock, for event and wake deadlines. */
long ui_now_ms(void);
/* Wait for an input event, or return GREV_NULL at until_ms. */
void ui_wait_event(GrEvent *ev, long until_ms);
/* Read one pending event without blocking. */
int ui_poll_input(UiInputEvent *event);
void ui_input_dispatch_overlay(const UiInputEvent *event);
/* One idle callback, for loops that do not return to the main loop. */
void ui_idle_tick(void);
/* Pass until through the idle wake callback. */
long ui_idle_wake(long until);
void ui_draw_dialog(void);
void ui_draw_window_chrome(UiWindow *w, int active);
void ui_draw_scrollbars(UiWindow *w);
void ui_draw_growbox(const UiWindow *w);
void ui_vscroll_rect(const UiWindow *w, int *x, int *y, int *h);

typedef enum {
    UI_FONT_PC6X8,
    UI_FONT_PC8X8,
    UI_FONT_PC8X14,
    UI_FONT_PC8X14T
} UiFontFace;

void ui_field_set_face(UiTextField *field, UiFontFace face);
void ui_draw_group_face(int x, int y, int w, int h, const char *title, UiFontFace face);
void ui_draw_button_face(int x, int y, int w, int h, const char *label, int pressed,
                         int is_default, UiFontFace face);
void ui_draw_button_face_disabled(int x, int y, int w, int h, const char *label,
                                  UiFontFace face);
void ui_text(int x, int y, const char *s, UiColor fg, UiColor bg);
void ui_text_font(GrFont *font, int x, int y, const char *s, UiColor fg, UiColor bg);
void ui_text_face(UiFontFace face, int x, int y, const char *s, UiColor fg, UiColor bg);
void ui_text_center(int cx, int y, const char *s, UiColor fg, UiColor bg);
/* Measure exactly len bytes of text in the selected bitmap face. */
int ui_text_measure(UiFontFace face, const char *s, int len);
/* Draw a list column label and its sort mark. The right edge is exclusive. */
void ui_draw_list_heading(int x, int y, int right, const char *label, int sorted,
                          int descending);
int ui_text_width(const char *s);
int ui_text_height(void);
/* Drawing primitives include both endpoints. */
void ui_fill_rect(int x1, int y1, int x2, int y2, UiColor c);
/* Copy width display pixels at (x, y), subject to the current clip. */
void ui_draw_scanline(int x, int y, const UiColor *pixels, int width);
/* Draw opaque RGBA pixels, ignoring alpha, in a direct-color context. */
void ui_draw_rgba_row(int x, int y, const unsigned char *rgba, int width);
void ui_line(int x1, int y1, int x2, int y2, UiColor c);
void ui_hline(int x1, int x2, int y, UiColor c);
void ui_vline(int x, int y1, int y2, UiColor c);
void ui_fill_white(int x1, int y1, int x2, int y2);
void ui_fill_black(int x1, int y1, int x2, int y2);
void ui_fill_shadow(int x1, int y1, int x2, int y2);
void ui_drop_shadow(int x, int y, int w, int h);
void ui_draw_modal_frame(int x, int y, int w, int h);
UiColor ui_shadow_color(void);
void ui_fill_desktop(int x1, int y1, int x2, int y2);
void ui_fill_stripes(int x1, int y1, int x2, int y2);
void ui_fill_scroll(int x1, int y1, int x2, int y2);
void ui_rect(int x1, int y1, int x2, int y2, UiColor c);
/* Use ICON_SIZE or ICON_SMALL. Dithering leaves alternate pixels untouched. */
void ui_icon_draw(int x, int y, const UiIcon *ic, int size, int invert, int dithered);
void ui_icon_blit(int x, int y, const UiIcon *ic, int invert);
void ui_icon_blit16(int x, int y, const UiIcon *ic, int invert);
void ui_draw_progress(void);
void ui_draw_progress_bar(int x, int y, int width, int fill);
/* 1 when the prompt field should show the I-beam. */
int ui_dialog_ibeam(int x, int y);

/* Saved keyboard timing; a preview belongs only to its focused test field. */
void ui_keyboard_set(int delay, int rate, int blink);
void ui_keyboard_preview(UiWindow *owner, UiTextField *field, int delay, int rate,
                         int blink);
int ui_keyboard_accept(const GrEvent *ev);
int ui_input_keyboard_accept(const UiInputEvent *event);
void ui_keyboard_activity(void);
long ui_keyboard_wake_ms(long until);
void ui_keyboard_tick(void);
/* Register the full caret bounds even when painting only part of it. */
void ui_keyboard_begin_region(int x, int y, int w, int h);
int ui_caret_visible(const UiTextField *field, int x, int y, int h);

/* Initialize a plain byte field with an explicit buffer capacity. */
void ui_field_set(char *text, UiTextField *f, const char *name, int select_all,
                  int capacity);
void ui_field_set_long(char *text, UiTextField *f, const char *name, int select_all,
                       int capacity, UiLongHistory *history);
void ui_field_clear_history(UiTextField *f);
int ui_field_replace_all(char *text, UiTextField *f, const char *value);
long ui_field_map_nav(long k, int *extend);
int ui_field_input(char *text, UiTextField *field, const UiInputEvent *event);
int ui_field_event(char *text, UiTextField *field, const GrEvent *ev);
int ui_field_key(char *text, UiTextField *f, long k, int extend);
void ui_field_draw(int x, int y, int w, int h, const char *text, UiTextField *f);
int ui_field_scroll(UiTextField *f, int width);
int ui_field_text_x(int box_x);
int ui_field_text_y(int box_y, int box_h);
void ui_field_press(char *text, UiTextField *f, int mx, int my, int text_x, long time,
                    int shift);
void ui_field_drag(char *text, UiTextField *f, int mx, int text_x);
/* Owner identity prevents unrelated work from replacing an active panel. */
int ui_progress_show(const void *owner, const char *const *lines, int nlines,
                     unsigned long done, unsigned long total, int indeterminate,
                     int cancelable);
int ui_progress_message(const void *owner, const char *headline, const char *detail,
                        unsigned long done, unsigned long total, int cancelable);
int ui_progress_input(const void *owner, int cancelable);
void ui_progress_dispatch(GrEvent *ev);
int ui_progress_cancelled(void);
void ui_progress_end(void);
/* Shared controls. Callers own values, focus, and activation policy. */
typedef const char *(*UiChoiceLabel)(void *ctx, int index);
void ui_draw_focus_outline(int x, int y, int w, int h, int outset);
int ui_choice_navigate(long key, int count, int *row);
#define UI_CHOICE_KEEP (-2)
#define UI_CHOICE_SCROLL_UP (-3)
#define UI_CHOICE_SCROLL_DOWN (-4)

int ui_popup_scroll_hit(const UiBox *box, int mx, int my);
void ui_draw_popup_scroll(const UiBox *box, int can_up, int can_down);
int ui_choice_popup_hit(const UiBox *box, int row_h, int count, int top, int rows,
                        int mx, int my);
int ui_choice_popup_scroll(int hit, int count, int rows, int *top);
void ui_choice_popup_reveal(int row, int rows, int *top);

int ui_choice_release(int row, int opening_press, int over_button);
int ui_tab_direction(const GrEvent *ev);
int ui_input_tab_direction(const UiInputEvent *event);
int ui_focus_next(const int *order, int count, int current, int direction);
void ui_draw_checkbox(int x, int y, int size, int on, int pressed);
/* Horizontal: 20 px tall. Vertical: 20 px wide; zero is at the top. */
int ui_slider_offset(int length, unsigned long value, unsigned long maximum);
void ui_draw_slider(int x, int y, int length, int vertical, unsigned long value,
                    unsigned long maximum);
int ui_slider_key(long key, unsigned long maximum, unsigned long step,
                  unsigned long *value);
unsigned long ui_slider_value_at(int position, int length, unsigned long maximum,
                                 int snap_nearest);
void ui_draw_swatch(int x, int y, int w, int h, int color, int pattern, int selected,
                    int focused);
int ui_swatch_key(long key, int count, int *selected);
void ui_draw_glyph_button(int x, int y, int w, int h, UiGlyphDraw draw, int gw, int gh,
                          int pressed, int disabled, int focused);
void ui_draw_button_disabled(int x, int y, int w, int h, const char *label);
/* Same dotted face. NULL font is PC8x14, matching ui_draw_button_disabled. */
void ui_draw_button_font_disabled(int x, int y, int w, int h, const char *label,
                                  GrFont *font);
void ui_draw_popup_disabled(int x, int y, int w, int h, const char *label);
/* Popup choice list with a border, a check column, and a drop shadow. */
void ui_draw_choice_list(int x, int y, int w, int row_h, int count, int top, int rows,
                         int selected, int hilite, UiChoiceLabel label, void *ctx);
/* Place a popup from its anchor x, y and desired width. Returns visible rows. */
int ui_choice_popup_layout(UiBox *box, int screen_w, int screen_h, int row_h,
                           int count);
void ui_popup_invalidate(const UiWindow *w);
/* Embedded choice list with a border and a check column. */
void ui_draw_inline_choice_list(int x, int y, int w, int row_h, int count, int top,
                                int rows, int selected, int hilite, UiChoiceLabel label,
                                void *ctx);
/* Borders never select a row. Returns an absolute item index, or -1. */
int ui_choice_row_at(int x, int y, int w, int row_h, int count, int top, int rows,
                     int mx, int my);
void ui_draw_group(int x, int y, int w, int h, const char *title);
/* Same frame. The title face is seated at half its cell height. */
void ui_draw_group_font(int x, int y, int w, int h, const char *title, GrFont *font);
void ui_draw_button(int x, int y, int w, int h, const char *label, int pressed,
                    int is_default);
/* NULL font is PC8x14, the same label as ui_draw_button. */
void ui_draw_button_font(int x, int y, int w, int h, const char *label, int pressed,
                         int is_default, GrFont *font);
/* Tab ids belong to the caller. A release must match the stable id and
 * the part pressed, even if the caller changed the list in between. */
enum { UI_TAB_H = 20, UI_TAB_NONE = 0, UI_TAB_SELECT, UI_TAB_CLOSE, UI_TAB_ADD };
typedef struct {
    int id;
    const char *label;
} UiTab;
typedef struct {
    int part, id;
} UiTabHit;
typedef struct {
    int x, y, width, max_width;
    const UiTab *items;
    int count, selected;
    int show_close, show_add, allow_add;
} UiTabs;

void ui_draw_tabs(const UiTabs *tabs, UiTabHit pressed);
UiTabHit ui_tabs_hit(const UiTabs *tabs, int x, int y);
UiTabHit ui_tabs_release(const UiTabs *tabs, UiTabHit *pressed, int x, int y);

/* Square pulldown face and focus ring. The down glyph sits on the right. */
void ui_draw_popup(int x, int y, int w, int h, const char *label, int pressed,
                   int focused);
int ui_in_rect(int x, int y, int rx, int ry, int rw, int rh);
/* Nested clip. push intersects the clip already in force. */
void ui_clip_reset(void);
void ui_clip_push(int x1, int y1, int x2, int y2);
void ui_clip_pop(void);
/* Inclusive bounds of the current drawing context's clip. */
void ui_clip_get(int *x1, int *y1, int *x2, int *y2);
/* 1 when the rectangle meets the clip now in force. No clip means yes. */
int ui_clip_hits(int x1, int y1, int x2, int y2);
void ui_draw_disabled_text(int x, int y, const char *s);
void ui_draw_check_glyph(int x, int y, int invert);
int ui_check_glyph_w(void);
int ui_check_glyph_h(void);
int ui_down_glyph_w(void);
int ui_down_glyph_h(void);
void ui_draw_down_glyph(int x, int y, int invert);
/* Right-pointing mark on a row that opens a submenu.
 * Art is gfx/glyphs/submenu.png. */
int ui_submenu_glyph_w(void);
int ui_submenu_glyph_h(void);
void ui_draw_submenu_glyph(int x, int y, int invert);
/* Center a caption on cx. The plate is not slid onto the screen.
 * Desktop icons shift cx with ui_screen_label_box first. */
void ui_draw_label(int cx, int y, const char *s, int selected);
/* Caption plate. cx is the icon center and y is the first text row.
 * The box includes the padding and is not slid onto the screen.
 * Returns 0 when s or box is NULL. */
int ui_label_box(int cx, int y, const char *s, UiBox *box);
/* Lay out a desktop caption within the screen and return its
 * horizontal shift. Folder windows do not use this. */
int ui_screen_label_box(int cx, int y, const char *s, int screen_w, UiBox *box);
/* Icon outline plus the caption plate under it. Returns 1 or 2.
 * icon supplies the bitmap. small uses the 16 px art and skips the name.
 * A missing bitmap keeps a rectangle. A NULL label, or room for only
 * one box, keeps the icon outline. */
int ui_icon_ghost_boxes(UiBox *out, int max, int x, int y, const UiIcon *icon,
                        int small, const char *label);

int ui_cursors_init(void);
void ui_cursors_rebuild(void);
void ui_cursors_shutdown(void);
void ui_cursor_set(UiCursorKind k);
void ui_cursor_update(int mx, int my);
/* Hide the idle arrow in fullscreen. Zero disables the timeout. */
void ui_cursor_fullscreen_idle(unsigned long ms);
long ui_cursor_idle_wake(long until_ms);
/* Cursor policy without presenting or moving the hardware cursor. */
UiCursorKind ui_cursor_at(int mx, int my);
void ui_cursor_begin_wait(void);
/* Hide both the MGRX sprite and the DOS driver pointer while blanked. */
void ui_cursor_blank(int blank);
void ui_cursor_end_wait(void);
/* A read or write of at least this many bytes shows a busy cursor.
 * A shorter transfer keeps the arrow or the I-beam. During progress
 * the busy cursor is the arrow-and-hourglass; otherwise the hourglass. */
#define UI_IO_WAIT_BYTES 8192ul
/* Paint that cursor before returning when nbytes is long enough.
 * A short count does nothing. end_io restores progress, the arrow,
 * or the I-beam. */
void ui_cursor_begin_io(unsigned long nbytes);
void ui_cursor_end_io(void);

void ui_menu_press(int mx, int my);
void ui_menu_move(int mx, int my);
void ui_menu_release(int mx, int my);
int ui_menu_hit_title(int mx, int my);
void ui_menu_open(int idx);
void ui_menu_close(void);
void ui_menu_set_blink(int count);
/* Blink a chosen pulldown row with the menu blink count. paint(0)
 * draws that row normal and paint(1) draws it inverted. paint
 * invalidates the row. A count of 0 returns without painting. The
 * list stays open; the caller closes it and applies the choice. */
void ui_choice_blink(void (*paint)(int inverted, void *ctx), void *ctx);
int ui_menu_handle_key(GrEvent *ev);
void ui_menu_pulldown_rect(int idx, int *x, int *y, int *w, int *h);
/* Child panel of the open menu. Valid while menu_sub is set. */
void ui_menu_submenu_rect(int *x, int *y, int *w, int *h);
/* Screen size for a pulldown that does not fit. Defaults to 640x480. */
void ui_menu_set_screen(int w, int h);
/* Scroll the open pulldown, or the child panel under the pointer.
 * Positive dy moves the list down. A short menu stays put. */
void ui_menu_wheel(int mx, int my, int dy);

void ui_dialog_move(int mx, int my);
void ui_dialog_press(int mx, int my, long time, int shift);
void ui_dialog_release(int mx, int my);
int ui_dialog_handle_key(GrEvent *ev);

void ui_scroll_press(UiWindow *w, int mx, int my);
int ui_scroll_key(UiWindow *w, GrEvent *ev);
int ui_input_scroll_key(UiWindow *w, const UiInputEvent *event);
void ui_scroll_move(int mx, int my);
void ui_scroll_release(void);
/* Mouse-up ends a held scrollbar arrow. */
void ui_scroll_arrow_up(void);
/* -1 when no arrow repeat is waiting. Otherwise the next step's time. */
long ui_scroll_repeat_ms(void);
void ui_scroll_repeat_tick(void);
int ui_thumb_len(int track, int visible, int content);
int ui_thumb_pos(int track, int thumb, int scroll, int visible, int content);
/* Vertical System 6 bar. scroll, visible, and content share one unit. */
/* pressed: 0 none, 1 up arrow, 2 down arrow. That button is filled black. */
void ui_draw_vscroll(int x, int y, int h, int scroll, int visible, int content,
                     int pressed);
/* For a bar flush with the right window frame, including an embedded list. */
void ui_draw_window_vscroll(const UiWindow *w, int x, int y, int h, int scroll,
                            int visible, int content, int pressed);

#endif
