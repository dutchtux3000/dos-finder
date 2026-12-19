#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <mgrxkeys.h>
#include "apps/viewer/viewer.h"
#include "host/assoc.h"
#include "host/app_module.h"
#include "shell/app.h"
#include "shell/selection.h"
#include "shell/desktop_model.h"
#include "shell/folder_state.h"
#include "apps/search/search.h"
#include "fs/fs.h"
#include "net/profile.h"
#include "platform/perf.h"
#include "platform/plat.h"
#include "ui/finderui.h"
#include "ui/damage.h"

/* One chooser for File > Open With and Settings > File Associations.
 * A click selects a row. Open, Return, and the default button confirm it. */

#define CHOOSE_ROW 16
#define CHOOSE_VIS 8
#define CHOOSE_PAD 12
#define CHOOSE_CANCEL_W 72
#define CHOOSE_CLEAR_W 172
#define CHOOSE_OK_W 64
#define CAND_MAX 48
#define EXT_LIST_MAX 96
#define FOCUS_LIST 0
#define FOCUS_CHECK 1
#define FOCUS_CANCEL 2
#define FOCUS_CLEAR 3
#define FOCUS_OK 4

typedef struct ChooseGeom {
    int x, y, w, h;
    int title_y;
    int list_x, list_y, list_w, rows;
    int check_x, check_y;
    int btn_y;
    int cancel_x, clear_x, ok_x;
    int cancel_w, clear_w, ok_w;
    int title_h;
} ChooseGeom;

static AssocChoose *g_choice;
static int g_hilite;
static int g_top;
static int g_focus;
static int g_check;
static int g_arm;
static int g_result;
static int g_running;
static char g_title1[96];
static char g_title2[96];
static AssocClaim g_claims[APP_CLAIM_MAX];
static AssocCandidate g_cands[CAND_MAX];
static const char *g_ptrs[EXT_LIST_MAX];
static char g_exts[EXT_LIST_MAX][APP_EXT_N];
static char g_ext_labels[EXT_LIST_MAX][80];
static char g_check_label[80];
static char g_edit_title[80];

static void choose_geom(ChooseGeom *g);
static void choose_invalidate(void);
static void finish(int result);

static void
copy_text(char *dst, int n, const char *src)
{
    int i;

    if (dst == NULL || n <= 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    for (i = 0; i < n - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static void
upper_text(char *dst, int n, const char *src)
{
    int i;

    copy_text(dst, n, src);
    if (dst == NULL) {
        return;
    }
    for (i = 0; dst[i] != '\0'; i++) {
        if (dst[i] >= 'a' && dst[i] <= 'z') {
            dst[i] = (char)(dst[i] - 'a' + 'A');
        }
    }
}

static int
check_shown(void)
{
    if (g_choice == NULL || g_choice->check == NULL || g_choice->check[0] == '\0') {
        return 0;
    }
    if (g_choice->row_check == NULL || g_hilite < 0) {
        return 0;
    }
    return g_choice->row_check(g_choice->row_ctx, g_hilite) ? 1 : 0;
}

static void
sync_check(void)
{
    if (!check_shown()) {
        g_check = 0;
    }
}

static void
prepare_title(const char *title, int width)
{
    int len, i, cut;

    g_title2[0] = '\0';
    if (title == NULL || title[0] == '\0') {
        title = "Open with";
    }
    len = (int)strlen(title);
    if (len >= (int)sizeof(g_title1)) {
        len = (int)sizeof(g_title1) - 1;
    }
    memcpy(g_title1, title, (size_t)len);
    g_title1[len] = '\0';
    if (ui_text_width(g_title1) <= width) {
        return;
    }
    cut = -1;
    for (i = 0; i < len; i++) {
        char save;
        int fit;

        if (g_title1[i] != ' ') {
            continue;
        }
        save = g_title1[i];
        g_title1[i] = '\0';
        fit = ui_text_width(g_title1) <= width;
        g_title1[i] = save;
        if (fit) {
            cut = i;
        } else {
            break;
        }
    }
    if (cut <= 0) {
        return;
    }
    memcpy(g_title2, g_title1 + cut + 1, (size_t)(len - cut));
    g_title1[cut] = '\0';
}

static void
choose_geom(ChooseGeom *g)
{
    int inset, title_w, lines, list_h, check_h;

    memset(g, 0, sizeof(*g));
    g->w = UI_DIALOG_W;
    inset = UI_DIALOG_FRAME + CHOOSE_PAD;
    title_w = g->w - 2 * inset;
    prepare_title(g_choice != NULL ? g_choice->title : NULL, title_w);
    lines = g_title2[0] != '\0' ? 2 : 1;
    g->title_h = lines * ui_text_height();
    /* Eight rows is the floor, so a short list does not shrink the dialog. */
    g->rows = CHOOSE_VIS;
    list_h = g->rows * CHOOSE_ROW + 2;
    check_h = 0;
    if (g_choice != NULL && g_choice->check != NULL && g_choice->check[0] != '\0') {
        check_h = 16 + 8;
    }
    g->h = 2 * inset + g->title_h + 8 + list_h + 8 + check_h + UI_BTN_H;
    g->x = (UI_SCREEN_W - g->w) / 2;
    g->y = (UI_SCREEN_H - g->h) / 2;
    if (g->x < 0) {
        g->x = 0;
    }
    if (g->y < UI_MENUBAR_H) {
        g->y = UI_MENUBAR_H;
    }
    g->title_y = g->y + inset;
    g->list_x = g->x + inset;
    g->list_y = g->title_y + g->title_h + 8;
    g->list_w = title_w;
    g->check_x = g->list_x;
    g->check_y = g->list_y + list_h + 8;
    g->btn_y = g->y + g->h - inset - UI_BTN_H;
    g->ok_w = CHOOSE_OK_W;
    g->cancel_w = CHOOSE_CANCEL_W;
    g->clear_w = (g_choice != NULL && g_choice->allow_clear) ? CHOOSE_CLEAR_W : 0;
    g->ok_x = g->x + g->w - inset - g->ok_w;
    if (g->clear_w > 0) {
        g->clear_x = g->ok_x - 8 - g->clear_w;
        g->cancel_x = g->clear_x - 8 - g->cancel_w;
    } else {
        g->cancel_x = g->ok_x - 8 - g->cancel_w;
    }
}

static const char *
choose_label(void *ctx, int index)
{
    const char *const *labels;

    labels = (const char *const *)ctx;
    if (labels == NULL || labels[index] == NULL) {
        return "";
    }
    return labels[index];
}

static int
button_at(const ChooseGeom *g, int mx, int my)
{
    if (ui_in_rect(mx, my, g->cancel_x, g->btn_y, g->cancel_w, UI_BTN_H)) {
        return FOCUS_CANCEL;
    }
    if (g->clear_w > 0
        && ui_in_rect(mx, my, g->clear_x, g->btn_y, g->clear_w, UI_BTN_H)) {
        return FOCUS_CLEAR;
    }
    if (ui_in_rect(mx, my, g->ok_x, g->btn_y, g->ok_w, UI_BTN_H)) {
        return FOCUS_OK;
    }
    return 0;
}

static int
pressed_button(const ChooseGeom *g, int which)
{
    UiState *ui;

    if (g_arm != which) {
        return 0;
    }
    ui = ui_get();
    return button_at(g, ui->mouse_x, ui->mouse_y) == which;
}

static void
choose_draw(void)
{
    ChooseGeom g;
    const char *ok;
    int open_default;

    if (g_choice == NULL) {
        return;
    }
    choose_geom(&g);
    ui_draw_modal_frame(g.x, g.y, g.w, g.h);
    ui_clip_push(g.x + UI_DIALOG_FRAME, g.y + UI_DIALOG_FRAME,
                 g.x + g.w - UI_DIALOG_FRAME - 1, g.y + g.h - UI_DIALOG_FRAME - 1);
    ui_text(g.list_x, g.title_y, g_title1, GrBlack(), GrWhite());
    if (g_title2[0] != '\0') {
        ui_text(g.list_x, g.title_y + ui_text_height(), g_title2, GrBlack(), GrWhite());
    }
    ui_draw_inline_choice_list(g.list_x, g.list_y, g.list_w, CHOOSE_ROW,
                               g_choice->count, g_top, g.rows, g_choice->selected,
                               g_hilite, choose_label, (void *)g_choice->labels);
    if (check_shown()) {
        ui_draw_checkbox(g.check_x, g.check_y + 2, UI_CHECKBOX_SIZE, g_check,
                         g_arm == FOCUS_CHECK);
        ui_text(g.check_x + UI_CHECKBOX_SIZE + 8, g.check_y, g_choice->check, GrBlack(),
                GrWhite());
        if (g_focus == FOCUS_CHECK) {
            ui_draw_focus_outline(g.check_x, g.check_y + 2, UI_CHECKBOX_SIZE,
                                  UI_CHECKBOX_SIZE, UI_DEFAULT_RING);
        }
    }
    open_default =
        g_focus == FOCUS_OK || g_focus == FOCUS_LIST || g_focus == FOCUS_CHECK;
    ui_draw_button(g.cancel_x, g.btn_y, g.cancel_w, UI_BTN_H, "Cancel",
                   pressed_button(&g, FOCUS_CANCEL), g_focus == FOCUS_CANCEL);
    if (g.clear_w > 0) {
        ui_draw_button(g.clear_x, g.btn_y, g.clear_w, UI_BTN_H, "Use Finder Default",
                       pressed_button(&g, FOCUS_CLEAR), g_focus == FOCUS_CLEAR);
    }
    ok = g_choice->ok_label != NULL && g_choice->ok_label[0] != '\0'
             ? g_choice->ok_label
             : "Open";
    ui_draw_button(g.ok_x, g.btn_y, g.ok_w, UI_BTN_H, ok, pressed_button(&g, FOCUS_OK),
                   open_default);
    ui_clip_pop();
}

static void
choose_invalidate(void)
{
    ChooseGeom g;

    if (g_choice == NULL) {
        return;
    }
    choose_geom(&g);
    ui_invalidate(g.x, g.y, g.w + UI_SHADOW, g.h + UI_SHADOW);
}

static int
choose_hits(int x, int y, int w, int h)
{
    ChooseGeom g;

    if (g_choice == NULL) {
        return 0;
    }
    choose_geom(&g);
    return ui_damage_overlap(g.x, g.y, g.w + UI_SHADOW, g.h + UI_SHADOW, x, y, w, h);
}

static void
choose_wheel(int x, int y, int dy)
{
    ChooseGeom g;
    int max_top;

    if (g_choice == NULL) {
        return;
    }
    choose_geom(&g);
    if (!ui_in_rect(x, y, g.list_x, g.list_y, g.list_w, g.rows * CHOOSE_ROW + 2)) {
        return;
    }
    max_top = g_choice->count - g.rows;
    if (max_top < 0) {
        max_top = 0;
    }
    g_top += dy;
    if (g_top < 0) {
        g_top = 0;
    }
    if (g_top > max_top) {
        g_top = max_top;
    }
    choose_invalidate();
}

static void
reveal_hilite(void)
{
    ChooseGeom g;

    choose_geom(&g);
    if (g_hilite < g_top) {
        g_top = g_hilite;
    }
    if (g_hilite >= g_top + g.rows) {
        g_top = g_hilite - g.rows + 1;
    }
    if (g_top < 0) {
        g_top = 0;
    }
}

static void
finish(int result)
{
    if (result >= 0 && g_choice != NULL) {
        g_choice->check_on = g_check;
        g_choice->hilite = g_hilite;
    }
    g_result = result;
    g_running = 0;
}

static int
focus_order(int *order)
{
    int n;

    n = 0;
    order[n++] = FOCUS_LIST;
    if (check_shown()) {
        order[n++] = FOCUS_CHECK;
    }
    order[n++] = FOCUS_CANCEL;
    if (g_choice != NULL && g_choice->allow_clear) {
        order[n++] = FOCUS_CLEAR;
    }
    order[n++] = FOCUS_OK;
    return n;
}

static void
activate_focus(void)
{
    if (g_focus == FOCUS_CANCEL) {
        finish(-1);
        return;
    }
    if (g_focus == FOCUS_CLEAR && g_choice != NULL && g_choice->allow_clear) {
        finish(-2);
        return;
    }
    if (g_focus == FOCUS_CHECK && check_shown()) {
        g_check = !g_check;
        choose_invalidate();
        return;
    }
    if (g_choice != NULL && g_hilite >= 0 && g_hilite < g_choice->count) {
        finish(g_hilite);
    }
}

static int
key_return(long k)
{
    return k == GrKey_Return || k == '\n' || k == '\r';
}

static void
choose_key(const GrEvent *ev)
{
    int order[5], n, dir;
    long k;

    k = ev->p1;
    if (k == GrKey_Escape) {
        finish(-1);
        return;
    }
    dir = ui_tab_direction(ev);
    if (dir != 0) {
        n = focus_order(order);
        g_focus = ui_focus_next(order, n, g_focus, dir);
        choose_invalidate();
        return;
    }
    if (ui_choice_navigate(k, g_choice->count, &g_hilite)) {
        reveal_hilite();
        sync_check();
        if (g_focus == FOCUS_CHECK && !check_shown()) {
            g_focus = FOCUS_LIST;
        }
        choose_invalidate();
        return;
    }
    if (k == ' ') {
        if ((g_focus == FOCUS_CHECK || g_focus == FOCUS_LIST) && check_shown()) {
            g_check = !g_check;
            choose_invalidate();
            return;
        }
        activate_focus();
        return;
    }
    if (key_return(k)) {
        if (g_focus == FOCUS_CHECK && check_shown()) {
            g_check = !g_check;
            choose_invalidate();
            return;
        }
        activate_focus();
    }
}

static void
choose_pointer(const GrEvent *ev)
{
    ChooseGeom g;
    int mx, my, row, arm;

    mx = (int)ev->p2;
    my = (int)ev->p3;
    ui_pointer_position(mx, my);
    choose_geom(&g);
    if (ev->type == GREV_MMOVE) {
        if (g_arm != 0) {
            choose_invalidate();
        }
        return;
    }
    if (ev->type != GREV_MOUSE) {
        return;
    }
    if (ev->p1 == GRMOUSE_LB_PRESSED) {
        row = ui_choice_row_at(g.list_x, g.list_y, g.list_w, CHOOSE_ROW,
                               g_choice->count, g_top, g.rows, mx, my);
        if (row >= 0) {
            g_hilite = row;
            g_focus = FOCUS_LIST;
            reveal_hilite();
            sync_check();
            g_arm = 0;
            choose_invalidate();
            return;
        }
        if (check_shown() && ui_in_rect(mx, my, g.check_x, g.check_y, g.list_w, 16)) {
            g_focus = FOCUS_CHECK;
            g_arm = FOCUS_CHECK;
            choose_invalidate();
            return;
        }
        arm = button_at(&g, mx, my);
        if (arm != 0) {
            g_focus = arm;
            g_arm = arm;
            choose_invalidate();
        }
        return;
    }
    if (ev->p1 == GRMOUSE_LB_RELEASED) {
        arm = g_arm;
        g_arm = 0;
        if (arm == FOCUS_CHECK && check_shown()
            && ui_in_rect(mx, my, g.check_x, g.check_y, g.list_w, 16)) {
            g_check = !g_check;
            choose_invalidate();
            return;
        }
        if (arm != 0 && button_at(&g, mx, my) == arm) {
            activate_focus();
            return;
        }
        choose_invalidate();
    }
}

static void
choose_wait(GrEvent *ev)
{
    ui_idle_tick();
    ui_wait_event(ev, ui_idle_wake(ui_clock_wake_ms()));
}

int
assoc_choose(AssocChoose *choice)
{
    UiState *ui;
    GrEvent ev;
    int result;

    if (choice == NULL || choice->count < 1 || choice->labels == NULL) {
        return -1;
    }
    ui = ui_get();
    if (ui->modal.open) {
        return -1;
    }
    g_choice = choice;
    g_hilite = choice->hilite;
    if (g_hilite < 0 || g_hilite >= choice->count) {
        g_hilite = choice->selected >= 0 ? choice->selected : 0;
    }
    if (g_hilite < 0 || g_hilite >= choice->count) {
        g_hilite = 0;
    }
    g_check = choice->check_on ? 1 : 0;
    g_top = 0;
    g_focus = FOCUS_LIST;
    g_arm = 0;
    g_result = -1;
    g_running = 1;
    reveal_hilite();
    sync_check();
    ui->modal.open = 1;
    ui->modal.draw = choose_draw;
    ui->modal.invalidate = choose_invalidate;
    ui->modal.hits = choose_hits;
    ui->modal.cursor = NULL;
    ui->modal.wheel = choose_wheel;
    choose_invalidate();
    ui_frame();
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    while (g_running) {
        perf_loop_begin();
        choose_wait(&ev);
        if (ui_filter_event(&ev)) {
            /* Help consumed this event. The chooser stays open. */
        } else if (ev.type == GREV_NULL) {
        } else if (ev.type == GREV_KEY) {
            if (ui_perf_key(&ev) || ui_mem_key(&ev)) {
            } else if (ui_keyboard_accept(&ev)) {
                ui_keyboard_activity();
                choose_key(&ev);
            }
        } else if (ev.type == GREV_MOUSE || ev.type == GREV_MMOVE) {
            if (!ui_wheel_dispatch(&ev)) {
                choose_pointer(&ev);
            }
        } else if (ev.type == GREV_WMEND) {
            finish(-1);
        }
        ui_frame();
        perf_loop_end();
        ui_clock_refresh();
    }
    result = g_result;
    ui->modal.draw = NULL;
    ui->modal.invalidate = NULL;
    ui->modal.hits = NULL;
    ui->modal.cursor = NULL;
    ui->modal.wheel = NULL;
    ui->modal.open = 0;
    choose_invalidate();
    ui_frame();
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    g_choice = NULL;
    return result;
}

static void
app_label(const char *id, char *label, int n)
{
    const char *resident;

    label[0] = '\0';
    if (app_catalog_cached(id, label, n) && label[0] != '\0') {
        return;
    }
    resident = assoc_resident_name(id);
    if (resident != NULL) {
        copy_text(label, n, resident);
        return;
    }
    copy_text(label, n, id);
}

static void
sort_candidates(AssocCandidate *rows, int n)
{
    int i, j;
    AssocCandidate key;

    for (i = 1; i < n; i++) {
        key = rows[i];
        j = i;
        while (j > 0 && strcasecmp(rows[j - 1].label, key.label) > 0) {
            rows[j] = rows[j - 1];
            j--;
        }
        rows[j] = key;
    }
}

static int
find_id(const AssocCandidate *rows, int n, const char *id)
{
    int i;

    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    for (i = 0; i < n; i++) {
        if (strcasecmp(rows[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

static int
add_candidate(AssocCandidate *rows, int n, int cap, const char *id, int declares,
              int missing)
{
    if (id == NULL || id[0] == '\0' || n >= cap || find_id(rows, n, id) >= 0) {
        return n;
    }
    memset(&rows[n], 0, sizeof(rows[n]));
    upper_text(rows[n].id, APP_ID_N, id);
    app_label(rows[n].id, rows[n].label, (int)sizeof(rows[n].label));
    if (missing && rows[n].label[0] != '\0') {
        char marked[96];

        snprintf(marked, sizeof(marked), "%.69s (missing)", rows[n].label);
        copy_text(rows[n].label, (int)sizeof(rows[n].label), marked);
    }
    rows[n].declares = declares;
    rows[n].missing = missing;
    return n + 1;
}

static int
candidate_declares(void *ctx, int row)
{
    const AssocCandidate *rows;

    rows = ctx;
    if (rows == NULL || row < 0) {
        return 0;
    }
    return rows[row].declares && !rows[row].missing;
}

static int
build_open_with(const char *filename, AssocCandidate *rows, int cap, int *mark)
{
    AssocDecision decision;
    char ext[APP_EXT_N], saved[APP_ID_N];
    int nclaims, i, n, editor;

    nclaims = assoc_collect(g_claims, APP_CLAIM_MAX);
    assoc_ext_of(filename, ext, (int)sizeof(ext));
    saved[0] = '\0';
    if (ext[0] != '\0') {
        assoc_saved(ext, saved, (int)sizeof(saved));
    }
    assoc_decide(g_claims, nclaims, ext, saved[0] != '\0' ? saved : NULL, &decision);
    n = assoc_viewer_available() ? add_candidate(rows, 0, cap, VIEWER_APP_ID, 1, 0) : 0;
    for (i = 0; i < nclaims && n < cap; i++) {
        if (ext[0] != '\0' && strcasecmp(g_claims[i].ext, ext) == 0) {
            n = add_candidate(rows, n, cap, g_claims[i].app, 1, 0);
        }
    }
    editor = ext[0] == '\0' || !assoc_factory(ext, NULL, 0, NULL, 0);
    if (editor && assoc_text_available()) {
        n = add_candidate(rows, n, cap, "EDITOR.APP", 0, 0);
    }
    sort_candidates(rows, n);
    *mark = -1;
    if (decision.kind == ASSOC_OPEN) {
        *mark = find_id(rows, n, decision.app);
    } else if (decision.kind == ASSOC_TEXT) {
        *mark = find_id(rows, n, "EDITOR.APP");
    }
    return n;
}

int
assoc_prompt_open(const char *logical, const char *title)
{
    AssocChoose choice;
    char name[FS_NAME_N], ext[APP_EXT_N];
    int n, i, row, remember;

    if (logical == NULL || logical[0] == '\0') {
        return -1;
    }
    app_catalog_ensure();
    name[0] = '\0';
    if (fs_basename(logical, name, (int)sizeof(name)) != 0) {
        copy_text(name, (int)sizeof(name), logical);
    }
    if (connection_path_id(logical) || fs_is_app_name(name) || fs_is_zip_name(name)) {
        /* Finder handles normal Open for these files. Offer inspection once. */
        n = assoc_viewer_available()
                ? add_candidate(g_cands, 0, CAND_MAX, VIEWER_APP_ID, 0, 0)
                : 0;
        row = -1;
        ext[0] = '\0';
    } else {
        n = build_open_with(name, g_cands, CAND_MAX, &row);
        assoc_ext_of(name, ext, (int)sizeof(ext));
    }
    if (n < 1) {
        ui_error("No application is available for this file.");
        return -1;
    }
    g_check_label[0] = '\0';
    if (ext[0] != '\0') {
        snprintf(g_check_label, sizeof(g_check_label),
                 "Always use this app for .%s files", ext);
    }
    for (i = 0; i < n; i++) {
        g_ptrs[i] = g_cands[i].label;
    }
    memset(&choice, 0, sizeof(choice));
    choice.title = title != NULL && title[0] != '\0' ? title : "Open with";
    choice.labels = g_ptrs;
    choice.count = n;
    choice.selected = row;
    choice.hilite = row >= 0 ? row : 0;
    choice.check = g_check_label[0] != '\0' ? g_check_label : NULL;
    choice.check_on = 0;
    choice.row_check = candidate_declares;
    choice.row_ctx = g_cands;
    choice.ok_label = "Open";
    choice.allow_clear = 0;
    row = assoc_choose(&choice);
    if (row < 0 || row >= n) {
        return -1;
    }
    remember = choice.check_on && g_cands[row].declares && ext[0] != '\0';
    plat_log("document open with %s remember %d", g_cands[row].id, remember);
    return finder_open_app(logical, g_cands[row].id, remember);
}

static int
push_ext(char exts[][APP_EXT_N], int n, int cap, const char *ext)
{
    char token[APP_EXT_N];
    int i;

    if (ext == NULL || ext[0] == '\0' || n >= cap) {
        return n;
    }
    upper_text(token, (int)sizeof(token), ext);
    for (i = 0; i < n; i++) {
        if (strcmp(exts[i], token) == 0) {
            return n;
        }
    }
    copy_text(exts[n], APP_EXT_N, token);
    return n + 1;
}

static void
sort_exts(char exts[][APP_EXT_N], int n)
{
    int i, j;
    char key[APP_EXT_N];

    for (i = 1; i < n; i++) {
        copy_text(key, APP_EXT_N, exts[i]);
        j = i;
        while (j > 0 && strcmp(exts[j - 1], key) > 0) {
            copy_text(exts[j], APP_EXT_N, exts[j - 1]);
            j--;
        }
        copy_text(exts[j], APP_EXT_N, key);
    }
}

static void
draft_saved(const FinderPrefs *draft, const char *ext, char *app, int n)
{
    int i;

    app[0] = '\0';
    for (i = 0; i < draft->assoc_count; i++) {
        if (strcasecmp(draft->assoc_ext[i], ext) == 0) {
            copy_text(app, n, draft->assoc_app[i]);
            return;
        }
    }
}

static void
draft_clear_ext(FinderPrefs *draft, const char *ext)
{
    int i, j;

    for (i = 0; i < draft->assoc_count; i++) {
        if (strcasecmp(draft->assoc_ext[i], ext) != 0) {
            continue;
        }
        for (j = i; j < draft->assoc_count - 1; j++) {
            memcpy(draft->assoc_ext[j], draft->assoc_ext[j + 1], APP_EXT_N);
            memcpy(draft->assoc_app[j], draft->assoc_app[j + 1], APP_ID_N);
        }
        draft->assoc_count--;
        draft->assoc_ext[draft->assoc_count][0] = '\0';
        draft->assoc_app[draft->assoc_count][0] = '\0';
        return;
    }
}

static void
draft_set_ext(FinderPrefs *draft, const char *ext, const char *app)
{
    int i;

    for (i = 0; i < draft->assoc_count; i++) {
        if (strcasecmp(draft->assoc_ext[i], ext) == 0) {
            upper_text(draft->assoc_app[i], APP_ID_N, app);
            return;
        }
    }
    if (draft->assoc_count >= APP_ASSOC_MAX) {
        ui_alert("Too many file associations.");
        return;
    }
    upper_text(draft->assoc_ext[draft->assoc_count], APP_EXT_N, ext);
    upper_text(draft->assoc_app[draft->assoc_count], APP_ID_N, app);
    draft->assoc_count++;
}

static void
ext_status(const FinderPrefs *draft, const char *ext, char *status, int n)
{
    AssocDecision decision;
    char saved[APP_ID_N];
    int nclaims;

    nclaims = assoc_collect(g_claims, APP_CLAIM_MAX);
    draft_saved(draft, ext, saved, (int)sizeof(saved));
    assoc_decide(g_claims, nclaims, ext, saved[0] != '\0' ? saved : NULL, &decision);
    if (saved[0] != '\0' && decision.kind == ASSOC_MISSING) {
        snprintf(status, (size_t)n, "%s (missing)", saved);
        return;
    }
    if (decision.kind == ASSOC_OPEN) {
        app_label(decision.app, status, n);
        return;
    }
    if (decision.kind == ASSOC_CHOOSE) {
        copy_text(status, n, "Ask when opening");
        return;
    }
    if (decision.kind == ASSOC_NONE || !assoc_text_available()) {
        copy_text(status, n, "No application");
        return;
    }
    copy_text(status, n, "Text Editor");
}

static int
build_claimants(const FinderPrefs *draft, const char *ext, AssocCandidate *rows,
                int cap, int *mark)
{
    AssocDecision decision;
    char saved[APP_ID_N];
    int nclaims, i, n;

    nclaims = assoc_collect(g_claims, APP_CLAIM_MAX);
    draft_saved(draft, ext, saved, (int)sizeof(saved));
    assoc_decide(g_claims, nclaims, ext, saved[0] != '\0' ? saved : NULL, &decision);
    n = assoc_viewer_available() ? add_candidate(rows, 0, cap, VIEWER_APP_ID, 1, 0) : 0;
    for (i = 0; i < nclaims; i++) {
        if (strcasecmp(g_claims[i].ext, ext) == 0) {
            n = add_candidate(rows, n, cap, g_claims[i].app, 1, 0);
        }
    }
    if (saved[0] != '\0' && find_id(rows, n, saved) < 0) {
        n = add_candidate(rows, n, cap, saved, 0, 1);
    }
    sort_candidates(rows, n);
    *mark = find_id(rows, n, saved);
    if (*mark < 0 && decision.kind == ASSOC_OPEN) {
        *mark = find_id(rows, n, decision.app);
    }
    return n;
}

static int
fill_ext_list(const FinderPrefs *draft)
{
    char status[64];
    int next, i, n;

    n = 0;
    for (i = 0; i < draft->assoc_count; i++) {
        n = push_ext(g_exts, n, EXT_LIST_MAX, draft->assoc_ext[i]);
    }
    for (i = 0; i < assoc_factory_count(); i++) {
        char ext[APP_EXT_N];

        assoc_factory_row(i, ext, (int)sizeof(ext), NULL, 0, NULL, 0);
        n = push_ext(g_exts, n, EXT_LIST_MAX, ext);
    }
    next = assoc_collect(g_claims, APP_CLAIM_MAX);
    for (i = 0; i < next; i++) {
        n = push_ext(g_exts, n, EXT_LIST_MAX, g_claims[i].ext);
    }
    if (n < 1) {
        return 0;
    }
    sort_exts(g_exts, n);
    for (i = 0; i < n; i++) {
        ext_status(draft, g_exts[i], status, (int)sizeof(status));
        snprintf(g_ext_labels[i], sizeof(g_ext_labels[i]), "%-12.12s  %.63s", g_exts[i],
                 status);
    }
    return n;
}

static int
assoc_changed(const FinderPrefs *before, const FinderPrefs *draft)
{
    return before->assoc_count != draft->assoc_count
           || memcmp(before->assoc_ext, draft->assoc_ext, sizeof(before->assoc_ext))
                  != 0
           || memcmp(before->assoc_app, draft->assoc_app, sizeof(before->assoc_app))
                  != 0;
}

int
assoc_extension_rows(const FinderPrefs *draft, char exts[][APP_EXT_N],
                     char labels[][ASSOC_LABEL_N], int cap)
{
    int n, i, copy;

    if (draft == NULL || cap < 1) {
        return 0;
    }
    app_catalog_ensure();
    n = fill_ext_list(draft);
    copy = n < cap ? n : cap;
    for (i = 0; i < copy; i++) {
        if (exts != NULL) {
            copy_text(exts[i], APP_EXT_N, g_exts[i]);
        }
        if (labels != NULL) {
            copy_text(labels[i], ASSOC_LABEL_N, g_ext_labels[i]);
        }
    }
    return copy;
}

int
assoc_edit_extension(FinderPrefs *draft, const char *ext)
{
    FinderPrefs before;
    AssocChoose choice;
    int next, i, mark;

    if (draft == NULL || ext == NULL || ext[0] == '\0') {
        return 0;
    }
    before = *draft;
    app_catalog_ensure();
    mark = -1;
    next = build_claimants(draft, ext, g_cands, CAND_MAX, &mark);
    if (next < 1) {
        ui_alert("No application is available for this file.");
        return 0;
    }
    for (i = 0; i < next; i++) {
        g_ptrs[i] = g_cands[i].label;
    }
    snprintf(g_edit_title, sizeof(g_edit_title), "Application for .%s files", ext);
    for (;;) {
        memset(&choice, 0, sizeof(choice));
        choice.title = g_edit_title;
        choice.labels = g_ptrs;
        choice.count = next;
        choice.selected = mark;
        choice.hilite = mark >= 0 ? mark : 0;
        choice.ok_label = "OK";
        choice.allow_clear = 1;
        i = assoc_choose(&choice);
        if (i == -2) {
            draft_clear_ext(draft, ext);
            break;
        }
        if (i < 0 || i >= next) {
            break;
        }
        if (g_cands[i].missing) {
            plat_beep();
            continue;
        }
        draft_set_ext(draft, ext, g_cands[i].id);
        break;
    }
    return assoc_changed(&before, draft) ? 1 : 0;
}

int
assoc_edit_overrides(FinderPrefs *draft)
{
    FinderPrefs before;
    AssocChoose choice;
    int i, n, row;

    if (draft == NULL) {
        return 0;
    }
    before = *draft;
    app_catalog_ensure();
    for (;;) {
        n = fill_ext_list(draft);
        if (n < 1) {
            break;
        }
        for (i = 0; i < n; i++) {
            g_ptrs[i] = g_ext_labels[i];
        }
        memset(&choice, 0, sizeof(choice));
        choice.title = "File Associations";
        choice.labels = g_ptrs;
        choice.count = n;
        choice.selected = -1;
        choice.hilite = 0;
        choice.ok_label = "OK";
        row = assoc_choose(&choice);
        if (row < 0 || row >= n) {
            break;
        }
        assoc_edit_extension(draft, g_exts[row]);
    }
    return assoc_changed(&before, draft) ? 1 : 0;
}

int
app_selected_file(char *path, int path_n, unsigned long *size)
{
    FolderView *folder;
    FolderItem *item;
    UiState *ui;
    AppDesktopItem *desk;
    unsigned attr;
    int i, found;

    if (path == NULL || path_n <= 1) {
        return 0;
    }
    path[0] = '\0';
    if (size) {
        *size = 0;
    }
    if (app_search_selected(path, path_n, &attr, NULL, 0)) {
        return !(attr & (FS_ATTR_DIR | FS_ATTR_TRACK));
    }
    folder = app_selection_front_folder();
    if (folder != NULL) {
        if (folder_state_sel_count(folder) != 1) {
            return 0;
        }
        item = folder_state_primary(folder);
        if (item == NULL || !item->selected || item->file == NULL
            || (item->file->attr & (FS_ATTR_DIR | FS_ATTR_TRACK))) {
            return 0;
        }
        if (fs_join(path, path_n, folder->path, item->file->label) != 0) {
            path[0] = '\0';
            return 0;
        }
        if (size) {
            *size = item->file->size;
        }
        return 1;
    }
    if (!app_selection_desktop_front()) {
        return 0;
    }
    ui = ui_get();
    found = -1;
    for (i = 0; i < ui->ndesk; i++) {
        if (!ui->desk[i].selected) {
            continue;
        }
        if (found >= 0) {
            return 0;
        }
        found = i;
    }
    if (found < 0) {
        return 0;
    }
    desk = app_desktop_data(&ui->desk[found]);
    if (desk == NULL || desk->is_trash || desk->connection != 0 || desk->is_folder
        || desk->volume || desk->path[0] == '\0') {
        return 0;
    }
    copy_text(path, path_n, desk->path);
    return path[0] != '\0';
}

/* Menu updates use listing data. Recheck the live path on invocation. */
static int
selection_allows_open_with(const char *path)
{
    return assoc_viewer_available()
           || (!connection_path_id(path) && !fs_is_app_name(path)
               && !fs_is_zip_name(path));
}

int
app_open_with_enabled(void)
{
    char path[FS_PATH_N];

    return app_selected_file(path, sizeof(path), NULL)
           && selection_allows_open_with(path);
}

void
app_open_with(void)
{
    char path[FS_PATH_N];

    if (!app_selected_file(path, sizeof(path), NULL)
        || !selection_allows_open_with(path)
        || (!connection_path_id(path) && fs_is_dir(path))) {
        plat_beep();
        return;
    }
    assoc_prompt_open(path, "Open with");
}
