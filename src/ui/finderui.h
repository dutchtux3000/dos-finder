#ifndef FINDER_UI_H
#define FINDER_UI_H

#include "ui/datetime.h"

#include <mgrx.h>
#include "app/types.h"
#include "ui/ui_metrics.h"

#define UI_MAX_WINDOWS          16
#define UI_MAX_FOLDER_WINDOWS   8
#define UI_MAX_MENUS            8
#define UI_MAX_ITEMS            24
#define UI_MAX_DESK_ICONS       32
#define UI_MAX_MODALS           4
#define UI_TITLE_N              260
#define UI_PATH_N               260
#define UI_MSG_N                240
#ifdef FINDER_INSTALL
#define UI_FIELD_N              13
#else
#define UI_FIELD_N              256
#endif

#define ICON_SIZE     32
#define ICON_SMALL    16

/* px: ICON_SIZE*ICON_SIZE. px16: ICON_SMALL*ICON_SMALL.
 * 0 = transparent, 1..16 = EGA index + 1. */
typedef struct {
    char name[16];
    const unsigned char *px;
    const unsigned char *px16;
} UiIcon;

typedef enum {
    UI_WK_DESKTOP = 0,
    UI_WK_FOLDER,
    UI_WK_DOCUMENT,
    UI_WK_DIALOG,
    UI_WK_PICTURE,
    /* Read-only scrolling text. Not an editor document. */
    UI_WK_TEXT
} UiWindowKind;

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

typedef enum {
    UI_DROP_NONE = 0,
    UI_DROP_VOLUME,
    UI_DROP_DESK_FOLDER,
    UI_DROP_FOLDER_WIN,
    UI_DROP_FOLDER_ICON,
    UI_DROP_TRASH,
    UI_DROP_DESKTOP
} UiDropKind;

typedef struct UiWindow UiWindow;
struct UiWindow {
    int in_use;
    int help_topic; /* Optional application topic; -1 uses window kind. */
    int z;
    UiWindowKind kind;
    char title[UI_TITLE_N];
    char info_text[80];
    /* 1 draws the lock to the left of the item count. A read-only folder or drive. */
    int info_lock;
    int x, y, w, h;
    int min_w, min_h;
    int has_close;
    int has_grow;
    int has_info;
    /* Fixed content header, including its black/white/black bottom rule. */
    int fixed_top;
    void (*draw_header)(UiWindow *w);
    int has_zoom;
    int zoomed;
    int rest_x, rest_y, rest_w, rest_h;
    int modal;
    int scroll_x, scroll_y;
    int content_w, content_h;
    void *model;
    /* Optional logical location for seeding file/folder pickers. */
    const char *(*location)(UiWindow *w);
    void (*draw_content)(UiWindow *w);
    int  (*event_content)(UiWindow *w, GrEvent *ev);
    /* Focused text controls may consume keys before global shortcuts. */
    int  (*capture_key)(UiWindow *w, GrEvent *ev);
    /* Overrides the default document/text cursor within this window. */
    int  (*ibeam_at)(UiWindow *w, int x, int y);
    /* Optional cursor override, after modal/menu/popup policy. */
    UiCursorKind (*cursor_at)(UiWindow *w, int x, int y);
    int  (*close_query)(UiWindow *w);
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
};

typedef struct {
    char label[32];
    int shortcut;
    char shortcut_letter;
    int disabled;
    int separator;
    int command;
} UiMenuItem;

typedef struct {
    char title[16];
    int apple;
    int nitems;
    UiMenuItem items[UI_MAX_ITEMS];
} UiMenu;

typedef struct {
    int x, y;
    const UiIcon *icon;
    char label[UI_FIELD_N];
    int selected;
    int volume;
    char path[UI_PATH_N];
    int is_folder;
    int is_trash;
    /* 1 draws icon_lock.png at the lower right. The parent can be written. */
    int readonly;
} UiDeskIcon;

typedef struct {
    int x, y, w, h;
    char text[64];
    int caret;
    int sel_a, sel_b;
    int focused;
    int maxlen; /* Capacity excluding NUL; <=12 retains 8.3 typing. */
    int name_mode; /* 1 LFN, 2 short name, 3 volume label, 0 legacy/plain. */
    int scroll; /* First visible character. */
    int columns;
} UiTextField;

typedef struct {
    int x, y, w, h;
    const UiIcon *icon;
    char message[UI_MSG_N];
    char btn_left[16];     /* result 1 */
    char btn_midleft[16];  /* result 4, between left and mid */
    char btn_mid[16];      /* result 3 */
    char btn_right[16];    /* result 2 */
    int default_right;
    int esc_result;        /* if nonzero, Esc returns this */
    int result;
    /* Keyboard focus: 1 left, 4 mid-left, 3 mid, 2 right.
     * 0 means the prompt field owns the keys. */
    int focus_btn;
    int has_field;
    char field[UI_FIELD_N];
    UiTextField edit;
} UiDialog;

typedef struct {
    char filename[UI_PATH_N]; /* destination, or the one path while deleting */
    char from[UI_PATH_N];     /* source; empty while deleting or discovering */
    unsigned long done, total;
    unsigned long n_done, n_total;
    int cancelled;
    int x, y, w, h;
    int discovering;
    /* Picture open. Headline is "Opening NAME". Detail is the step.
     * Cancel is enabled only while that step can stop. */
    int loading;
    int cancel_off;
    char headline[96];
    char detail[64];
    char title[16];           /* "Copy", "Move", or "Delete" */
    unsigned long nfiles, ndirs;
} UiProgress;

typedef struct {
    int save_mode;
    char dir[UI_PATH_N];
    char filename[UI_FIELD_N];
    UiTextField name_field;
    int list_top;
    int list_sel;
    int vol_index;
    /* Keyboard focus. One control owns the keys.
     * 0 directory, 1 list, 2 name (Save), 3 eject, 4 drive,
     * 5 open/save, 6 cancel. */
    int focus;
} UiFilePicker;

/* Application policy is optional. Register after ui_init; NULL clears it.
 * The table is copied. Missing callbacks do nothing; shortcut returns 0
 * for no command. Window content receives keys after menu shortcuts. */
typedef struct {
    /* Runs before the pending damage is collected for painting. */
    void (*prepare_frame)(void);
    /* Optional help interception, including events in private modal loops. */
    int (*help_event)(GrEvent *ev);
    int (*shortcut_command)(int key);
    void (*command)(int command);
    int (*command_checked)(int command);
    void (*request_quit)(void);
    /* After raising a pressed window, before dispatching its gesture. */
    void (*window_pressed)(UiWindow *w);
    /* A desktop selection may need to clear application selections. */
    void (*desktop_selected)(void);
    void (*desktop_open)(int index);
    void (*drag_update)(int mx, int my);
    void (*drag_drop)(int mx, int my, int ctrl);
    void (*marquee_update)(int mx, int my);
    void (*marquee_end)(int mx, int my);
    /* Only keys unclaimed by dialogs, captures, menus, or content. */
    void (*key)(GrEvent *ev);
    /* Picker successfully listed removable media; volume is its drive letter. */
    void (*media_changed)(int volume);
    /* Dialogs, the folder picker, and progress run outside the main loop.
     * NULL does nothing. idle_wake may return an earlier GrMsecTime. */
    void (*idle_tick)(void);
    long (*idle_wake)(long until);
} UiHandlers;

typedef struct {
    UiHandlers handlers;
    /* Optional window painted above modals while it has focus. -1 is none. */
    int overlay_win;
    UiWindow windows[UI_MAX_WINDOWS];
    UiMenu menus[UI_MAX_MENUS];
    int nmenus;
    int menu_open;
    int menu_hilite;
    UiDeskIcon desk[UI_MAX_DESK_ICONS];
    int ndesk;
    UiTracking tracking;
    int track_wx, track_wy;
    int track_win;
    int track_orig_x, track_orig_y, track_orig_w, track_orig_h;
    UiDropKind drop_kind;
    int drop_index;
    char drop_path[UI_PATH_N];
    UiDialog dialog;
    int dialog_open;
    UiProgress progress;
    UiFilePicker picker;
    GrContext *back;
    int dirty;
    int active_win;
    /* Startup restoration builds windows behind the boot screen. */
    int hold_frames;
    int zseq;
    int last_click_x, last_click_y;
    long last_click_time;
    int last_click_icon;
    int btn_press; /* 0 none, 1 left, 2 right, 3 mid, 4 mid-left */
    int progress_open;
    int picker_open;
    int mouse_x, mouse_y;
    int drag_from; /* -2 none, -1 desktop, >=0 window */
    int drag_moved;
    int kb_ctrl;
    /* Desktop Shift-click ranges from this icon. -1 is none. */
    int desk_anchor;
} UiState;

UiState *ui_get(void);
int  ui_init(void);
void ui_set_handlers(const UiHandlers *handlers);
void ui_shutdown(void);
int  ui_recreate_backbuffer(void);
void ui_clamp_windows(void);
void ui_frame(void);
void ui_dispatch(GrEvent *ev);
int ui_help_event(GrEvent *ev);
void ui_draw_overlay(void);
/* Whole framebuffer. Use ui_invalidate for a region that is enough. */
void ui_mark_dirty(void);
void ui_invalidate(int x, int y, int w, int h);
/* Window rectangle plus its drop shadow. */
void ui_invalidate_window(const UiWindow *w);
/* Icon bitmap and the caption under it. */
void ui_invalidate_icon_at(int ix, int iy);
int  ui_is_tracking(void);
void ui_set_dblclick_ms(int ms);
int  ui_dblclick_ms(void);
/* 1: a title drag moves the window every frame. 0: XOR outline. */
void ui_set_live_drag(int on);
int  ui_live_drag(void);
/* 1: a scrollbar thumb moves the content on every step.
 * 0: the thumb moves, and the content catches up when the button is released.
 * Folders, pictures, documents, the license window, and the Open/Save list. */
void ui_set_live_scroll(int on);
int  ui_live_scroll(void);
/* 1: a notch scrolls the view under the pointer. 0 drops the event.
 * The default is 1, before FINDER.INI is read. */
void ui_set_wheel(int on);
int  ui_wheel_on(void);
/* Wheel count from a driver: negative is up, positive is down. */
int  ui_wheel_dir(int count);
/* Move a row list by three rows. enabled 0 leaves top where it is. */
int  ui_wheel_rows(int top, int n, int vis, int dir, int enabled);
/* 1 when ev is a wheel press or release and has been taken. */
int  ui_wheel_dispatch(GrEvent *ev);
#ifndef FINDER_INSTALL
/* Scroll the open picker list. dy is -1 or +1. */
void ui_picker_wheel(int mx, int my, int dy);
#endif
/* Screen-only XOR rectangle. A screen blit must suspend it first. */
void ui_outline_set(int x, int y, int w, int h);
void ui_outline_clear(void);
void ui_outline_suspend(void);
void ui_outline_resume(void);
/* 1 when the XOR outline intersects the rectangle. */
int  ui_outline_covers(int x, int y, int w, int h);

/* Information. One OK button. Icon is info.png. */
void ui_alert(const char *msg);
/* Failure. One OK button. Icon is error.png. */
void ui_error(const char *msg);
int  ui_confirm(const char *msg, const char *cancel, const char *ok);
int  ui_confirm3(const char *msg, const char *left, const char *mid, const char *right);
/* Left to right. Results are 1, 4, 3, 2. Esc returns 1, Enter returns 2. */
int  ui_confirm4(const char *msg, const char *b0, const char *b1,
                 const char *b2, const char *b3);
int  ui_prompt(const char *msg, const char *ok, const char *def, char *out, int n);
int  ui_prompt_volume(const char *def, char *out, int n);
int  ui_prompt_name(const char *msg, const char *ok, const char *def,
                     char *out, int n, const char *dir);
int  ui_pick_file(char *out, int n);
int  ui_pick_save(char *out, int n, const char *defname);

int  ui_window_create(UiWindowKind kind, const char *title,
                      int x, int y, int w, int h);
void ui_window_destroy(int idx);
void ui_window_raise(int idx);
int  ui_window_front(void);
int  ui_window_capture_key(GrEvent *ev);
int  ui_count_kind(UiWindowKind kind);
int  ui_window_has_scroll(const UiWindow *w);
void ui_window_content_rect(const UiWindow *w, int *cx, int *cy, int *cw, int *ch);
/* Scrolling body below any fixed content header. */
void ui_window_scroll_rect(const UiWindow *w, int *cx, int *cy, int *cw, int *ch);
int  ui_window_at(int x, int y);
int  ui_hit_closebox(const UiWindow *w, int x, int y);
int  ui_hit_zoombox(const UiWindow *w, int x, int y);
int  ui_hit_growbox(const UiWindow *w, int x, int y);
int  ui_hit_title(const UiWindow *w, int x, int y);
void ui_window_zoom_toggle(UiWindow *w);
void ui_window_unzoom_for_drag(UiWindow *w, int mx, int my);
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
int  ui_clock_seconds(void);
/* Absolute GrMsecTime when the shown clock text can next change. */
long ui_clock_wake_ms(void);
/* Blit the clock if its text changed. Does not mark the screen dirty. */
void ui_clock_refresh(void);
/* Wait for an input event, or return GREV_NULL at until_ms. */
void ui_wait_event(GrEvent *ev, long until_ms);
/* One idle callback, for loops that do not return to the main loop. */
void ui_idle_tick(void);
/* Pass until through the idle wake callback. */
long ui_idle_wake(long until);
void ui_draw_dialog(void);
void ui_draw_window_chrome(UiWindow *w, int active);
void ui_draw_scrollbars(UiWindow *w);
void ui_draw_growbox(const UiWindow *w);
void ui_vscroll_rect(const UiWindow *w, int *x, int *y, int *h);

void ui_text(int x, int y, const char *s, GrColor fg, GrColor bg);
void ui_text_font(GrFont *font, int x, int y, const char *s, GrColor fg, GrColor bg);
void ui_text_center(int cx, int y, const char *s, GrColor fg, GrColor bg);
int  ui_text_width(const char *s);
int  ui_text_height(void);
void ui_fill_white(int x1, int y1, int x2, int y2);
void ui_fill_black(int x1, int y1, int x2, int y2);
void ui_fill_shadow(int x1, int y1, int x2, int y2);
void ui_drop_shadow(int x, int y, int w, int h);
GrColor ui_shadow_color(void);
void ui_fill_desktop(int x1, int y1, int x2, int y2);
void ui_fill_stripes(int x1, int y1, int x2, int y2);
void ui_fill_scroll(int x1, int y1, int x2, int y2);
void ui_rect(int x1, int y1, int x2, int y2, GrColor c);
void ui_icon_blit(int x, int y, const UiIcon *ic, int invert);
void ui_icon_blit16(int x, int y, const UiIcon *ic, int invert);
void ui_draw_progress(void);
void ui_draw_picker(void);
/* 1 when the picker, including its ancestor menu and shadow, hits the rect. */
int  ui_picker_hits(int x, int y, int w, int h);
/* 1 when the save-dialog filename field should show the I-beam. */
int  ui_picker_ibeam(int x, int y);
/* 1 when the prompt field should show the I-beam. */
int  ui_dialog_ibeam(int x, int y);

/* Saved keyboard timing; a preview belongs only to its focused test field. */
void ui_keyboard_set(int delay, int rate, int blink);
void ui_keyboard_preview(UiWindow *owner, UiTextField *field,
                         int delay, int rate, int blink);
int ui_keyboard_accept(const GrEvent *ev);
void ui_keyboard_activity(void);
long ui_keyboard_wake_ms(long until);
void ui_keyboard_tick(void);
/* Register the full caret bounds even when painting only part of it. */
void ui_keyboard_begin_region(int x, int y, int w, int h);
int ui_caret_visible(const UiTextField *field, int x, int y, int h);

/* Legacy setter requires 13 bytes. Name setter requires UI_FIELD_N bytes.
 * Plain fields may set maxlen to their own buffer capacity minus one. */
void ui_field_set(char *text, UiTextField *f, const char *name, int select_all);
void ui_field_name_set(char *text, UiTextField *f, const char *name,
                        int select_all, const char *dir);
long ui_field_map_nav(long k, int *extend);
int  ui_field_key(char *text, UiTextField *f, long k, int extend);
void ui_field_draw(int x, int y, int w, int h, const char *text,
                   UiTextField *f);
int  ui_field_scroll(UiTextField *f, int width);
int  ui_field_text_x(int box_x);
int  ui_field_text_y(int box_y, int box_h);
void ui_field_press(char *text, UiTextField *f, int mx, int my, int text_x,
                    long time, int shift);
void ui_field_drag(char *text, UiTextField *f, int mx, int text_x);
void ui_progress_begin(const char *title, unsigned long total);
void ui_progress_discover(const char *title, const char *path,
                          unsigned long nfiles, unsigned long ndirs);
/* dest is NULL while deleting. Copy and move pass both paths. */
void ui_progress_update(const char *src, const char *dest, unsigned long done,
                        unsigned long total, unsigned long n_done,
                        unsigned long n_total);
/* Picture open. 1 when this dialog is showing. 0 when another
 * progress dialog already owns the screen. cancelable enables Cancel. */
int  ui_progress_load(const char *headline, const char *detail,
                      unsigned long done, unsigned long total,
                      int cancelable);
/* Pump input for a picture dialog that is already up. Redraws when
 * Cancel becomes enabled or disabled. 1 when this dialog is showing. */
int  ui_progress_load_input(int cancelable);
int  ui_progress_cancelled(void);
void ui_progress_end(void);
int  ui_pick_folder(char *out, int n);
/* start, when a folder, is the picker's first directory. NULL uses the usual seed. */
int  ui_pick_folder_at(const char *start, char *out, int n);
void ui_draw_group(int x, int y, int w, int h, const char *title);
void ui_draw_button(int x, int y, int w, int h, const char *label, int pressed, int is_default);
/* Square pulldown face and focus ring. The down glyph sits on the right. */
void ui_draw_popup(int x, int y, int w, int h, const char *label, int pressed, int is_default);
int  ui_in_rect(int x, int y, int rx, int ry, int rw, int rh);
/* Nested clip. push intersects the clip already in force. */
void ui_clip_reset(void);
void ui_clip_push(int x1, int y1, int x2, int y2);
void ui_clip_pop(void);
/* 1 when the rectangle meets the clip now in force. No clip means yes. */
int  ui_clip_hits(int x1, int y1, int x2, int y2);
void ui_draw_disabled_text(int x, int y, const char *s);
void ui_draw_check_glyph(int x, int y, int invert);
int  ui_check_glyph_w(void);
int  ui_check_glyph_h(void);
int  ui_down_glyph_w(void);
int  ui_down_glyph_h(void);
void ui_draw_down_glyph(int x, int y, int invert);
int  ui_folder_lock_w(void);
int  ui_folder_lock_h(void);
void ui_draw_folder_lock(int x, int y, int invert);
int  ui_icon_lock_w(void);
int  ui_icon_lock_h(void);
void ui_draw_icon_lock(int x, int y, int invert);
int  ui_icon_lock_16_w(void);
int  ui_icon_lock_16_h(void);
void ui_draw_icon_lock_16(int x, int y, int invert);
/* Lower right of an icon. icon is the bitmap size, 32 or 16.
 * A 16 px icon uses icon_lock_16.png. */
void ui_draw_icon_lock_badge(int x, int y, int icon, int invert);
void ui_draw_folder_lock_badge(int x, int y, int icon, int invert);
/* Taller of the two list-view badges. Both fit in a 16 px row. */
int  ui_list_lock_badge_h(void);
int  ui_df_glyph_w(void);
int  ui_df_glyph_h(void);
void ui_draw_df_glyph(int x, int y, int invert);
/* Sound-window marks. gfx/glyphs/play.png, pause.png, and stop.png.
 * invert is set while the button is pressed. */
int  ui_play_glyph_w(void);
int  ui_play_glyph_h(void);
void ui_draw_play_glyph(int x, int y, int invert);
int  ui_pause_glyph_w(void);
int  ui_pause_glyph_h(void);
void ui_draw_pause_glyph(int x, int y, int invert);
int  ui_stop_glyph_w(void);
int  ui_stop_glyph_h(void);
void ui_draw_stop_glyph(int x, int y, int invert);
/* Previous and next track. gfx/glyphs/prev.png and next.png.
 * The sound window draws these only while a disc is loaded. */
int  ui_prev_glyph_w(void);
int  ui_prev_glyph_h(void);
void ui_draw_prev_glyph(int x, int y, int invert);
int  ui_next_glyph_w(void);
int  ui_next_glyph_h(void);
void ui_draw_next_glyph(int x, int y, int invert);
/* Help history arrows. Separate from the audio CD track marks. */
int ui_help_back_glyph_w(void);
int ui_help_back_glyph_h(void);
void ui_draw_help_back_glyph(int x, int y, int invert);
int ui_help_forward_glyph_w(void);
int ui_help_forward_glyph_h(void);
void ui_draw_help_forward_glyph(int x, int y, int invert);
void ui_draw_label(int cx, int y, const char *s, int selected);

int  ui_cursors_init(void);
void ui_cursors_rebuild(void);
void ui_cursors_shutdown(void);
void ui_cursor_set(UiCursorKind k);
void ui_cursor_update(int mx, int my);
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
int  ui_menu_hit_title(int mx, int my);
void ui_menu_open(int idx);
void ui_menu_close(void);
void ui_menu_set_blink(int count);
/* Blink a chosen pulldown row with the menu blink count. paint(0)
 * draws that row normal and paint(1) draws it inverted. paint
 * invalidates the row. A count of 0 returns without painting. The
 * list stays open; the caller closes it and applies the choice. */
void ui_choice_blink(void (*paint)(int inverted, void *ctx), void *ctx);
int  ui_menu_handle_key(GrEvent *ev);
void ui_menu_pulldown_rect(int idx, int *x, int *y, int *w, int *h);

void ui_dialog_move(int mx, int my);
void ui_dialog_press(int mx, int my, long time, int shift);
void ui_dialog_release(int mx, int my);
int  ui_dialog_handle_key(GrEvent *ev);

void ui_scroll_press(UiWindow *w, int mx, int my);
void ui_scroll_move(int mx, int my);
void ui_scroll_release(void);
/* Mouse-up ends a held scrollbar arrow. */
void ui_scroll_arrow_up(void);
/* -1 when no arrow repeat is waiting. Otherwise the next step's time. */
long ui_scroll_repeat_ms(void);
void ui_scroll_repeat_tick(void);
int  ui_thumb_len(int track, int visible, int content);
int  ui_thumb_pos(int track, int thumb, int scroll, int visible, int content);
/* Vertical System 6 bar. scroll, visible, and content share one unit. */
/* pressed: 0 none, 1 up arrow, 2 down arrow. That button is filled black. */
void ui_draw_vscroll(int x, int y, int h, int scroll, int visible, int content,
                     int pressed);

void icons_init(void);
GrColor icon_color(unsigned char pix, int invert);
GrColor icons_ega(int index);
const UiIcon *icon_folder(void);
const UiIcon *icon_program(void);
const UiIcon *icon_document(void);
const UiIcon *icon_file(void);
const UiIcon *icon_image(void);
const UiIcon *icon_sound(void);
const UiIcon *icon_midi(void);
const UiIcon *icon_zip(void);
const UiIcon *icon_disk(void);
/* Folder, program, picture, MIDI, other sound, zip archive, editable text,
 * or a plain file. A directory keeps the folder icon. */
const UiIcon *icon_for_name(int is_dir, const char *name);
const UiIcon *icon_floppy(void);
const UiIcon *icon_cdrom(void);
/* Audio CD track. Not a file, so it is not chosen by name. */
const UiIcon *icon_track(void);
const UiIcon *icon_trash(void);
const UiIcon *icon_alert(void);
const UiIcon *icon_info(void);
const UiIcon *icon_error(void);
const UiIcon *icon_finder(void);
/* Search window mark. Art is gfx/icons/search.png. */
const UiIcon *icon_search(void);
const UiIcon *icon_settings(int page);

void patterns_init(void);
void patterns_set_desktop(int color, int pattern);
void patterns_rebind(void);
void patterns_preview(int x1, int y1, int x2, int y2, int color, int pattern);

#endif
