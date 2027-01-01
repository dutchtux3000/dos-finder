#ifndef FINDER_PREFS_H
#define FINDER_PREFS_H

#include "platform/timezone.h"
#include "shell/types.h"

#define PREFS_KEY_DELAY_N       5
#define PREFS_KEY_RATE_N        7
#define PREFS_KEY_DELAY_DEFAULT 250
#define PREFS_KEY_RATE_DEFAULT  20

#define APP_PIN_MAX 12
#define APP_ID_N 13
#define APP_EXT_N 13
#define APP_ASSOC_MAX 48

#define PREFS_SPEED_N   9
#define PREFS_DBL_MIN   100
#define PREFS_DBL_MAX   900

enum {
    PREFS_FOLDER_VIEW_ICON,
    PREFS_FOLDER_VIEW_NAME,
    PREFS_FOLDER_VIEW_SIZE,
    PREFS_FOLDER_VIEW_KIND,
    PREFS_FOLDER_VIEW_DATE,
    PREFS_FOLDER_VIEW_N
};

enum { PREFS_SAVER_BLANK, PREFS_SAVER_ICONS, PREFS_SAVER_DVD, PREFS_SAVER_N };

/* mouse 0 is slowest, 4 is 1:1 (the v1 speed), 8 is fastest.
 * dblclick_ms is snapped to 100 ms steps from 100 to 900. Default 500.
 * color is an EGA index 0..15. pattern is 0..UI_DESK_PATTERNS-1.
 * pattern 0 on white is the v1 50% dither.
 * seconds is 1 when the menu-bar clock shows seconds.
 * wrap is 1 when document windows soft-wrap to the window width.
 * The Text Editor saves it. This field is the live copy.
 * livedrag is 1 when a title-bar drag or grow-box resize changes the
 * window every frame. 0 draws an XOR outline and applies it on release.
 * livescroll is 1 when a scrollbar thumb moves the content with the
 * pointer. 0 moves the thumb and updates the content on release.
 * Folders, pictures, documents, the license window, and the Open/Save
 * list follow it. The default is 1.
 * keydelay is 1000/750/500/250 ms or 0 (Off, default 250), keyrate is
 * 2/6/10/15/20/30 per second or 0 (Off, default 20). Off removes
 * Finder throttling; the host/BIOS still limits input. blink is 0 (Off) or
 * 800/500/300/200 ms per visible/hidden phase (default 500).
 * soundbg is 1 when a file keeps playing after its window is no
 * longer front. 0 (the default) pauses a file until that window
 * is front again. A playing disc ignores this and keeps playing.
 * A modal alert does not count as leaving the window.
 * wheel is 1 (the default) when a notch scrolls the view under
 * the pointer. 0 drops every wheel event.
 * dark is 1 when windows, controls, text, and lines swap black
 * and white. Glyphs swap black and white too, except the DOS
 * Finder mark in the menu bar. Icons, shadows, the desktop,
 * picture pixels, and the mouse pointer stay. The default is 0. */
typedef struct FinderPrefs {
    int width;
    int height;
    int bpp;
    int mouse;
    int swapbuttons; /* 1 exchanges left and right mouse buttons. Default 0. */
    int dblclick_ms;
    int color;
    int pattern;
    int hour12;     /* 0: 24-hour (default), 1: 12-hour with AM/PM. */
    int dateformat; /* UI_DATE_FORMAT_N choices; default DD-MM-YYYY. */
    int seconds;
    PlatTimeZone timezone;
    int saver;      /* Off by default; starts after savermin idle minutes. */
    int savermin;   /* 1..60, default 15. */
    int saverstyle; /* Blank, Random Icons, or DVD. */
    int wrap;
    int livedrag;
    int livescroll;
    int keydelay;
    int keyrate;
    int blink;
    int menublink;    /* Chosen menu row blinks: 0..3, default 3. */
    int showhidden;   /* Files windows and file pickers. */
    int showcomments; /* List-view Comment column. One setting for every window. */
    int folderview;   /* Default Files window layout and initial sort preset. */
    int soundbg;      /* 1 keeps a file playing when its window is not front. */
    int mutemaster, mutepcm, mutemidi, mutecd; /* Default off; levels retained. */
    int volmaster, volpcm, volmidi, volcd;     /* 0..31, default full. */
    int wheel;     /* 1 scrolls the view under the pointer. Default 1. */
    int menutitle; /* 1 shows the program title after DF. Default 0. */
    int app_pin_count;
    char app_pins[APP_PIN_MAX][APP_ID_N];
    int dark; /* 1 swaps chrome, text, lines, and glyphs. The DF mark stays. */
    /* User overrides. assocN is EXT,BUNDLE.APP. An empty count uses the
     * factory mapping. A missing bundle is kept so reinstalling restores it. */
    int assoc_count;
    char assoc_ext[APP_ASSOC_MAX][APP_EXT_N];
    char assoc_app[APP_ASSOC_MAX][APP_ID_N];
} FinderPrefs;

extern const int prefs_key_delays[PREFS_KEY_DELAY_N];
extern const int prefs_key_rates[PREFS_KEY_RATE_N];
extern const int prefs_blink_rates[5];
int prefs_step_index(int value, const int *steps, int n);

void prefs_defaults(FinderPrefs *p);
void prefs_sanitize(FinderPrefs *p);
void prefs_get(FinderPrefs *out);
PlatTimeZone prefs_get_timezone(void);
void prefs_set(const FinderPrefs *in);
void prefs_load(void);
int prefs_save(void);
/* 1 while FINDER.INI still owns wrap. Migration clears it after the
 * editor store commits, and a later save then omits the key. */
void prefs_set_wrap_legacy(int keep);
int prefs_wrap_in_file(void);
/* 1 while FINDER.INI still owns soundbg. The sound store takes it. */
void prefs_set_soundbg_legacy(int keep);
int prefs_soundbg_in_file(void);
/* 1 while FINDER.INI still owns mixer levels. APPDATA/AUDIO.INI takes them. */
void prefs_set_levels_legacy(int keep);
int prefs_levels_in_file(void);
int prefs_menu_title_enabled(void);
int prefs_show_hidden(void);
int prefs_show_comments(void);
/* Startup metadata is independent of editable settings and page defaults. */
int prefs_first_help_seen(void);
int prefs_mark_first_help_seen(void);
/* Mouse speed, double-click, and desktop pattern. Call after GrEventInit
 * and after icons_init. GrEventInit resets the speed to 1:1. */
void prefs_apply(void);

#endif
