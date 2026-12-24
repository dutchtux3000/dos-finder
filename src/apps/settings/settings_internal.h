#ifndef FINDER_SETTINGS_INTERNAL_H
#define FINDER_SETTINGS_INTERNAL_H

#include "platform/plat.h"
#include "shell/prefs.h"
#include "ui/finderui.h"

/* Shared window geometry and control IDs for the Settings sections. */
#define SET_IN       12
#define SET_POP_W    144
#define SET_TRACK_W  120
#define SET_BOX      UI_CHECKBOX_SIZE

enum {
    HIT_NONE = 0,
    HIT_PAGES,
    HIT_DELAY,
    HIT_RATE,
    HIT_BLINK,
    HIT_KEYTEST,
    HIT_RES,
    HIT_BPP,
    HIT_SAVER,
    HIT_SAVERMIN,
    HIT_SAVERSTYLE,
    HIT_SPEED,
    HIT_DBL,
    HIT_SWAP_BUTTONS,
    HIT_WHEEL,
    HIT_SAMPLE,
    HIT_COLOR,
    HIT_PAT,
    HIT_DARK,
    HIT_TIMEFORMAT,
    HIT_DATEFORMAT,
    HIT_TIMEZONE,
    HIT_SECONDS,
    HIT_DRAG,
    HIT_FOLDERVIEW,
    HIT_REMEMBER,
    HIT_CLEAR_VIEWS,
    HIT_SCROLL,
    HIT_MENUBLINK,
    HIT_PIN_LIST,
    HIT_PIN_UP,
    HIT_PIN_DOWN,
    HIT_PIN_ADD,
    HIT_PIN_REMOVE,
    HIT_OPEN_APPS,
    HIT_ASSOC,
    HIT_REFRESH,
    HIT_BAR,
    HIT_DEFAULTS,
    HIT_CANCEL,
    HIT_APPLY,
    HIT_OK
};

enum {
    POP_NONE = 0,
    POP_RES = 1,
    POP_BPP = 2,
    POP_TIMEFORMAT,
    POP_DATEFORMAT,
    POP_TIMEZONE,
    POP_FOLDERVIEW,
    POP_SAVERSTYLE
};

enum {
    PAGE_GENERAL,
    PAGE_APPLICATIONS,
    PAGE_SCREEN,
    PAGE_MOUSE,
    PAGE_KEYBOARD,
    PAGE_DATETIME,
    PAGE_NETWORK,
    PAGE_COUNT
};
typedef struct {
    int cx, cy, cw, ch;
    int py, vy, vh, bar_x;
    int footer_y, separator_y;
    int icon_x, icon_y, icon_h;
    int key_x, key_y, field_y;
    int gx, gw;
    int screen_y, mouse_y, desk_y, datetime_y, perf_y;
    int pop_x, res_y, bpp_y;
    int saver_y, saverstyle_y, minutes_x, minutes_field_x, minutes_plus_x,
        minutes_unit_x;
    int slow_x, speed_x, speed_y, dbl_y, swap_buttons_y, wheel_y;
    int fast_x, ms_x, test_x, test_y;
    int color_x, color_y, pat_x, pat_y, dark_y;
    int prev_x, prev_y;
    int sec_x, sec_y;
    int time_y, date_y, zone_y;
    int drag_x, drag_y;
    int files_y, folderview_y, clear_views_x, clear_views_y, remember_y;
    int live_x, live_y;
    int menu_y;
    int df_y, pin_x, pin_y, pin_w, up_x, up_y, down_y;
    int add_x, add_y, remove_x, open_x, open_y;
    int assoc_y, assoc_x, assoc_w;
    int network_y, network_h, refresh_y;
} SetLay;

typedef struct {
    int height;
    void (*layout)(SetLay *L);
    int (*hit)(const SetLay *L, int mx, int my, int *idx);
    const int *focus_chain;
    int focus_count;
    int (*focus_bounds)(const SetLay *L, int focus, int *y, int *h);
    void (*defaults)(const FinderPrefs *defaults);
    void (*activate)(UiWindow *w, int focus);
} SettingsPage;

extern const SettingsPage settings_general;
extern const SettingsPage settings_applications;
extern const SettingsPage settings_screen;
extern const SettingsPage settings_mouse;
extern const SettingsPage settings_keyboard;
extern const SettingsPage settings_datetime;
extern const SettingsPage settings_network;

void settings_draw_general(const SetLay *L, int focus);
void settings_draw_applications(const SetLay *L, int focus);
void settings_draw_screen(const SetLay *L, int focus);
void settings_draw_mouse(const SetLay *L, int focus);
void settings_draw_keyboard(const SetLay *L, int focus);
void settings_draw_datetime(const SetLay *L, int focus);
void settings_draw_network(const SetLay *L, int focus);

extern FinderPrefs settings_draft;
extern int settings_remember;
extern int settings_hit;
extern int settings_over;
extern int settings_popup;

void settings_layout(const UiWindow *w, SetLay *L);
int settings_window_index(const UiWindow *w);
void settings_invalidate(UiWindow *w);
int settings_hit_popup(const SetLay *L, int mx, int my, int which);
void settings_draw_check(int x, int y, int on, int hit);
void settings_draw_slider_steps(int x, int y, int value, int last);
int settings_font8_width(const char *s);

void settings_restore_dark(void);
const char *settings_folder_view_label(int row);
int settings_general_key(UiWindow *w, int focus, long k);

void settings_applications_reset(void);
void settings_applications_refresh(void);
int settings_applications_tick(const UiState *ui, long now);
int settings_applications_scroll_press(UiWindow *w, int mx, int my);
int settings_applications_scroll_active(void);
void settings_applications_scroll_move(UiWindow *w, int mx, int my);
void settings_applications_scroll_release(UiWindow *w);
void settings_applications_cancel_scroll(void);
int settings_applications_row_press(UiWindow *w, int hit, int idx, long t);
int settings_applications_key(UiWindow *w, int focus, long k);
int settings_applications_wheel(const SetLay *L, int mx, int my, int dy);

void settings_restore_drag(void);
void settings_restore_scroll(void);
void settings_minutes_set(int value, int select_all);
void settings_minutes_edit(int value, int select_all);
int settings_minutes_ibeam(const SetLay *L, int mx, int my);
const UiTextField *settings_minutes_field(void);
void settings_minutes_press(const SetLay *L, int idx, int mx, int my, long t,
                            int shift);
int settings_minutes_move(UiWindow *w, const SetLay *L, int mx);
int settings_minutes_key(UiWindow *w, const UiInputEvent *ev);
int settings_screen_pop_count(int pop);
const char *settings_screen_pop_label(int pop, int row);
int settings_screen_pop_selected(int pop);
void settings_screen_pop_choose(int pop, int row);

void settings_mouse_reset(void);
void settings_restore_wheel(void);
void settings_mouse_sample(int mx, int my, long t);
void settings_mouse_slider(const SetLay *L, int hit, int mx);
int settings_mouse_key(int focus, long k);

void settings_keyboard_reset(void);
void settings_keyboard_preview(UiWindow *w, int focused);
int settings_keyboard_ibeam(UiWindow *w, const SetLay *L, int mx, int my);
const UiTextField *settings_keyboard_field(void);
void settings_keyboard_press(const SetLay *L, int mx, int my, long t, int shift);
void settings_keyboard_move(UiWindow *w, const SetLay *L, int mx);
int settings_keyboard_test_key(UiWindow *w, const UiInputEvent *ev);
void key_slider_mouse(const SetLay *L, int hit, int mx);
int settings_key_slider_key(int hit, long k);

void settings_preview_clock(void);
void settings_restore_clock(void);

void settings_network_reset(void);
void settings_network_release(void);
void settings_network_refresh(UiWindow *w);

#endif
