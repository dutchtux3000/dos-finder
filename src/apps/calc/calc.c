#include "shell/window.h"
#include "apps/help/topics.h"
#include <ctype.h>
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mgrxkeys.h>
#include "shell/app.h"
#include "shell/menus.h"
#include "apps/calc/calc.h"
#include "platform/plat_clip.h"
#include "platform/plat.h"
#include "ui/finderui.h"

#define CALC_PAD 12
#define CALC_GAP 8
#define CALC_FIELD_H 24
#define CALC_BTN_W 24
#define CALC_BTN_H 24
#define CALC_PRESS_MS 100
#define CALC_W (2 * UI_FRAME + 2 * CALC_PAD + 4 * CALC_BTN_W + 3 * CALC_GAP)
#define CALC_H (2 * UI_FRAME + UI_TITLEBAR_H + 2 * CALC_PAD + CALC_FIELD_H + CALC_GAP + 5 * CALC_BTN_H + 4 * CALC_GAP)

static char g_readout[UI_FIELD_N];
static UiTextField g_field;
static double g_value;
static int g_op, g_entry, g_error, g_selected;
static int g_down = -1;
static int g_over;
static int g_key_down = -1;
static long g_key_until;
static int g_key_win = -1;

/* Plus and Equals each span two rows in the rightmost column. */
static const struct {
    const char *label;
    int col, row, cols, rows;
} g_keys[] = {
    {"C", 0, 0, 1, 1}, {"/", 1, 0, 1, 1}, {"*", 2, 0, 1, 1}, {"-", 3, 0, 1, 1},
    {"7", 0, 1, 1, 1}, {"8", 1, 1, 1, 1}, {"9", 2, 1, 1, 1}, {"+", 3, 1, 1, 2},
    {"4", 0, 2, 1, 1}, {"5", 1, 2, 1, 1}, {"6", 2, 2, 1, 1},
    {"1", 0, 3, 1, 1}, {"2", 1, 3, 1, 1}, {"3", 2, 3, 1, 1},
    {"0", 0, 4, 2, 1}, {".", 2, 4, 1, 1}, {"=", 3, 3, 1, 2}
};
#define CALC_NKEYS ((int)(sizeof(g_keys) / sizeof(g_keys[0])))
static int g_key_focus = CALC_NKEYS - 1;

static void
calc_clear(void)
{
    strcpy(g_readout, "0");
    g_value = 0;
    g_op = 0;
    g_entry = 0;
    g_error = 0;
    g_selected = 0;
}

static void
calc_error(void)
{
    strcpy(g_readout, "Error");
    g_error = 1;
    g_selected = 0;
    g_entry = 0;
    g_op = 0;
    plat_beep();
}

/* Fixed decimal notation, rounded to the available places. Never truncate
 * the integer part or silently turn an oversized result into an exponent. */
static int
calc_result(double value)
{
    char text[384];
    int places, n;

    if (value != value || value > DBL_MAX || value < -DBL_MAX) {
        calc_error();
        return 0;
    }
    for (places = 10; places >= 0; places--) {
        snprintf(text, sizeof(text), "%.*f", places, value);
        if (places > 0) {
            n = (int)strlen(text);
            while (n > 0 && text[n - 1] == '0') {
                text[--n] = '\0';
            }
            if (n > 0 && text[n - 1] == '.') {
                text[--n] = '\0';
            }
        }
        if (strcmp(text, "-0") == 0) {
            strcpy(text, "0");
        }
        if (strlen(text) <= 12) {
            strcpy(g_readout, text);
            g_value = value;
            return 1;
        }
    }
    calc_error();
    return 0;
}

static void
calc_input(int key)
{
    double rhs, result;
    int n;

    if (key == 'C') {
        calc_clear();
        return;
    }
    if (g_selected) {
        g_selected = 0;
        if ((key >= '0' && key <= '9') || key == '.') {
            g_entry = 0;
        } else if (key == '\b' && !g_error) {
            strcpy(g_readout, "0");
            g_entry = 1;
            return;
        }
    }
    if ((key >= '0' && key <= '9') || key == '.') {
        if (g_error) {
            calc_clear();
        }
        if (!g_entry) {
            strcpy(g_readout, "0");
            g_entry = 1;
        }
        n = (int)strlen(g_readout);
        if (key == '.' && strchr(g_readout, '.') != NULL) {
            return;
        }
        if (key != '.' && strcmp(g_readout, "0") == 0) {
            g_readout[0] = (char)key;
        } else if (n < 12) {
            g_readout[n] = (char)key;
            g_readout[n + 1] = '\0';
        }
        return;
    }
    if (key == '\b') {
        if (g_entry && !g_error) {
            n = (int)strlen(g_readout);
            if (n > 1) {
                g_readout[n - 1] = '\0';
            } else {
                strcpy(g_readout, "0");
            }
        }
        return;
    }
    if (g_error) {
        return;
    }
    if (g_entry) {
        rhs = atof(g_readout);
        result = rhs;
        switch (g_op) {
        case '+': result = g_value + rhs; break;
        case '-': result = g_value - rhs; break;
        case '*': result = g_value * rhs; break;
        case '/':
            if (rhs == 0) {
                calc_error();
                return;
            }
            result = g_value / rhs;
            break;
        }
        if (!calc_result(result)) {
            return;
        }
    }
    g_entry = 0;
    g_op = key == '=' ? 0 : key;
}

static void
calc_key_rect(const UiWindow *w, int i, int *x, int *y, int *width, int *height)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    *x = cx + CALC_PAD + g_keys[i].col * (CALC_BTN_W + CALC_GAP);
    *y = cy + CALC_PAD + CALC_FIELD_H + CALC_GAP
        + g_keys[i].row * (CALC_BTN_H + CALC_GAP);
    *width = g_keys[i].cols * (CALC_BTN_W + CALC_GAP) - CALC_GAP;
    *height = g_keys[i].rows * (CALC_BTN_H + CALC_GAP) - CALC_GAP;
}

static int
calc_hit(const UiWindow *w, int mx, int my)
{
    int i, x, y, width, height;

    for (i = 0; i < CALC_NKEYS; i++) {
        calc_key_rect(w, i, &x, &y, &width, &height);
        if (ui_in_rect(mx, my, x, y, width, height)) {
            return i;
        }
    }
    return -1;
}

static void
draw_calc(UiWindow *w)
{
    int cx, cy, cw, ch, i, x, y, width, height;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    g_field.caret = (int)strlen(g_readout);
    g_field.sel_a = g_selected ? 0 : g_field.caret;
    g_field.sel_b = g_field.caret;
    g_field.focused = ui_get()->active_win == (int)(w - ui_get()->windows);
    ui_field_draw(cx + CALC_PAD, cy + CALC_PAD,
                  cw - 2 * CALC_PAD, CALC_FIELD_H, g_readout, &g_field);
    for (i = 0; i < CALC_NKEYS; i++) {
        calc_key_rect(w, i, &x, &y, &width, &height);
        ui_draw_button(x, y, width, height, g_keys[i].label,
                       (g_down == i && g_over) || g_key_down == i,
                       g_field.focused && g_key_focus == i);
    }
}

static int
calc_capture_key(UiWindow *w, GrEvent *ev)
{
    int key, i, step;

    if (ev->kbstat & (GRKBS_CTRL | GRKBS_ALT)) {
        return 0;
    }
    step = ui_tab_direction(ev);
    if (step != 0) {
        g_key_focus = (g_key_focus + step + CALC_NKEYS) % CALC_NKEYS;
        ui_invalidate_window(w);
        return 1;
    }
    key = (int)ev->p1;
    if (key == GrKey_Return || key == '\n' || key == '\r' || key == ' ') {
        key = g_keys[g_key_focus].label[0];
    } else if (key == GrKey_BackSpace || key == 8) {
        key = '\b';
    } else if (key == GrKey_Escape || key == 'c') {
        key = 'C';
    }
    if ((key >= '0' && key <= '9') || key == '.' || key == '+'
        || key == '-' || key == '*' || key == '/' || key == '='
        || key == 'C' || key == '\b') {
        calc_input(key);
        g_key_down = -1;
        for (i = 0; i < CALC_NKEYS; i++) {
            if (g_keys[i].label[0] == key) {
                g_key_down = i;
                g_key_win = (int)(w - ui_get()->windows);
                g_key_until = GrMsecTime() + CALC_PRESS_MS;
                break;
            }
        }
        ui_invalidate_window(w);
        return 1;
    }
    return 0;
}

static int
calc_event(UiWindow *w, GrEvent *ev)
{
    UiState *ui;
    int hit, over;

    /* capture_key handles calculator keys before menus; other shortcuts
     * keep their normal menu path. Do not pass unused keys to the desktop. */
    if (ev->type == GREV_KEY) {
        return 1;
    }
    hit = calc_hit(w, (int)ev->p2, (int)ev->p3);
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        g_key_down = -1;
        g_down = hit;
        ui_invalidate_window(w);
        g_over = hit >= 0;
        if (hit >= 0) {
            g_key_focus = hit;
            ui = ui_get();
            ui->tracking = UI_TRACK_BTN;
            ui->track_win = (int)(w - ui->windows);
            ui_invalidate_window(w);
        }
        return 1;
    }
    if (ev->type == GREV_MMOVE && g_down >= 0) {
        over = hit == g_down;
        if (over != g_over) {
            g_over = over;
            ui_invalidate_window(w);
        }
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        if (g_down >= 0 && hit == g_down) {
            calc_input(g_keys[g_down].label[0]);
        }
        g_down = -1;
        g_over = 0;
        ui_invalidate_window(w);
        return 1;
    }
    return 0;
}

int
app_calc_front_is(void)
{
    UiState *ui;
    int front;

    ui = ui_get();
    front = ui->active_win;
    return front >= 0 && front < UI_MAX_WINDOWS
        && ui->windows[front].in_use
        && ui->windows[front].draw_content == draw_calc;
}

/* Clipboard input is a single decimal entry, never an expression. */
static void
calc_paste(void)
{
    char text[256];
    char *start, *end, *p;
    int n, digits, dot;

    n = plat_clip_get(text, (int)sizeof(text) - 1);
    if (n <= 0 || n >= (int)sizeof(text) - 1
        || memchr(text, '\0', (size_t)n) != NULL) {
        plat_beep();
        return;
    }
    text[n] = '\0';
    start = text;
    while (isspace((unsigned char)*start)) {
        start++;
    }
    end = text + n;
    while (end > start && isspace((unsigned char)end[-1])) {
        end--;
    }
    *end = '\0';
    digits = 0;
    dot = 0;
    p = start;
    if (*p == '-' || *p == '+') {
        p++;
    }
    for (; *p; p++) {
        if (*p >= '0' && *p <= '9') {
            digits++;
        } else if (*p == '.' && !dot) {
            dot = 1;
        } else {
            break;
        }
    }
    if (*p || !digits || end - start > 12) {
        plat_beep();
        return;
    }
    if (g_error) {
        calc_clear();
    }
    strcpy(g_readout, start);
    g_entry = 1;
    g_selected = 0;
}

int
app_calc_command(int cmd)
{
    UiWindow *w;

    if (!app_calc_front_is()) {
        return 0;
    }
    w = &ui_get()->windows[ui_get()->active_win];
    switch (cmd) {
    case CMD_CUT:
        return 1;
    case CMD_COPY:
        plat_clip_put(g_readout, (int)strlen(g_readout));
        return 1;
    case CMD_PASTE:
        calc_paste();
        break;
    case CMD_CLEAR:
        calc_clear();
        break;
    case CMD_SELECT_ALL:
        g_selected = 1;
        break;
    default:
        return 0;
    }
    g_key_down = -1;
    ui_invalidate_window(w);
    return 1;
}

/* Share the main loop's timed idle wait; a flash never busy-polls. */
long
app_calc_wake_ms(long until)
{
    if (g_key_down >= 0 && g_key_until - until < 0) {
        return g_key_until;
    }
    return until;
}

void
app_calc_tick(void)
{
    UiWindow *w;

    if (g_key_down < 0 || GrMsecTime() - g_key_until < 0) {
        return;
    }
    g_key_down = -1;
    if (g_key_win >= 0 && g_key_win < UI_MAX_WINDOWS) {
        w = &ui_get()->windows[g_key_win];
        if (w->in_use && w->draw_content == draw_calc) {
            ui_invalidate_window(w);
        }
    }
}

static int
calc_close(UiWindow *w)
{
    (void)w;
    g_key_down = -1;
    g_key_win = -1;
    g_down = -1;
    g_over = 0;
    return 1;
}

void
app_calc(void)
{
    UiState *ui;
    UiWindow *w;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].draw_content == draw_calc) {
            ui_window_raise(i);
            return;
        }
    }
    i = app_window_create(UI_WK_DIALOG, "Calculator",
                          (UI_SCREEN_W - CALC_W) / 2,
                          (UI_SCREEN_H - CALC_H) / 2, CALC_W, CALC_H);
    if (i < 0) {
        return;
    }
    calc_clear();
    memset(&g_field, 0, sizeof(g_field));
    g_down = -1;
    g_over = 0;
    g_key_down = -1;
    g_key_win = -1;
    g_key_focus = CALC_NKEYS - 1;
    w = &ui->windows[i];
    w->has_grow = 0;
    w->has_zoom = 0;
    w->min_w = CALC_W;
    w->min_h = CALC_H;
    w->context_tag = HELP_CALC;
    w->draw_content = draw_calc;
    w->capture_key = calc_capture_key;
    w->event_content = calc_event;
    w->close_query = calc_close;
    ui_invalidate_window(w);
}
