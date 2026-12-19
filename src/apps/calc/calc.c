#include <float.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "calc.h"

#define CALC_PAD 12
#define CALC_GAP 8
#define CALC_FIELD_H 24
#define CALC_BTN_W 24
#define CALC_BTN_H 24
#define CALC_PRESS_MS 100
#define CALC_W (2 * CALC_PAD + 4 * CALC_BTN_W + 3 * CALC_GAP)
#define CALC_H (2 * CALC_PAD + CALC_FIELD_H + CALC_GAP + 5 * CALC_BTN_H + 4 * CALC_GAP)

static const DfAppHostApiV1 *g_host;
static DfAppHandle g_app;
static DfAppWindow g_window;
static char g_readout[16];
static double g_value;
static int g_op, g_entry, g_error, g_selected;
static int g_down = -1;
static int g_over;
static int g_key_down = -1;

/* Plus and Equals each span two rows in the rightmost column. */
static const struct {
    const char *label;
    int col, row, cols, rows;
} g_keys[] = {
    {"C", 0, 0, 1, 1}, {"/", 1, 0, 1, 1}, {"*", 2, 0, 1, 1}, {"-", 3, 0, 1, 1},

    {"7", 0, 1, 1, 1}, {"8", 1, 1, 1, 1}, {"9", 2, 1, 1, 1}, {"+", 3, 1, 1, 2},

    {"4", 0, 2, 1, 1}, {"5", 1, 2, 1, 1}, {"6", 2, 2, 1, 1},

    {"1", 0, 3, 1, 1}, {"2", 1, 3, 1, 1}, {"3", 2, 3, 1, 1},

    {"0", 0, 4, 2, 1}, {".", 2, 4, 1, 1}, {"=", 3, 3, 1, 2}};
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
    g_host->beep(g_app);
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
        case '+':
            result = g_value + rhs;
            break;
        case '-':
            result = g_value - rhs;
            break;
        case '*':
            result = g_value * rhs;
            break;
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

static DfAppRect
calc_key_rect(int i)
{
    DfAppRect rect;

    rect.x = CALC_PAD + g_keys[i].col * (CALC_BTN_W + CALC_GAP);
    rect.y =
        CALC_PAD + CALC_FIELD_H + CALC_GAP + g_keys[i].row * (CALC_BTN_H + CALC_GAP);
    rect.w = g_keys[i].cols * (CALC_BTN_W + CALC_GAP) - CALC_GAP;
    rect.h = g_keys[i].rows * (CALC_BTN_H + CALC_GAP) - CALC_GAP;
    return rect;
}

static int
calc_hit(int x, int y)
{
    int i;
    DfAppRect rect;

    for (i = 0; i < CALC_NKEYS; i++) {
        rect = calc_key_rect(i);
        if (x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h) {
            return i;
        }
    }
    return -1;
}

static void
draw_calc(void *state, DfAppWindow window, DfAppPaint paint)
{
    int i, focused;
    DfAppRect rect;

    (void)state;
    focused = g_host->window_focused(g_app, window);
    rect.x = CALC_PAD;
    rect.y = CALC_PAD;
    rect.w = CALC_W - 2 * CALC_PAD;
    rect.h = CALC_FIELD_H;
    g_host->draw_readout(paint, &rect, g_readout, g_selected, focused);
    for (i = 0; i < CALC_NKEYS; i++) {
        rect = calc_key_rect(i);
        g_host->draw_button(paint, &rect, g_keys[i].label,
                            (g_down == i && g_over) || g_key_down == i,
                            focused && g_key_focus == i);
    }
}

static void
cancel_flash(void)
{
    g_key_down = -1;
    g_host->cancel_work(g_app, 1);
}

static int
calc_key(const DfAppKey *event)
{
    int key, i, step;

    if (event->modifiers & (DF_APP_MOD_CTRL | DF_APP_MOD_ALT)) {
        return DF_APP_UNHANDLED;
    }
    key = (int)event->key;
    if (key == DF_APP_KEY_TAB || key == DF_APP_KEY_BACKTAB) {
        step =
            key == DF_APP_KEY_BACKTAB || (event->modifiers & DF_APP_MOD_SHIFT) ? -1 : 1;
        g_key_focus = (g_key_focus + step + CALC_NKEYS) % CALC_NKEYS;
        g_host->window_invalidate(g_app, g_window);
        return DF_APP_HANDLED;
    }
    if (key == DF_APP_KEY_ENTER || key == '\n' || key == ' ') {
        key = g_keys[g_key_focus].label[0];
    } else if (key == DF_APP_KEY_ESCAPE || key == 'c') {
        key = 'C';
    }
    if ((key >= '0' && key <= '9') || key == '.' || key == '+' || key == '-'
        || key == '*' || key == '/' || key == '=' || key == 'C'
        || key == DF_APP_KEY_BACKSPACE) {
        calc_input(key);
        cancel_flash();
        for (i = 0; i < CALC_NKEYS; i++) {
            if (g_keys[i].label[0] == key) {
                if (g_host->schedule_work(g_app, 1, CALC_PRESS_MS, DF_APP_WORK_NORMAL)
                    == DF_APP_OK) {
                    g_key_down = i;
                }
                break;
            }
        }
        g_host->window_invalidate(g_app, g_window);
        return DF_APP_HANDLED;
    }
    return DF_APP_UNHANDLED;
}

static int
calc_pointer(uint32_t kind, const DfAppPointer *event)
{
    int hit, over;

    hit = calc_hit(event->x, event->y);
    if (kind == DF_APP_EVENT_POINTER_DOWN) {
        cancel_flash();
        g_down = hit;
        g_over = hit >= 0;
        if (hit >= 0) {
            g_key_focus = hit;
            g_host->window_track_pointer(g_app, g_window);
        }
    } else if (kind == DF_APP_EVENT_POINTER_MOVE && g_down >= 0) {
        over = hit == g_down;
        if (over == g_over) {
            return DF_APP_HANDLED;
        }
        g_over = over;
    } else if (kind == DF_APP_EVENT_POINTER_UP) {
        if (g_down >= 0 && hit == g_down) {
            calc_input(g_keys[g_down].label[0]);
        }
        g_down = -1;
        g_over = 0;
    } else {
        return DF_APP_UNHANDLED;
    }
    g_host->window_invalidate(g_app, g_window);
    return DF_APP_HANDLED;
}

static int
calc_space(char c)
{
    return c == ' ' || (c >= '\t' && c <= '\r');
}

/* Clipboard input is a single decimal entry, never an expression. */
static void
calc_paste(void)
{
    char text[256];
    char *start, *end, *p;
    int n, digits, dot;

    n = g_host->clipboard_get(g_app, text, (int)sizeof(text) - 1);
    if (n <= 0 || n >= (int)sizeof(text) - 1 || memchr(text, '\0', (size_t)n) != NULL) {
        g_host->beep(g_app);
        return;
    }
    text[n] = '\0';
    start = text;
    while (calc_space(*start)) {
        start++;
    }
    end = text + n;
    while (end > start && calc_space(end[-1])) {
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
        g_host->beep(g_app);
        return;
    }
    if (g_error) {
        calc_clear();
    }
    strcpy(g_readout, start);
    g_entry = 1;
    g_selected = 0;
}

static int
calc_command(uint32_t command)
{
    if (!g_window || !g_host->window_focused(g_app, g_window)) {
        return DF_APP_UNHANDLED;
    }
    switch (command) {
    case CALC_CUT:
        return DF_APP_HANDLED;
    case CALC_COPY:
        g_host->clipboard_put(g_app, g_readout, (uint32_t)strlen(g_readout));
        return DF_APP_HANDLED;
    case CALC_PASTE:
        calc_paste();
        break;
    case CALC_CLEAR:
        calc_clear();
        break;
    case CALC_SELECT_ALL:
        g_selected = 1;
        break;
    default:
        return DF_APP_UNHANDLED;
    }
    cancel_flash();
    g_host->window_invalidate(g_app, g_window);
    return DF_APP_HANDLED;
}

static int32_t
calc_event(void *state, const DfAppEvent *event)
{
    (void)state;
    if (event->window != g_window) {
        return DF_APP_UNHANDLED;
    }
    switch (event->kind) {
    case DF_APP_EVENT_KEY:
        return calc_key(event->payload);
    case DF_APP_EVENT_POINTER_DOWN:
    case DF_APP_EVENT_POINTER_UP:
    case DF_APP_EVENT_POINTER_MOVE:
        return calc_pointer(event->kind, event->payload);
    case DF_APP_EVENT_COMMAND:
        return calc_command(*(const uint32_t *)event->payload);
    default:
        return DF_APP_UNHANDLED;
    }
}

static void
calc_loop(void *state, const DfAppWorkEvent *work)
{
    (void)state;
    if (work->token == 1 && g_key_down >= 0 && g_window) {
        g_key_down = -1;
        g_host->window_invalidate(g_app, g_window);
    }
}

static void
calc_closed(void *state, DfAppWindow window, uint32_t reason)
{
    (void)state;
    (void)reason;
    if (window == g_window) {
        cancel_flash();
        g_window = 0;
        g_down = -1;
        g_over = 0;
    }
}

static int32_t
calc_init(const DfAppHostApiV1 *host, DfAppHandle app, void **state)
{
    if (!host || !state || host->size < offsetof(DfAppHostApiV1, session_enable)
        || !host->window_set_help_topic) {
        return DF_APP_ERROR;
    }
    g_host = host;
    g_app = app;
    *state = NULL;
    return DF_APP_OK;
}

static int32_t
calc_open(void *state, const DfAppOpenRequest *request)
{
    (void)state;
    (void)request;
    if (g_window) {
        return g_host->window_raise(g_app, g_window);
    }
    g_window = g_host->window_create(g_app, "Calculator", CALC_W, CALC_H);
    if (!g_window) return DF_APP_ERROR;
    if (g_host->window_set_help_topic(g_app, g_window, "calc.md") != DF_APP_OK) {
        g_window = 0;
        return DF_APP_ERROR;
    }
    calc_clear();
    g_down = -1;
    g_over = 0;
    g_key_down = -1;
    g_key_focus = CALC_NKEYS - 1;
    return calc_install_menu(g_host, g_app, g_window);
}

static void
calc_shutdown(void *state)
{
    (void)state;
    g_window = 0;
    g_host = NULL;
}

const DfAppApiV1 finder_app_v1 = {
    sizeof(DfAppApiV1), DF_APP_ABI_MAJOR, 1,    calc_init,   calc_open,    calc_event,
    draw_calc,          calc_loop,        NULL, calc_closed, calc_shutdown};
