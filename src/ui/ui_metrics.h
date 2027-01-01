#ifndef FINDER_UI_METRICS_H
#define FINDER_UI_METRICS_H

/* Actual framebuffer after GrSetMode. Default request is 640x480;
 * optional VESA 800x600 and 1024x768. */
int ui_screen_width(void);
int ui_screen_height(void);

#define UI_SCREEN_W          ui_screen_width()
#define UI_SCREEN_H          ui_screen_height()
#define UI_MENUBAR_H         20
#define UI_MENU_PAD_X        8
/* Title highlight hangs this far past the glyphs. The pulldown shares that left edge. */
#define UI_MENU_HILITE_PAD   4
#define UI_TITLEBAR_H        19
#define UI_CLOSEBOX          11
/* Inner edge of the frame, then 1 px gap, 6 px stripe, 1 px gap. */
#define UI_CLOSEBOX_INSET    8
#define UI_ZOOMBOX           11
#define UI_ZOOMBOX_INSET     8
#define UI_ZOOMBOX_INNER_W   7
/* Bottom edge lands on the fourth title pinstripe. */
#define UI_ZOOMBOX_INNER_H   7
#define UI_ZOOM_MARGIN       2
/* 17 px of counts under the title rule, then black / white / black.
 * Files Window.png. The lower rule is the vertical scrollbar's top edge. */
#define UI_INFOSTRIP_H       20
#define UI_SCROLL_W          16
#define UI_GROWBOX           16
#define UI_ARROW             16
/* Held arrow: wait, then repeat until that end or the button goes up. */
#define UI_SCROLL_ARROW_DELAY  250
#define UI_SCROLL_ARROW_REPEAT 50
#define UI_FRAME             1
#define UI_WINDOW_MIN_W      128
#define UI_WINDOW_MIN_H      80
#define UI_ICON              32
#define UI_ICON_LABEL_H      24
/* Gap under the bitmap, then space inside the label on every side. */
#define UI_ICON_LABEL_GAP    4
#define UI_ICON_LABEL_PAD_X  4
#define UI_ICON_LABEL_PAD_Y  2
#define UI_ICON_GRID_W       80
#define UI_ICON_GRID_H       64
/* Space above a folder icon. The icon is centered in its cell, so a
 * caption keeps that same gap on the left. A 15-cell line can still
 * reach 33 px left of the bitmap. */
#define UI_ICON_VIEW_PAD     16
#define UI_ICON_VIEW_X       (UI_ICON_VIEW_PAD + (UI_ICON_GRID_W - UI_ICON) / 2)
#define UI_ICON_LABEL_OVERHANG ((15 * 6 + 2 * UI_ICON_LABEL_PAD_X) / 2 - UI_ICON / 2)
#define UI_DESK_RIGHT        24
#define UI_DESK_GAP          8
#define UI_SHADOW            2
#define UI_DIALOG_FRAME      5
#define UI_CHECKBOX_SIZE     12
#define UI_SLIDER_THUMB      11
#define UI_BTN_H             20
#define UI_BTN_W             62
#define UI_DEFAULT_RING      4
#define UI_MENU_ITEM_H       16
#define UI_POPUP_SCROLL_H   12
#define UI_MENU_SEP_H        6
#define UI_MENU_MIN_W        160
#define UI_DIALOG_W          420
#define UI_DIALOG_H_ALERT    140
#define UI_DIALOG_H_CONFIRM  140
#define UI_DIALOG_H_PROMPT   160
#define UI_DIALOG_ICON       32
#define UI_DIALOG_ICON_X     20
#define UI_DIALOG_TEXT_X     64
#define UI_DIALOG_TEXT_Y     24
#define UI_DIALOG_BTN_Y_OFF  28
#define UI_DIALOG_BTN_GAP    16
#define UI_ROUND_R           4
/* Progress height follows the number of caller-supplied lines. */
#define UI_PROGRESS_W        360
#define UI_PROGRESS_H        100
#define UI_PROGRESS_BAR_H    12
#define UI_PROGRESS_BAR_X    16
#define UI_BOOT_W            360
#define UI_BOOT_H            108
#define UI_BOOT_BAR_X        24
#define UI_PROGRESS_Y        42
/* 360 leaves room for the CPU value in PC6x8.
 * Build date is PC8x8 plus PC6x8, 2 px under the version. The year
 * is PC8x8, 4 px under that. An extra 8 px sits above Graphics.
 * Content with the CPU row is 201 px: icon pad 8 + icon 32 + 4,
 * the 8 px year drop, the 8 px gap above Graphics, then the body
 * through Virtual available (two extra 8 px gaps), 8 px, a 1 px
 * rule, 8 px, the 20 px button, and 8 px. The outer height adds the
 * 19 px title bar and the 2 px frame. Without the CPU row the
 * window is 12 px shorter. */
#define UI_ABOUT_W           480
#define UI_ABOUT_H           234
/* License text window. Lines wider than the content scroll sideways. */
#define UI_LICENSE_W         560
#define UI_LICENSE_H         320
/* Info height follows the visible groups. */
#define UI_INFO_W            400
/* Screen, Mouse, Desktop, and Performance, then the button row. */
#define UI_SETTINGS_W        448
#define UI_SETTINGS_H        380
#define UI_DESK_PATTERNS     10
#define UI_PICKER_W          420
#define UI_PICKER_H          280
#define UI_PICKER_LIST_H     16
#define UI_PICKER_DIRBTN_W   160
#define UI_PICKER_DIRBTN_H   20
#define UI_PICKER_BTN_W      80
#define UI_FIELD_H           16
#define UI_SCROLL_THUMB_MIN  16
#define UI_LIST_ROW_H        16
#define UI_LIST_HEADER_H     16
#define UI_LIST_ICON         16
#define UI_LIST_COL_NAME     200
#define UI_LIST_COL_SIZE     72
#define UI_LIST_COL_KIND     98
#define UI_LIST_COL_DATE     72
#define UI_LIST_COMMENT_CHARS 64
#define UI_LIST_COL_COMMENT  200
#define UI_MENU_TITLE_GAP    12

#endif
