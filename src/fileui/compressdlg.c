#include "fileui/fileui.h"
#include <string.h>
#include <mgrxkeys.h>
#include "shell/window.h"
#include "fs/fs.h"
#include "apps/help/topics.h"
#include "platform/plat.h"

/* Compress to. A normal window: title bar, close box, and the usual
 * frame. ... opens the save dialog. The password is optional and shown
 * in the clear, the same way an archive is opened. */

#define CD_W 400
#define CD_PAD 16
#define CD_DOTS_W 36
#define CD_CANCEL_W 72
#define CD_COMPRESS_W 88
#define CD_GAP 8
#define CD_BTN_GAP 12
#define CD_ROW_H 20
#define CD_PASS_N 16
#define CD_Y_SAVE 12
#define CD_Y_PATH 36
#define CD_Y_PASSL 68
#define CD_Y_PASS 88
#define CD_Y_BTN 116
#define CD_CONTENT_H (CD_Y_BTN + UI_BTN_H + 12)
#define CD_H (UI_FRAME + UI_TITLEBAR_H + CD_CONTENT_H + UI_FRAME)

#define CD_DOTS 0
#define CD_PASS 1
#define CD_CANCEL 2
#define CD_COMPRESS 3
#define CD_N 4

typedef struct {
    int path_x, path_y, path_w;
    int dots_x, dots_y;
    int pass_x, pass_y, pass_w;
    int cancel_x, cancel_y;
    int comp_x, comp_y;
} CdGeom;

static char g_path[FS_PATH_N];
static char g_pass[CD_PASS_N];
static UiTextField g_field;
static int g_focus;
static int g_down;
static int g_field_drag;
static int g_slot = -1;
static FileuiCompressFn g_fn;
static void *g_ctx;

static void cd_geom(const UiWindow *w, CdGeom *g);
static void cd_draw(UiWindow *w);
static void cd_inval(void);
static void cd_drop(void);
static void cd_dismiss(void);
static void cd_save(void);
static void cd_accept(void);
static void cd_move(int dir);
static int cd_alive(void);

static int
pass_accept(void *ctx, const char *text)
{
    (void)ctx;
    (void)text;
    return 1;
}

static int
ends_zip(const char *base)
{
    int n;

    n = (int)strlen(base);
    if (n < 4) {
        return 0;
    }
    return plat_pathcasecmp(base + n - 4, ".ZIP") == 0;
}

/* Keep a name the save dialog already accepted. Add .ZIP when it is
 * missing and the volume can store that name. */
static int
with_zip_suffix(char *path, int n)
{
    char parent[FS_PATH_N];
    char base[FS_NAME_N];
    int len;

    if (path == NULL || path[0] == '\0' || n < 8) {
        return 0;
    }
    if (fs_basename(path, base, (int)sizeof(base)) != 0) {
        return 0;
    }
    if (ends_zip(base)) {
        return 1;
    }
    len = (int)strlen(base);
    if (len + 4 >= FS_NAME_N) {
        return 0;
    }
    memcpy(base + len, ".ZIP", 5);
    if (fs_parent(path, parent, (int)sizeof(parent)) != 0) {
        return 0;
    }
    if (!fs_valid_name(parent, base)) {
        return 0;
    }
    return fs_join(path, n, parent, base) == 0;
}

static int
cd_index(const UiWindow *w)
{
    if (w == NULL) {
        return -1;
    }
    return (int)(w - ui_get()->windows);
}

static int
cd_alive(void)
{
    UiState *ui;

    ui = ui_get();
    return g_slot >= 0 && g_slot < UI_MAX_WINDOWS && ui->windows[g_slot].in_use
           && ui->windows[g_slot].draw_content == cd_draw;
}

static void
cd_geom(const UiWindow *w, CdGeom *g)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    g->path_y = cy + CD_Y_PATH;
    g->dots_y = g->path_y;
    g->dots_x = cx + cw - CD_PAD - CD_DOTS_W;
    g->path_x = cx + CD_PAD;
    g->path_w = g->dots_x - CD_GAP - g->path_x;
    if (g->path_w < 8) {
        g->path_w = 8;
    }
    g->pass_x = cx + CD_PAD;
    g->pass_y = cy + CD_Y_PASS;
    g->pass_w = cw - 2 * CD_PAD;
    if (g->pass_w < 8) {
        g->pass_w = 8;
    }
    g->comp_x = cx + cw - CD_PAD - CD_COMPRESS_W;
    g->comp_y = cy + CD_Y_BTN;
    g->cancel_x = g->comp_x - CD_BTN_GAP - CD_CANCEL_W;
    g->cancel_y = g->comp_y;
}

static void
cd_inval(void)
{
    UiState *ui;

    if (!cd_alive()) {
        return;
    }
    ui = ui_get();
    ui_invalidate_window(&ui->windows[g_slot]);
}

static int
cd_hit(const UiWindow *w, int mx, int my)
{
    CdGeom g;

    cd_geom(w, &g);
    if (ui_in_rect(mx, my, g.pass_x, g.pass_y, g.pass_w, UI_FIELD_H)) {
        return CD_PASS;
    }
    if (ui_in_rect(mx, my, g.path_x, g.path_y, g.path_w, CD_ROW_H)
        || ui_in_rect(mx, my, g.dots_x, g.dots_y, CD_DOTS_W, UI_BTN_H)) {
        return CD_DOTS;
    }
    if (ui_in_rect(mx, my, g.cancel_x, g.cancel_y, CD_CANCEL_W, UI_BTN_H)) {
        return CD_CANCEL;
    }
    if (ui_in_rect(mx, my, g.comp_x, g.comp_y, CD_COMPRESS_W, UI_BTN_H)) {
        return CD_COMPRESS;
    }
    return -1;
}

static void
cd_draw(UiWindow *w)
{
    CdGeom g;
    char shown[FS_PATH_N];
    int chars, tx, ty, active, slot, cx, cy, cw, ch;
    UiState *ui;

    ui = ui_get();
    slot = cd_index(w);
    active = (ui->active_win == slot);
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    (void)cw;
    (void)ch;
    cd_geom(w, &g);
    ui_text(cx + CD_PAD, cy + CD_Y_SAVE, "Save as:", GrBlack(), GrWhite());
    ui_fill_white(g.path_x, g.path_y, g.path_x + g.path_w - 1, g.path_y + CD_ROW_H - 1);
    GrBox(g.path_x, g.path_y, g.path_x + g.path_w - 1, g.path_y + CD_ROW_H - 1,
          GrBlack());
    chars = (g.path_w - 8) / 8;
    if (chars < 1) {
        chars = 1;
    }
    fs_fit_path(shown, (int)sizeof(shown), g_path, chars);
    tx = g.path_x + 4;
    ty = g.path_y + (CD_ROW_H - 14) / 2;
    ui_clip_push(g.path_x + 2, g.path_y + 1, g.path_x + g.path_w - 3,
                 g.path_y + CD_ROW_H - 2);
    ui_text(tx, ty, shown, GrBlack(), GrWhite());
    ui_clip_pop();
    ui_draw_button(g.dots_x, g.dots_y, CD_DOTS_W, UI_BTN_H, "...", g_down == CD_DOTS,
                   active && g_focus == CD_DOTS);

    ui_text(cx + CD_PAD, cy + CD_Y_PASSL, "Password:", GrBlack(), GrWhite());
    g_field.focused = (active && g_focus == CD_PASS) ? 1 : 0;
    ui_field_draw(g.pass_x, g.pass_y, g.pass_w, UI_FIELD_H, g_pass, &g_field);

    ui_draw_button(g.cancel_x, g.cancel_y, CD_CANCEL_W, UI_BTN_H, "Cancel",
                   g_down == CD_CANCEL, active && g_focus == CD_CANCEL);
    /* Return in the password field still compresses, so the ring stays. */
    ui_draw_button(g.comp_x, g.comp_y, CD_COMPRESS_W, UI_BTN_H, "Compress",
                   g_down == CD_COMPRESS,
                   active && (g_focus == CD_COMPRESS || g_focus == CD_PASS));
}

static UiCursorKind
cd_cursor(UiWindow *w, int x, int y)
{
    CdGeom g;

    if (g_field_drag) {
        return UI_CUR_IBEAM;
    }
    cd_geom(w, &g);
    if (ui_in_rect(x, y, g.pass_x, g.pass_y, g.pass_w, UI_FIELD_H)) {
        return UI_CUR_IBEAM;
    }
    return UI_CUR_NORMAL;
}

static void
cd_drop(void)
{
    g_fn = NULL;
    g_ctx = NULL;
    memset(g_pass, 0, sizeof(g_pass));
    ui_field_clear_history(&g_field);
    g_path[0] = '\0';
    g_down = -1;
    g_field_drag = 0;
    g_field.focused = 0;
}

static void
cd_destroy_slot(int slot)
{
    UiState *ui;

    ui = ui_get();
    if (slot >= 0 && slot < UI_MAX_WINDOWS && ui->windows[slot].in_use) {
        ui_window_destroy(slot);
    }
}

static void
cd_dismiss(void)
{
    int slot;

    slot = g_slot;
    if (ui_close_window(slot)) {
        return;
    }
    cd_drop();
    g_slot = -1;
    cd_destroy_slot(slot);
}

static int
cd_close(UiWindow *w)
{
    (void)w;
    cd_drop();
    g_slot = -1;
    return 1;
}

static void
cd_save(void)
{
    char parent[FS_PATH_N];
    char base[FS_NAME_N];
    char got[FS_PATH_N];

    if (fs_parent(g_path, parent, (int)sizeof(parent)) != 0) {
        strcpy(parent, "C:/");
    }
    if (fs_basename(g_path, base, (int)sizeof(base)) != 0) {
        base[0] = '\0';
    }
    g_down = -1;
    g_field_drag = 0;
    cd_inval();
    got[0] = '\0';
    if (fileui_pick_save_at(parent, got, (int)sizeof(got), base)) {
        if (got[0] == '\0' || !with_zip_suffix(got, (int)sizeof(got))) {
            plat_beep();
        } else {
            strncpy(g_path, got, FS_PATH_N - 1);
            g_path[FS_PATH_N - 1] = '\0';
        }
    }
    cd_inval();
    ui_cursor_update(ui_get()->mouse_x, ui_get()->mouse_y);
}

static void
cd_accept(void)
{
    FileuiCompressFn fn;
    void *ctx;
    char path[FS_PATH_N];
    char pass[16];
    int slot;

    if (g_path[0] == '\0') {
        plat_beep();
        return;
    }
    fn = g_fn;
    ctx = g_ctx;
    strncpy(path, g_path, sizeof(path) - 1);
    path[sizeof(path) - 1] = '\0';
    strncpy(pass, g_pass, sizeof(pass) - 1);
    pass[sizeof(pass) - 1] = '\0';
    slot = g_slot;
    cd_drop();
    g_slot = -1;
    cd_destroy_slot(slot);
    if (fn != NULL) {
        fn(ctx, path, pass);
    }
    memset(pass, 0, sizeof(pass));
    memset(path, 0, sizeof(path));
}

static void
cd_move(int dir)
{
    int id;

    id = g_focus + dir;
    if (id < 0) {
        id = CD_N - 1;
    }
    if (id >= CD_N) {
        id = 0;
    }
    g_focus = id;
    g_field.focused = (id == CD_PASS) ? 1 : 0;
    cd_inval();
}

static int
cd_return(long k)
{
    return k == GrKey_Return || k == '\n' || k == '\r';
}

static const UiTextField *
cd_edit_field(const UiWindow *w)
{
    (void)w;
    return g_focus == CD_PASS ? &g_field : NULL;
}

static int
cd_capture(UiWindow *w, GrEvent *ev)
{
    long k;
    int extend, step;

    (void)w;
    if (g_focus != CD_PASS) {
        return 0;
    }
    if (ev->kbstat & GRKBS_ALT) {
        return 0;
    }
    if (ev->p2 != GRKEY_KEYCODE && ev->p2 > 1) {
        return 1;
    }
    k = ev->p1;
    if (ev->kbstat & GRKBS_CTRL) {
        if (!ui_field_event(g_pass, &g_field, ev)) return 0;
        cd_inval();
        return 1;
    }
    extend = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
    k = ui_field_map_nav(k, &extend);
    if (k == GrKey_Escape || k == 27) {
        cd_dismiss();
        return 1;
    }
    if (cd_return(k)) {
        cd_accept();
        return 1;
    }
    step = ui_tab_direction(ev);
    if (step == 0 && k == GrKey_Down) {
        step = 1;
    }
    if (step == 0 && k == GrKey_Up) {
        step = -1;
    }
    if (step != 0) {
        cd_move(step);
        return 1;
    }
    if (ui_field_event(g_pass, &g_field, ev)) {
        cd_inval();
    }
    return 1;
}

static void
cd_button_key(GrEvent *ev)
{
    long k;
    int step;

    if (ev->p2 != GRKEY_KEYCODE && ev->p2 > 1) {
        return;
    }
    k = ev->p1;
    if (k == GrKey_Escape || k == 27) {
        cd_dismiss();
        return;
    }
    if (cd_return(k) || k == ' ') {
        if (g_focus == CD_DOTS) {
            cd_save();
        } else if (g_focus == CD_CANCEL) {
            cd_dismiss();
        } else if (g_focus == CD_COMPRESS) {
            cd_accept();
        }
        return;
    }
    step = ui_tab_direction(ev);
    if (step == 0 && (k == GrKey_Right || k == GrKey_Down)) {
        step = 1;
    }
    if (step == 0 && (k == GrKey_Left || k == GrKey_Up)) {
        step = -1;
    }
    if (step != 0) {
        cd_move(step);
    }
}

static void
cd_press(UiWindow *w, int mx, int my, long time, int shift)
{
    CdGeom g;
    UiState *ui;
    int hit;

    hit = cd_hit(w, mx, my);
    if (hit < 0) {
        return;
    }
    cd_geom(w, &g);
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = cd_index(w);
    if (hit == CD_PASS) {
        g_down = -1;
        g_focus = CD_PASS;
        g_field_drag = 1;
        ui_field_press(g_pass, &g_field, mx, my, ui_field_text_x(g.pass_x), time,
                       shift);
        cd_inval();
        return;
    }
    g_field_drag = 0;
    g_field.focused = 0;
    g_focus = hit;
    g_down = hit;
    cd_inval();
}

static void
cd_release(UiWindow *w, int mx, int my)
{
    int hit, down;

    g_field_drag = 0;
    down = g_down;
    g_down = -1;
    cd_inval();
    if (down < 0) {
        return;
    }
    hit = cd_hit(w, mx, my);
    if (hit != down) {
        return;
    }
    if (down == CD_DOTS) {
        cd_save();
    } else if (down == CD_CANCEL) {
        cd_dismiss();
    } else if (down == CD_COMPRESS) {
        cd_accept();
    }
}

static int
cd_event(UiWindow *w, GrEvent *ev)
{
    CdGeom g;
    UiState *ui;
    int mx, my;

    ui = ui_get();
    if (ev->type == GREV_KEY) {
        if (g_focus != CD_PASS) {
            cd_button_key(ev);
        }
        return 1;
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    ui->mouse_x = mx;
    ui->mouse_y = my;
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        cd_press(w, mx, my, ev->time, (ev->kbstat & GRKBS_SHIFT) ? 1 : 0);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        cd_release(w, mx, my);
        return 1;
    }
    if (ev->type == GREV_MMOVE && g_field_drag) {
        cd_geom(w, &g);
        ui_field_drag(g_pass, &g_field, mx, ui_field_text_x(g.pass_x));
        return 1;
    }
    return 0;
}

int
fileui_compress_is_open(void)
{
    return cd_alive();
}

int
fileui_compress_show(const char *defpath, FileuiCompressFn fn, void *ctx)
{
    UiWindow *w;
    UiState *ui;
    int x, y, idx;

    if (cd_alive()) {
        ui_window_raise(g_slot);
        return 1;
    }
    if (fn == NULL) {
        return 0;
    }
    ui = ui_get();
    memset(g_pass, 0, sizeof(g_pass));
    memset(&g_field, 0, sizeof(g_field));
    ui_field_set(g_pass, &g_field, "", 0, CD_PASS_N);
    g_field.accept = pass_accept;
    g_field.focused = 0;
    g_path[0] = '\0';
    if (defpath != NULL && defpath[0] != '\0') {
        strncpy(g_path, defpath, FS_PATH_N - 1);
        g_path[FS_PATH_N - 1] = '\0';
    }
    g_focus = CD_COMPRESS;
    g_down = -1;
    g_field_drag = 0;
    g_fn = NULL;
    g_ctx = NULL;
    g_slot = -1;
    x = (UI_SCREEN_W - CD_W) / 2;
    y = UI_MENUBAR_H + (UI_SCREEN_H - UI_MENUBAR_H - CD_H) / 2;
    if (x < 0) {
        x = 0;
    }
    if (y < UI_MENUBAR_H) {
        y = UI_MENUBAR_H;
    }
    idx = app_window_create(UI_WK_DIALOG, "Compress to", x, y, CD_W, CD_H);
    if (idx < 0) {
        return 0;
    }
    w = &ui->windows[idx];
    w->min_w = CD_W;
    w->min_h = CD_H;
    w->context_tag = HELP_FOLDER;
    w->draw_content = cd_draw;
    w->event_content = cd_event;
    w->capture_key = cd_capture;
    w->edit_field = cd_edit_field;
    w->cursor_at = cd_cursor;
    w->close_query = cd_close;
    g_slot = idx;
    g_fn = fn;
    g_ctx = ctx;
    ui_invalidate_window(w);
    return 1;
}
