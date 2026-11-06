#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "platform/plat.h"
#include "platform/plat_clip.h"
#include "fs/fs.h"

/* Same cell as the editor and the save dialog (PC8x14). */
#define FIELD_CHW 8
#define FIELD_CHH 14

static int
is_83_char(int ch)
{
    if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')
        || (ch >= '0' && ch <= '9')) {
        return 1;
    }
    return strchr("!#$%&'()-@^_`{}~", ch) != NULL;
}

/* Empty and a trailing dot are allowed while typing. */
static int
partial_83(const char *s)
{
    int stem, ext, dot, i;
    unsigned char c;

    stem = 0;
    ext = 0;
    dot = 0;
    if (s == NULL) {
        return 0;
    }
    for (i = 0; s[i] != '\0'; i++) {
        c = (unsigned char)s[i];
        if (c == '.') {
            if (dot || stem == 0) {
                return 0;
            }
            dot = 1;
            continue;
        }
        if (!is_83_char((int)c)) {
            return 0;
        }
        if (dot) {
            ext++;
            if (ext > 3) {
                return 0;
            }
        } else {
            stem++;
            if (stem > 8) {
                return 0;
            }
        }
    }
    return 1;
}

static int
field_lo(const UiTextField *f)
{
    return f->sel_a < f->sel_b ? f->sel_a : f->sel_b;
}

static int
field_hi(const UiTextField *f)
{
    return f->sel_a < f->sel_b ? f->sel_b : f->sel_a;
}

static void
field_clamp(char *text, UiTextField *f)
{
    int n;

    n = (int)strlen(text);
    if (f->caret < 0) {
        f->caret = 0;
    }
    if (f->caret > n) {
        f->caret = n;
    }
    if (f->sel_a < 0) {
        f->sel_a = 0;
    }
    if (f->sel_b < 0) {
        f->sel_b = 0;
    }
    if (f->sel_a > n) {
        f->sel_a = n;
    }
    if (f->sel_b > n) {
        f->sel_b = n;
    }
}

void
ui_field_set(char *text, UiTextField *f, const char *name, int select_all)
{
    int n;

    if (text == NULL || f == NULL) {
        return;
    }
    if (name == NULL) {
        name = "";
    }
    strncpy(text, name, 12);
    text[12] = '\0';
    n = (int)strlen(text);
    if (select_all && n > 0) {
        f->sel_a = 0;
        f->sel_b = n;
        f->caret = n;
    } else {
        f->caret = n;
        f->sel_a = n;
        f->sel_b = n;
    }
    f->focused = 1;
    f->maxlen = 12;
    f->name_mode = 0;
    f->scroll = 0;
    f->columns = 0;
}

/* Name callers provide UI_FIELD_N bytes. Legacy/plain callers may use less. */
void
ui_field_name_set(char *text, UiTextField *f, const char *name,
                    int select_all, const char *dir)
{
    int c, p, lfn, limit;
    char saved[UI_FIELD_N];

    lfn = plat_name_limits(dir, &c, &p);
    limit = fs_name_max(dir);
    if (limit < 0) {
        limit = 0;
    }
    if (limit >= UI_FIELD_N) {
        limit = UI_FIELD_N - 1;
    }
    strncpy(saved, name != NULL ? name : "", sizeof(saved) - 1);
    saved[sizeof(saved) - 1] = '\0';
    name = saved;
    ui_field_set(text, f, "", 0);
    /* Preserve the full default even if a different target cannot store it. */
    strcpy(text, saved);
    f->caret = (int)strlen(text);
    f->sel_a = select_all ? 0 : f->caret;
    f->sel_b = f->caret;
    f->maxlen = limit;
    f->name_mode = lfn ? 1 : 2;
}

/* Replace the selection. Name fields also require a partial 8.3 name. */
static int
field_apply(char *text, UiTextField *f, const char *ins)
{
    char tmp[UI_FIELD_N];
    int a, b, n, L, insl;

    field_clamp(text, f);
    L = (int)strlen(text);
    a = field_lo(f);
    b = field_hi(f);
    insl = (ins != NULL) ? (int)strlen(ins) : 0;
    n = a + insl + (L - b);
    if (n >= (int)sizeof(tmp) || n > f->maxlen) {
        return 0;
    }
    memcpy(tmp, text, (size_t)a);
    if (insl > 0) {
        memcpy(tmp + a, ins, (size_t)insl);
    }
    memcpy(tmp + a + insl, text + b, (size_t)(L - b));
    tmp[n] = '\0';
    if ((f->name_mode == 2 || (f->name_mode == 0 && f->maxlen <= 12))
        && !partial_83(tmp)) {
        return 0;
    }
    if (f->name_mode == 1 && strpbrk(tmp, "\\/:*?\"<>|") != NULL) {
        return 0;
    }
    if (f->name_mode == 3 && strpbrk(tmp, "*?/\\|.,;:+=<>[]\"") != NULL) {
        return 0;
    }
    memcpy(text, tmp, (size_t)n + 1);
    f->caret = a + insl;
    f->sel_a = f->caret;
    f->sel_b = f->caret;
    return 1;
}

static void
field_move(char *text, UiTextField *f, int pos, int extend)
{
    int n;

    n = (int)strlen(text);
    if (pos < 0) {
        pos = 0;
    }
    if (pos > n) {
        pos = n;
    }
    f->caret = pos;
    if (extend) {
        f->sel_b = pos;
    } else {
        f->sel_a = pos;
        f->sel_b = pos;
    }
}

static int
is_word(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z')
        || (c >= 'a' && c <= 'z') || c == '_';
}

static void
field_select_word(char *text, UiTextField *f)
{
    int a, b, n;

    field_clamp(text, f);
    n = (int)strlen(text);
    a = f->caret;
    b = a;
    while (a > 0 && is_word((unsigned char)text[a - 1])) {
        a--;
    }
    while (b < n && is_word((unsigned char)text[b])) {
        b++;
    }
    f->sel_a = a;
    f->sel_b = b;
    f->caret = b;
}

static int
field_col(int mx, int text_x, int len)
{
    int col;

    if (mx < text_x) {
        return 0;
    }
    col = (mx - text_x) / FIELD_CHW;
    if (col < 0) {
        col = 0;
    }
    if (col > len) {
        col = len;
    }
    return col;
}

int
ui_field_text_x(int box_x)
{
    return box_x + 2;
}

int
ui_field_text_y(int box_y, int box_h)
{
    return box_y + (box_h - FIELD_CHH) / 2;
}

static void
field_copy(char *text, UiTextField *f)
{
    int a, b;

    field_clamp(text, f);
    a = field_lo(f);
    b = field_hi(f);
    if (b <= a) {
        plat_beep();
        return;
    }
    plat_clip_put(text + a, b - a);
}

static void
field_cut(char *text, UiTextField *f)
{
    int a, b;

    field_clamp(text, f);
    a = field_lo(f);
    b = field_hi(f);
    if (b <= a) {
        plat_beep();
        return;
    }
    plat_clip_put(text + a, b - a);
    if (!field_apply(text, f, "")) {
        plat_beep();
    }
}

static void
field_paste(char *text, UiTextField *f)
{
    char raw[UI_FIELD_N];
    char clean[UI_FIELD_N];
    int n, i, o;

    n = plat_clip_get(raw, (int)sizeof(raw) - 1);
    if (n <= 0) {
        plat_beep();
        return;
    }
    o = 0;
    for (i = 0; i < n && o < UI_FIELD_N - 1; i++) {
        if (raw[i] == '\0' || raw[i] == '\r' || raw[i] == '\n') {
            break;
        }
        if ((unsigned char)raw[i] < 0x20) {
            continue;
        }
        clean[o++] = raw[i];
    }
    clean[o] = '\0';
    if (o == 0 || !field_apply(text, f, clean)) {
        plat_beep();
    }
}

/* Linux reports Shift+arrows as GrKey_Shift_*; DOS keeps the plain
 * key and sets GRKBS_SHIFT. Both should extend the selection. */
long
ui_field_map_nav(long k, int *extend)
{
    switch (k) {
    case GrKey_Shift_Left:
        *extend = 1;
        return GrKey_Left;
    case GrKey_Shift_Right:
        *extend = 1;
        return GrKey_Right;
    case GrKey_Shift_Up:
        *extend = 1;
        return GrKey_Up;
    case GrKey_Shift_Down:
        *extend = 1;
        return GrKey_Down;
    case GrKey_Shift_Home:
        *extend = 1;
        return GrKey_Home;
    case GrKey_Shift_End:
        *extend = 1;
        return GrKey_End;
    case GrKey_Shift_PageUp:
        *extend = 1;
        return GrKey_PageUp;
    case GrKey_Shift_PageDown:
        *extend = 1;
        return GrKey_PageDown;
    default:
        return k;
    }
}

/* 1 if the field consumed the key. Up and Down return 0.
 * Save keeps those keys in the field. The installer uses Down
 * to leave for the drive list. */
int
ui_field_key(char *text, UiTextField *f, long k, int extend)
{
    int n;
    char ch[2];

    if (text == NULL || f == NULL) {
        return 0;
    }
    field_clamp(text, f);
    n = (int)strlen(text);
    if (k == GrKey_Left) {
        field_move(text, f, f->caret - 1, extend);
        return 1;
    }
    if (k == GrKey_Right) {
        field_move(text, f, f->caret + 1, extend);
        return 1;
    }
    if (k == GrKey_Home) {
        field_move(text, f, 0, extend);
        return 1;
    }
    if (k == GrKey_End) {
        field_move(text, f, n, extend);
        return 1;
    }
    if (k == GrKey_BackSpace || k == 8) {
        if (field_hi(f) > field_lo(f)) {
            if (!field_apply(text, f, "")) {
                plat_beep();
            }
        } else if (f->caret > 0) {
            f->sel_a = f->caret - 1;
            f->sel_b = f->caret;
            if (!field_apply(text, f, "")) {
                plat_beep();
            }
        }
        return 1;
    }
    /* Linux Delete is often ASCII 0x7F (p2 == 1). DOS Delete is GrKey_Delete. */
    if (k == GrKey_Delete || k == 0x7F || k == GrKey_Control_Backspace) {
        if (field_hi(f) > field_lo(f)) {
            if (!field_apply(text, f, "")) {
                plat_beep();
            }
        } else if (f->caret < n) {
            f->sel_a = f->caret;
            f->sel_b = f->caret + 1;
            if (!field_apply(text, f, "")) {
                plat_beep();
            }
        }
        return 1;
    }
    if (k == GrKey_Control_A) {
        f->sel_a = 0;
        f->sel_b = n;
        f->caret = n;
        return 1;
    }
    if (k == GrKey_Control_C) {
        field_copy(text, f);
        return 1;
    }
    if (k == GrKey_Control_X) {
        field_cut(text, f);
        return 1;
    }
    if (k == GrKey_Control_V) {
        field_paste(text, f);
        return 1;
    }
    if (k >= 0x20 && (k <= 0x7E || (f->name_mode == 1 && k <= 0xFF && k != 0x7F))) {
        ch[0] = (char)k;
        ch[1] = '\0';
        if (!field_apply(text, f, ch)) {
            plat_beep();
        }
        return 1;
    }
    return 0;
}

int
ui_field_scroll(UiTextField *f, int width)
{
    int columns;

    columns = (width - 5) / FIELD_CHW;
    if (columns < 1) {
        columns = 1;
    }
    f->columns = columns;
    if (f->caret < f->scroll) {
        f->scroll = f->caret;
    }
    if (f->caret > f->scroll + columns) {
        f->scroll = f->caret - columns;
    }
    return f->scroll;
}

void
ui_field_draw(int x, int y, int w, int h, const char *text, UiTextField *f)
{
    int i, n, tx, ty, lo, hi, selected, caret, focused, start, columns;
    char chs[2];
    GrColor fg, bg;

    ui_fill_white(x, y, x + w - 1, y + h - 1);
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
    if (text == NULL) {
        text = "";
    }
    n = (int)strlen(text);
    lo = 0;
    hi = 0;
    caret = 0;
    focused = 0;
    if (f != NULL) {
        lo = field_lo(f);
        hi = field_hi(f);
        caret = f->caret;
        focused = f->focused;
    }
    if (lo < 0) {
        lo = 0;
    }
    if (hi > n) {
        hi = n;
    }
    if (caret < 0) {
        caret = 0;
    }
    if (caret > n) {
        caret = n;
    }
    start = f != NULL ? ui_field_scroll(f, w) : 0;
    columns = f != NULL ? f->columns : (w - 5) / FIELD_CHW;
    tx = ui_field_text_x(x);
    ty = ui_field_text_y(y, h);
    chs[1] = '\0';
    for (i = start; i < n && i < start + columns; i++) {
        selected = (focused && hi > lo && i >= lo && i < hi);
        fg = selected ? GrWhite() : GrBlack();
        bg = selected ? GrBlack() : GrWhite();
        if (selected) {
            ui_fill_black(tx, ty, tx + FIELD_CHW - 1, ty + FIELD_CHH - 1);
        }
        chs[0] = text[i];
        ui_text_font(&GrFont_PC8x14, tx, ty, chs, fg, bg);
        tx += FIELD_CHW;
    }
    if (focused && lo == hi) {
        tx = ui_field_text_x(x) + (caret - start) * FIELD_CHW;
        if (ui_caret_visible(f, tx, ty, FIELD_CHH - 1)) {
            GrVLine(tx, ty, ty + FIELD_CHH - 2, GrBlack());
        }
    }
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
}

/* A prompt field is inside the dialog. Save and the installer stay full-screen. */
static void
field_inval(void)
{
    UiState *ui;
    UiDialog *d;

    ui = ui_get();
    if (ui->dialog_open) {
        d = &ui->dialog;
        ui_invalidate(d->x - UI_DIALOG_FRAME, d->y - UI_DIALOG_FRAME,
                      d->w + 2 * UI_DIALOG_FRAME + UI_SHADOW,
                      d->h + 2 * UI_DIALOG_FRAME + UI_SHADOW);
        return;
    }
    ui_mark_dirty();
}

void
ui_field_press(char *text, UiTextField *f, int mx, int my, int text_x,
               long time, int shift)
{
    UiState *ui;
    int idx, n;

    if (text == NULL || f == NULL) {
        return;
    }
    f->focused = 1;
    ui = ui_get();
    n = (int)strlen(text);
    idx = field_col(mx, text_x - f->scroll * FIELD_CHW, n);
    if (time - ui->last_click_time < (long)ui_dblclick_ms()
        && mx - ui->last_click_x < 4 && mx - ui->last_click_x > -4
        && my - ui->last_click_y < 4 && my - ui->last_click_y > -4) {
        f->caret = idx;
        field_select_word(text, f);
    } else if (shift) {
        f->sel_b = idx;
        f->caret = idx;
    } else {
        f->caret = idx;
        f->sel_a = idx;
        f->sel_b = idx;
    }
    ui->last_click_time = time;
    ui->last_click_x = mx;
    ui->last_click_y = my;
    field_inval();
}

void
ui_field_drag(char *text, UiTextField *f, int mx, int text_x)
{
    int idx;

    if (text == NULL || f == NULL) {
        return;
    }
    idx = field_col(mx, text_x - f->scroll * FIELD_CHW, (int)strlen(text));
    f->caret = idx;
    f->sel_b = idx;
    field_inval();
}
