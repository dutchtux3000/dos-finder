#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apps/settings/settings_internal.h"
#include "host/app_module.h"
#include "host/assoc.h"
#include "res/resources.h"
#include "shell/app.h"

#define SET_OPEN_APPS_LBL "Open Applications Folder"
#define SET_OPEN_APPS_W  208
#define SET_LIST_ROW     16
#define SET_LIST_VIS     6
#define SET_LIST_H       (SET_LIST_VIS * SET_LIST_ROW + 2)
#define SET_APPS_TOP     16
#define SET_DF_LIST_DY   20
#define SET_DF_BTN_GAP   8
#define SET_ADD_W        56
#define SET_REMOVE_W     80
#define SET_DF_H         (SET_DF_LIST_DY + SET_LIST_H + SET_DF_BTN_GAP + UI_BTN_H + SET_IN)
#define SET_OPEN_GAP     8
#define SET_ASSOC_GAP    16
#define SET_ASSOC_LIST_DY 20
#define SET_ASSOC_H      (SET_ASSOC_LIST_DY + SET_LIST_H + SET_IN)
#define SET_APPS_H       (SET_APPS_TOP + SET_DF_H + SET_OPEN_GAP + UI_BTN_H \
                          + SET_ASSOC_GAP + SET_ASSOC_H + 16)
#define SET_ASSOC_CAP    96

enum { LIST_NONE = 0, LIST_PIN = 1, LIST_ASSOC = 2 };
static int g_pin_sel = -1;
static int g_pin_top;
static int g_assoc_sel = -1;
static int g_assoc_top;
static int g_list_which;
static int g_list_part;
static int g_list_grab;
static int g_list_pending;
static int g_list_over;
static long g_list_next;
static int g_pin_names_ok;
static char g_pin_name[APP_PIN_MAX][80];
static int g_assoc_click = -1;
static long g_assoc_click_t;
static int g_assoc_ready;
static int g_assoc_n;
static char g_assoc_ext[SET_ASSOC_CAP][APP_EXT_N];
static char g_assoc_label[SET_ASSOC_CAP][ASSOC_LABEL_N];
static void
ensure_pin_names(void)
{
    FinderAppEntry *apps;
    int count, i, j;

    if (g_pin_names_ok) {
        return;
    }
    g_pin_names_ok = 1;
    count = 0;
    apps = calloc((size_t)APP_CATALOG_MAX, sizeof(*apps));
    if (apps != NULL) {
        count = app_catalog_read(apps, APP_CATALOG_MAX);
    }
    for (i = 0; i < settings_draft.app_pin_count && i < APP_PIN_MAX; i++) {
        g_pin_name[i][0] = '\0';
        for (j = 0; j < count; j++) {
            if (plat_pathcasecmp(apps[j].id, settings_draft.app_pins[i]) == 0) {
                snprintf(g_pin_name[i], sizeof(g_pin_name[i]), "%s", apps[j].name);
                break;
            }
        }
        if (g_pin_name[i][0] == '\0') {
            snprintf(g_pin_name[i], sizeof(g_pin_name[i]), "%s (missing)",
                     settings_draft.app_pins[i]);
        }
    }
    free(apps);
}

static void
ensure_assoc_rows(void)
{
    if (g_assoc_ready) {
        return;
    }
    g_assoc_n = assoc_extension_rows(&settings_draft, g_assoc_ext, g_assoc_label,
                                     SET_ASSOC_CAP);
    g_assoc_ready = 1;
    if (g_assoc_n < 1) {
        g_assoc_sel = -1;
        g_assoc_top = 0;
        return;
    }
    if (g_assoc_sel >= g_assoc_n) {
        g_assoc_sel = g_assoc_n - 1;
    }
    if (g_assoc_sel < 0) {
        g_assoc_sel = 0;
    }
}

static void
reveal_row(int *top, int sel, int count)
{
    int max_top;

    if (sel < 0) {
        return;
    }
    if (*top > sel) {
        *top = sel;
    }
    if (sel >= *top + SET_LIST_VIS) {
        *top = sel - SET_LIST_VIS + 1;
    }
    max_top = count - SET_LIST_VIS;
    if (max_top < 0) {
        max_top = 0;
    }
    if (*top > max_top) {
        *top = max_top;
    }
    if (*top < 0) {
        *top = 0;
    }
}

/* Keep a scrolled list where the user left it. Selection changes call
 * reveal_row. Painting only stops the offset from running past the end. */
static void
clamp_row_top(int *top, int count)
{
    int max_top;

    max_top = count - SET_LIST_VIS;
    if (max_top < 0) {
        max_top = 0;
    }
    if (*top > max_top) {
        *top = max_top;
    }
    if (*top < 0) {
        *top = 0;
    }
}

static void
sync_list_tops(void)
{
    if (settings_draft.app_pin_count < 1) {
        g_pin_sel = -1;
        g_pin_top = 0;
    } else if (g_pin_sel >= settings_draft.app_pin_count) {
        g_pin_sel = settings_draft.app_pin_count - 1;
    }
    clamp_row_top(&g_pin_top, settings_draft.app_pin_count);
    clamp_row_top(&g_assoc_top, g_assoc_n);
}

static void
draw_row_list(int x, int y, int w, int count, int top, int sel, int focused,
              char labels[][80], int scroll, int part)
{
    int i, row, iy, text_w;
    UiColor fg, bg;

    if (w < UI_SCROLL_W + 4) {
        return;
    }
    text_w = w - UI_SCROLL_W;
    ui_fill_white(x, y, x + w - 1, y + SET_LIST_H - 1);
    ui_rect(x, y, x + w - 1, y + SET_LIST_H - 1, ui_color_black());
    ui_clip_push(x + 1, y + 1, x + text_w - 1, y + SET_LIST_H - 2);
    for (i = 0; i < SET_LIST_VIS; i++) {
        row = top + i;
        if (row >= count) {
            break;
        }
        iy = y + 1 + i * SET_LIST_ROW;
        if (row == sel) {
            fg = ui_color_white();
            bg = ui_color_black();
            ui_fill_black(x + 1, iy, x + text_w - 1, iy + SET_LIST_ROW - 1);
        } else {
            fg = ui_color_black();
            bg = ui_color_white();
        }
        ui_text(x + 4, iy + (SET_LIST_ROW - ui_text_height()) / 2, labels[row], fg, bg);
    }
    ui_clip_pop();
    if (focused) {
        ui_draw_focus_outline(x, y, w, SET_LIST_H, UI_DEFAULT_RING);
    }
    ui_draw_vscroll(x + text_w, y, SET_LIST_H, scroll, SET_LIST_VIS * SET_LIST_ROW,
                    count > SET_LIST_VIS ? count * SET_LIST_ROW
                                         : SET_LIST_VIS * SET_LIST_ROW,
                    part);
}

static void
draw_action_button(int x, int y, int w, const char *label, int hit, int focused,
                   int disabled)
{
    if (disabled) {
        ui_draw_button_disabled(x, y, w, UI_BTN_H, label);
        if (focused) {
            ui_draw_focus_outline(x, y, w, UI_BTN_H, UI_DEFAULT_RING);
        }
        return;
    }
    ui_draw_button(x, y, w, UI_BTN_H, label, settings_hit == hit && settings_over,
                   focused);
}

static int
pin_can_up(void)
{
    return g_pin_sel > 0;
}

static int
pin_can_down(void)
{
    return g_pin_sel >= 0 && g_pin_sel + 1 < settings_draft.app_pin_count;
}

static int
pin_can_remove(void)
{
    return g_pin_sel >= 0 && g_pin_sel < settings_draft.app_pin_count;
}

void
settings_draw_applications(const SetLay *L, int focus)
{
    int up_off, down_off, remove_off;
    int up_part, assoc_part, pin_scroll, assoc_scroll;

    ensure_pin_names();
    ensure_assoc_rows();
    sync_list_tops();
    ui_draw_group(L->gx, L->df_y, L->gw, SET_DF_H, "DOS-finder menu");
    up_part = 0;
    pin_scroll = g_pin_top * SET_LIST_ROW;
    if (g_list_which == LIST_PIN && g_list_over) {
        up_part = g_list_part;
    }
    if (g_list_which == LIST_PIN && g_list_part == 3) {
        pin_scroll = g_list_pending;
    }
    draw_row_list(L->pin_x, L->pin_y, L->pin_w, settings_draft.app_pin_count, g_pin_top,
                  g_pin_sel, focus == HIT_PIN_LIST, g_pin_name, pin_scroll, up_part);
    up_off = !pin_can_up();
    down_off = !pin_can_down();
    ui_draw_glyph_button(L->up_x, L->up_y, UI_BTN_H, UI_BTN_H, ui_draw_move_up_glyph,
                         ui_move_up_glyph_w(), ui_move_up_glyph_h(),
                         settings_hit == HIT_PIN_UP && settings_over && !up_off, up_off,
                         focus == HIT_PIN_UP);
    ui_draw_glyph_button(L->up_x, L->down_y, UI_BTN_H, UI_BTN_H,
                         ui_draw_move_down_glyph, ui_move_down_glyph_w(),
                         ui_move_down_glyph_h(),
                         settings_hit == HIT_PIN_DOWN && settings_over && !down_off,
                         down_off, focus == HIT_PIN_DOWN);
    if (up_off && focus == HIT_PIN_UP) {
        ui_draw_focus_outline(L->up_x, L->up_y, UI_BTN_H, UI_BTN_H, UI_DEFAULT_RING);
    }
    if (down_off && focus == HIT_PIN_DOWN) {
        ui_draw_focus_outline(L->up_x, L->down_y, UI_BTN_H, UI_BTN_H, UI_DEFAULT_RING);
    }
    draw_action_button(L->add_x, L->add_y, SET_ADD_W, "Add", HIT_PIN_ADD,
                       focus == HIT_PIN_ADD, 0);
    remove_off = !pin_can_remove();
    draw_action_button(L->remove_x, L->add_y, SET_REMOVE_W, "Remove", HIT_PIN_REMOVE,
                       focus == HIT_PIN_REMOVE, remove_off);
    draw_action_button(L->open_x, L->open_y, SET_OPEN_APPS_W, SET_OPEN_APPS_LBL,
                       HIT_OPEN_APPS, focus == HIT_OPEN_APPS, 0);
    ui_draw_group(L->gx, L->assoc_y, L->gw, SET_ASSOC_H, "File Associations");
    assoc_part = 0;
    assoc_scroll = g_assoc_top * SET_LIST_ROW;
    if (g_list_which == LIST_ASSOC && g_list_over) {
        assoc_part = g_list_part;
    }
    if (g_list_which == LIST_ASSOC && g_list_part == 3) {
        assoc_scroll = g_list_pending;
    }
    draw_row_list(L->assoc_x, L->assoc_y + SET_ASSOC_LIST_DY, L->assoc_w, g_assoc_n,
                  g_assoc_top, g_assoc_sel, focus == HIT_ASSOC, g_assoc_label,
                  assoc_scroll, assoc_part);
}

static int
list_row_count(int which)
{
    if (which == LIST_PIN) return settings_draft.app_pin_count;
    return g_assoc_n;
}

static void
list_bar_box(const SetLay *L, int which, int *x, int *y)
{
    if (which == LIST_PIN) {
        *x = L->pin_x + L->pin_w - UI_SCROLL_W;
        *y = L->pin_y;
        return;
    }
    *x = L->assoc_x + L->assoc_w - UI_SCROLL_W;
    *y = L->assoc_y + SET_ASSOC_LIST_DY;
}

static int
list_content_px(int count)
{
    if (count > SET_LIST_VIS) return count * SET_LIST_ROW;
    return SET_LIST_VIS * SET_LIST_ROW;
}

static void
list_scroll_to(int which, int value)
{
    int count, max_top, top, *slot;

    count = list_row_count(which);
    max_top = count - SET_LIST_VIS;
    if (max_top < 0) {
        max_top = 0;
    }
    if (value < 0) {
        value = 0;
    }
    top = value / SET_LIST_ROW;
    if (top > max_top) {
        top = max_top;
    }
    if (top < 0) {
        top = 0;
    }
    slot = which == LIST_PIN ? &g_pin_top : &g_assoc_top;
    if (*slot != top) {
        *slot = top;
        settings_invalidate(NULL);
    }
}

static int
list_bar_at(const SetLay *L, int mx, int my)
{
    int x, y;

    list_bar_box(L, LIST_PIN, &x, &y);
    if (ui_in_rect(mx, my, x, y, UI_SCROLL_W, SET_LIST_H)) return LIST_PIN;
    list_bar_box(L, LIST_ASSOC, &x, &y);
    if (ui_in_rect(mx, my, x, y, UI_SCROLL_W, SET_LIST_H)) return LIST_ASSOC;
    return LIST_NONE;
}

int
settings_applications_scroll_press(UiWindow *w, int mx, int my)
{
    SetLay L;
    UiState *ui;
    int which, x, y, count, track, thumb, pos, content, scroll, visible;

    settings_layout(w, &L);
    if (!ui_in_rect(mx, my, L.gx - 2, L.vy, L.gw + 4, L.vh)) return 0;
    which = list_bar_at(&L, mx, my);
    if (which == LIST_NONE) return 0;
    list_bar_box(&L, which, &x, &y);
    count = list_row_count(which);
    content = list_content_px(count);
    visible = SET_LIST_VIS * SET_LIST_ROW;
    scroll = (which == LIST_PIN ? g_pin_top : g_assoc_top) * SET_LIST_ROW;
    track = SET_LIST_H - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, visible, content);
    g_list_which = which;
    g_list_over = 1;
    g_list_part = 0;
    g_list_pending = scroll;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = settings_window_index(w);
    if (thumb <= 0) {
        g_list_over = 0;
        return 1;
    }
    pos = y + UI_ARROW + ui_thumb_pos(track, thumb, scroll, visible, content);
    g_list_part = 4;
    if (my < y + UI_ARROW) {
        g_list_part = 1;
    } else if (my >= y + SET_LIST_H - UI_ARROW) {
        g_list_part = 2;
    } else if (my >= pos && my < pos + thumb) {
        g_list_part = 3;
        g_list_grab = my - pos;
    } else {
        list_scroll_to(which, scroll + (my < pos ? -1 : 1) * (visible - SET_LIST_ROW));
    }
    if (g_list_part == 1 || g_list_part == 2) {
        list_scroll_to(which,
                       scroll + (g_list_part == 1 ? -SET_LIST_ROW : SET_LIST_ROW));
        g_list_next = ui_now_ms() + UI_SCROLL_ARROW_DELAY;
    }
    settings_invalidate(w);
    return 1;
}

void
settings_applications_scroll_move(UiWindow *w, int mx, int my)
{
    SetLay L;
    int x, y, track, thumb, range, pos, over, value, content, visible;

    settings_layout(w, &L);
    list_bar_box(&L, g_list_which, &x, &y);
    content = list_content_px(list_row_count(g_list_which));
    visible = SET_LIST_VIS * SET_LIST_ROW;
    if (g_list_part == 3) {
        track = SET_LIST_H - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, visible, content);
        range = track - thumb;
        if (range < 0) {
            range = 0;
        }
        pos = plat_clamp_int(my - g_list_grab - y - UI_ARROW, 0, range);
        if (range > 0) {
            value = (int)((long)pos * (content - visible) / range);
            if (g_list_pending != value) {
                settings_invalidate(w);
            }
            g_list_pending = value;
            if (ui_live_scroll()) {
                list_scroll_to(g_list_which, value);
            }
        }
        return;
    }
    if (g_list_part != 1 && g_list_part != 2) return;
    over = ui_in_rect(mx, my, x, g_list_part == 1 ? y : y + SET_LIST_H - UI_ARROW,
                      UI_SCROLL_W, UI_ARROW);
    if (over != g_list_over) {
        settings_invalidate(w);
    }
    g_list_over = over;
}

void
settings_applications_scroll_release(UiWindow *w)
{
    if (g_list_part == 3) {
        list_scroll_to(g_list_which, g_list_pending);
    }
    g_list_which = LIST_NONE;
    g_list_part = 0;
    g_list_over = 0;
    settings_invalidate(w);
}

static int
pin_index(const char *id)
{
    int i;

    for (i = 0; i < settings_draft.app_pin_count; i++) {
        if (plat_pathcasecmp(id, settings_draft.app_pins[i]) == 0) return i;
    }
    return -1;
}

typedef struct PinPick {
    char id[APP_ID_N];
    char name[64];
} PinPick;

static void
pin_swap(int a, int b)
{
    char swap[APP_ID_N];

    memcpy(swap, settings_draft.app_pins[a], APP_ID_N);
    memcpy(settings_draft.app_pins[a], settings_draft.app_pins[b], APP_ID_N);
    memcpy(settings_draft.app_pins[b], swap, APP_ID_N);
    g_pin_names_ok = 0;
}

static void
pin_move(int delta)
{
    int next;

    if (delta < 0 && !pin_can_up()) {
        plat_beep();
        return;
    }
    if (delta > 0 && !pin_can_down()) {
        plat_beep();
        return;
    }
    next = g_pin_sel + delta;
    pin_swap(g_pin_sel, next);
    g_pin_sel = next;
    reveal_row(&g_pin_top, g_pin_sel, settings_draft.app_pin_count);
    settings_invalidate(NULL);
}

static void
pin_remove_sel(void)
{
    int pos, n;

    if (!pin_can_remove()) {
        plat_beep();
        return;
    }
    pos = g_pin_sel;
    n = settings_draft.app_pin_count - 1;
    if (pos < n) {
        memmove(settings_draft.app_pins[pos], settings_draft.app_pins[pos + 1],
                (size_t)(n - pos) * APP_ID_N);
    }
    settings_draft.app_pin_count = n;
    if (n < 1) {
        g_pin_sel = -1;
    } else if (g_pin_sel >= n) {
        g_pin_sel = n - 1;
    }
    g_pin_names_ok = 0;
    reveal_row(&g_pin_top, g_pin_sel, n);
    settings_invalidate(NULL);
}

/* Lists APPS-folder apps that are not already pinned. */
static int
pick_apps(const char *title, const char *ok_label)
{
    FinderAppEntry *apps;
    PinPick *rows;
    const char *labels[APP_CATALOG_MAX];
    AssocChoose choice;
    int count, n, i, row;

    apps = calloc((size_t)APP_CATALOG_MAX, sizeof(*apps));
    rows = calloc((size_t)APP_CATALOG_MAX, sizeof(*rows));
    if (apps == NULL || rows == NULL) {
        free(apps);
        free(rows);
        ui_error("There is not enough memory.");
        return -1;
    }
    count = app_catalog_read(apps, APP_CATALOG_MAX);
    if (count < 0) {
        count = 0;
    }
    if (count > APP_CATALOG_MAX) {
        count = APP_CATALOG_MAX;
    }
    n = 0;
    for (i = 0; i < count; i++) {
        if (pin_index(apps[i].id) >= 0) continue;
        snprintf(rows[n].id, sizeof(rows[n].id), "%s", apps[i].id);
        snprintf(rows[n].name, sizeof(rows[n].name), "%s", apps[i].name);
        labels[n] = rows[n].name;
        n++;
    }
    free(apps);
    if (n < 1) {
        free(rows);
        if (count < 1) {
            ui_alert("No installed applications.");
        } else {
            ui_alert("Every application is already pinned.");
        }
        return -1;
    }
    memset(&choice, 0, sizeof(choice));
    choice.title = title;
    choice.labels = labels;
    choice.count = n;
    choice.selected = 0;
    choice.hilite = -1;
    choice.ok_label = ok_label;
    row = assoc_choose(&choice);
    if (row >= 0 && row < n) {
        if (settings_draft.app_pin_count >= APP_PIN_MAX) {
            ui_alert("Remove a pin before adding another.");
        } else {
            snprintf(settings_draft.app_pins[settings_draft.app_pin_count], APP_ID_N,
                     "%s", rows[row].id);
            g_pin_sel = settings_draft.app_pin_count;
            settings_draft.app_pin_count++;
            g_pin_names_ok = 0;
            reveal_row(&g_pin_top, g_pin_sel, settings_draft.app_pin_count);
        }
    }
    free(rows);
    return row;
}

static void
pin_add(void)
{
    if (settings_draft.app_pin_count >= APP_PIN_MAX) {
        ui_alert("Remove a pin before adding another.");
        return;
    }
    pick_apps("Add", "Add");
    settings_invalidate(NULL);
}

static void
layout_applications(SetLay *L)
{
    L->df_y = L->py + SET_APPS_TOP;
    L->pin_x = L->gx + SET_IN;
    L->pin_y = L->df_y + SET_DF_LIST_DY;
    L->up_x = L->gx + L->gw - SET_IN - UI_BTN_H;
    L->pin_w = L->up_x - 8 - L->pin_x;
    L->up_y = L->pin_y + (SET_LIST_H - (UI_BTN_H * 2 + 4)) / 2;
    L->down_y = L->up_y + UI_BTN_H + 4;
    L->add_x = L->pin_x;
    L->add_y = L->pin_y + SET_LIST_H + SET_DF_BTN_GAP;
    L->remove_x = L->add_x + SET_ADD_W + 8;
    L->open_x = L->gx + L->gw - SET_IN - SET_OPEN_APPS_W;
    L->open_y = L->df_y + SET_DF_H + SET_OPEN_GAP;
    L->assoc_y = L->open_y + UI_BTN_H + SET_ASSOC_GAP;
    L->assoc_x = L->pin_x;
    L->assoc_w = L->gw - 2 * SET_IN;
}

static int
hit_applications(const SetLay *L, int mx, int my, int *idx)
{
    if (ui_in_rect(mx, my, L->up_x, L->up_y, UI_BTN_H, UI_BTN_H)) {
        return HIT_PIN_UP;
    }
    if (ui_in_rect(mx, my, L->up_x, L->down_y, UI_BTN_H, UI_BTN_H)) {
        return HIT_PIN_DOWN;
    }
    if (ui_in_rect(mx, my, L->pin_x, L->pin_y, L->pin_w, SET_LIST_H)) {
        ensure_pin_names();
        *idx = ui_choice_row_at(L->pin_x, L->pin_y, L->pin_w - UI_SCROLL_W,
                                SET_LIST_ROW, settings_draft.app_pin_count, g_pin_top,
                                SET_LIST_VIS, mx, my);
        return HIT_PIN_LIST;
    }
    if (ui_in_rect(mx, my, L->add_x, L->add_y, SET_ADD_W, UI_BTN_H)) {
        return HIT_PIN_ADD;
    }
    if (ui_in_rect(mx, my, L->remove_x, L->add_y, SET_REMOVE_W, UI_BTN_H)) {
        return HIT_PIN_REMOVE;
    }
    if (ui_in_rect(mx, my, L->open_x, L->open_y, SET_OPEN_APPS_W, UI_BTN_H)) {
        return HIT_OPEN_APPS;
    }
    if (ui_in_rect(mx, my, L->assoc_x, L->assoc_y + SET_ASSOC_LIST_DY, L->assoc_w,
                   SET_LIST_H)) {
        if (!g_assoc_ready) {
            ensure_assoc_rows();
        }
        *idx = ui_choice_row_at(L->assoc_x, L->assoc_y + SET_ASSOC_LIST_DY,
                                L->assoc_w - UI_SCROLL_W, SET_LIST_ROW, g_assoc_n,
                                g_assoc_top, SET_LIST_VIS, mx, my);
        return HIT_ASSOC;
    }
    return HIT_NONE;
}

static void
defaults_applications(const FinderPrefs *defaults)
{
    settings_draft.app_pin_count = defaults->app_pin_count;
    memcpy(settings_draft.app_pins, defaults->app_pins,
           sizeof(settings_draft.app_pins));
    settings_draft.assoc_count = defaults->assoc_count;
    memcpy(settings_draft.assoc_ext, defaults->assoc_ext,
           sizeof(settings_draft.assoc_ext));
    memcpy(settings_draft.assoc_app, defaults->assoc_app,
           sizeof(settings_draft.assoc_app));
    g_pin_names_ok = 0;
    g_assoc_ready = 0;
    g_pin_sel = settings_draft.app_pin_count > 0 ? 0 : -1;
    g_pin_top = 0;
    g_assoc_sel = -1;
    g_assoc_top = 0;
}

static void
activate_applications(UiWindow *w, int focus)
{
    if (focus == HIT_PIN_UP) {
        pin_move(-1);
        return;
    }
    if (focus == HIT_PIN_DOWN) {
        pin_move(1);
        return;
    }
    if (focus == HIT_PIN_ADD) {
        pin_add();
        return;
    }
    if (focus == HIT_PIN_REMOVE) {
        pin_remove_sel();
        return;
    }
    if (focus == HIT_PIN_LIST) {
        return;
    }
    if (focus == HIT_OPEN_APPS) {
        app_open_catalog();
        return;
    }
    if (focus == HIT_ASSOC) {
        ensure_assoc_rows();
        if (g_assoc_sel < 0 || g_assoc_sel >= g_assoc_n) {
            plat_beep();
            return;
        }
        if (assoc_edit_extension(&settings_draft, g_assoc_ext[g_assoc_sel])) {
            g_assoc_ready = 0;
        }
        settings_invalidate(w);
        return;
    }
}

static int
focus_applications(const SetLay *L, int focus, int *y, int *h)
{
    switch (focus) {
    case HIT_PIN_LIST:
        *y = L->pin_y;
        *h = SET_LIST_H;
        break;
    case HIT_PIN_UP:
        *y = L->up_y;
        break;
    case HIT_PIN_DOWN:
        *y = L->down_y;
        break;
    case HIT_PIN_ADD:
    case HIT_PIN_REMOVE:
        *y = L->add_y;
        break;
    case HIT_OPEN_APPS:
        *y = L->open_y;
        break;
    case HIT_ASSOC:
        *y = L->assoc_y + SET_ASSOC_LIST_DY;
        *h = SET_LIST_H;
        break;
    default:
        return 0;
    }
    return 1;
}

void
settings_applications_refresh(void)
{
    g_pin_names_ok = 0;
    g_assoc_ready = 0;
}

void
settings_applications_cancel_scroll(void)
{
    g_list_which = LIST_NONE;
    g_list_part = 0;
    g_list_over = 0;
}

void
settings_applications_reset(void)
{
    g_pin_sel = -1;
    g_pin_top = 0;
    g_assoc_sel = -1;
    g_assoc_top = 0;
    settings_applications_refresh();
    g_assoc_n = 0;
    g_assoc_click = -1;
    g_assoc_click_t = 0;
    settings_applications_cancel_scroll();
}

int
settings_applications_tick(const UiState *ui, long now)
{
    int step;

    if (g_list_which != LIST_NONE && g_list_over
        && (g_list_part == 1 || g_list_part == 2)) {
        if (ui->tracking != UI_TRACK_BTN || ui->track_win < 0
            || ui->track_win >= UI_MAX_WINDOWS) {
            return 1;
        }
        if (now < g_list_next) return 1;
        step = g_list_part == 1 ? -SET_LIST_ROW : SET_LIST_ROW;
        list_scroll_to(
            g_list_which,
            (g_list_which == LIST_PIN ? g_pin_top : g_assoc_top) * SET_LIST_ROW + step);
        g_list_next = now + UI_SCROLL_ARROW_REPEAT;
        return 1;
    }
    return 0;
}

int
settings_applications_scroll_active(void)
{
    return g_list_which != LIST_NONE;
}

int
settings_applications_row_press(UiWindow *w, int hit, int idx, long t)
{
    if ((hit != HIT_PIN_LIST && hit != HIT_ASSOC) || idx < 0) return 0;
    if (hit == HIT_PIN_LIST) {
        g_pin_sel = idx;
        reveal_row(&g_pin_top, g_pin_sel, settings_draft.app_pin_count);
    } else if (idx == g_assoc_click && g_assoc_click_t != 0 && t >= g_assoc_click_t
               && t - g_assoc_click_t < (long)settings_draft.dblclick_ms) {
        g_assoc_sel = idx;
        g_assoc_click = -1;
        settings_hit = HIT_NONE;
        settings_over = 0;
        ui_get()->tracking = UI_TRACK_NONE;
        activate_applications(w, HIT_ASSOC);
        return 1;
    } else {
        g_assoc_click = idx;
        g_assoc_click_t = t;
        g_assoc_sel = idx;
        reveal_row(&g_assoc_top, g_assoc_sel, g_assoc_n);
    }
    return 0;
}

int
settings_applications_key(UiWindow *w, int focus, long k)
{
    int *sel, *top, count;

    if (focus != HIT_PIN_LIST && focus != HIT_ASSOC) return 0;
    if (focus == HIT_PIN_LIST) {
        sel = &g_pin_sel;
        top = &g_pin_top;
        count = settings_draft.app_pin_count;
    } else {
        if (!g_assoc_ready) {
            ensure_assoc_rows();
        }
        sel = &g_assoc_sel;
        top = &g_assoc_top;
        count = g_assoc_n;
    }
    if (k == UI_KEY_UP || k == UI_KEY_DOWN || k == UI_KEY_HOME || k == UI_KEY_END) {
        ui_choice_navigate(k, count, sel);
        reveal_row(top, *sel, count);
        settings_invalidate(w);
        return 1;
    }
    if (focus == HIT_PIN_LIST
        && (k == UI_KEY_RETURN || k == '\n' || k == '\r' || k == ' ')) {
        return 1;
    }
    return 0;
}

int
settings_applications_wheel(const SetLay *L, int mx, int my, int dy)
{
    if (ui_in_rect(mx, my, L->pin_x, L->pin_y, L->pin_w, SET_LIST_H)
        && settings_draft.app_pin_count > SET_LIST_VIS) {
        list_scroll_to(LIST_PIN, (g_pin_top + dy) * SET_LIST_ROW);
        return 1;
    }
    if (!g_assoc_ready) {
        ensure_assoc_rows();
    }
    if (ui_in_rect(mx, my, L->assoc_x, L->assoc_y + SET_ASSOC_LIST_DY, L->assoc_w,
                   SET_LIST_H)
        && g_assoc_n > SET_LIST_VIS) {
        list_scroll_to(LIST_ASSOC, (g_assoc_top + dy) * SET_LIST_ROW);
        return 1;
    }
    return 0;
}

static const int k_apps[] = {HIT_PAGES,    HIT_PIN_LIST,   HIT_PIN_UP,    HIT_PIN_DOWN,
                             HIT_PIN_ADD,  HIT_PIN_REMOVE, HIT_OPEN_APPS, HIT_ASSOC,
                             HIT_DEFAULTS, HIT_OK,         HIT_CANCEL,    HIT_APPLY};

const SettingsPage settings_applications = {
    .height = SET_APPS_H,
    .layout = layout_applications,
    .hit = hit_applications,
    .focus_chain = k_apps,
    .focus_count = sizeof(k_apps) / sizeof(k_apps[0]),
    .focus_bounds = focus_applications,
    .defaults = defaults_applications,
    .activate = activate_applications,
};
