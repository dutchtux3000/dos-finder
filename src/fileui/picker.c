#include "res/resources.h"
#include "fileui/fileui.h"
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "ui/damage.h"
#include "fs/fs.h"
#include "platform/perf.h"
#include "platform/plat.h"

typedef struct {
    int save_mode;
    char dir[UI_PATH_N];
    char filename[UI_FIELD_N];
    UiTextField name_field;
    int list_top;
    int list_sel;
    int vol_index;
    /* Keyboard focus. One control owns the keys.
     * 0 directory, 1 list, 2 name (Save), 3 drive, 4 desktop,
     * 5 open/save/select, 6 cancel. */
    int focus;
    const char *action;
} UiFilePicker;

static UiFilePicker g_picker;
static void (*g_media_changed)(int volume);

#define SAVE_LABEL_H 14
#define SAVE_LABEL_GAP 4
#define SAVE_LIST_GAP 8
#define SAVE_BOTTOM 16

/* Keyboard focus. One control owns the keys. */
#define PICK_DIR      0
#define PICK_LIST     1
#define PICK_NAME     2
#define PICK_DRIVE    3
#define PICK_DESKTOP  4
#define PICK_ACTION   5
#define PICK_CANCEL   6
/* Same gap as Open/Save/Select and Cancel. */
#define PICK_BTN_GAP  8

static FolderModel *g_pick_model;
static int g_pick_result; /* 0 running, 1 ok, -1 cancel */
static char g_pick_out[FS_PATH_N];
static int g_field_drag;
static int g_scroll_drag;
/* List double-click. -1 means the next click only selects. */
static int g_list_click_row = -1;
static long g_list_click_time;
static int g_list_click_x;
static int g_list_click_y;
static int g_scroll_grab;
/* 1 while a thumb drag keeps the file rows where they are. */
static int g_scroll_hold;
static int g_scroll_hold_top;
/* 1 up, 2 down. live repeats until that end of the list. */
static int g_plist_arrow;
static int g_plist_live;
static long g_plist_next;
/* One-shot directory for the next folder pick. Empty uses the front folder. */
static char g_pick_seed[FS_PATH_N];

/* Ancestor menu under the directory button. Row 0 is the current folder.
 * Parents follow. The volume is last. Same sticky click as the menu bar:
 * the opening release sits on row 0, which the menu covers, so that release
 * does not choose. A drag onto a later row, or a later click, does. */
#define POP_MAX 24
#define POP_ROW_H 16
#define POP_LABEL_N 48

typedef struct {
    char path[FS_PATH_N];
    char label[POP_LABEL_N];
    int volume;
} PopRow;

static PopRow g_pop[POP_MAX];
static int g_pop_n;
static int g_pop_open;
static int g_pop_hilite;
static int g_pop_arm;
static int g_pop_skip_top;

typedef struct {
    int x, y, w, h;
    int lx, ly, lw, lh;
    int fx, fy, fw, fh;
} PickGeom;

static void
pick_geom(const UiFilePicker *p, PickGeom *g)
{
    g->w = UI_PICKER_W;
    g->h = (p->save_mode == 1) ? UI_PICKER_H + 40 : UI_PICKER_H;
    g->x = (UI_SCREEN_W - g->w) / 2;
    g->y = (UI_SCREEN_H - g->h) / 2;
    g->lx = g->x + 16;
    g->ly = g->y + 40;
    g->lw = g->w - 16 - 16 - UI_PICKER_BTN_W - 16;
    if (p->save_mode == 1) {
        /* List stops above the label. The filename box matches the list width. */
        g->fh = UI_FIELD_H;
        g->fw = g->lw;
        g->fx = g->lx;
        g->fy = g->y + g->h - SAVE_BOTTOM - g->fh;
        g->lh = (g->fy - SAVE_LABEL_GAP - SAVE_LABEL_H - SAVE_LIST_GAP) - g->ly;
        if (g->lh < UI_PICKER_LIST_H) {
            g->lh = UI_PICKER_LIST_H;
        }
    } else {
        g->fx = 0;
        g->fy = 0;
        g->fw = 0;
        g->fh = 0;
        g->lh = g->h - 40 - 16;
    }
}

static void pop_metrics(const PickGeom *g, int *x, int *y, int *w, int *h);

static void
invalidate_picker(void)
{
    PickGeom g;
    int x, y, w, h;

    pick_geom(&g_picker, &g);
    ui_invalidate(g.x, g.y, g.w + UI_SHADOW, g.h + UI_SHADOW);
    if (g_pop_open && g_pop_n > 0) {
        pop_metrics(&g, &x, &y, &w, &h);
        ui_invalidate(x, y, w + UI_SHADOW, h + UI_SHADOW);
    }
}

static int
list_vis(const PickGeom *g)
{
    int vis;

    /* Rows start 1px under the top border. Count only rows the draw loop
     * paints in full, so the last file can scroll into that last slot. */
    vis = (g->lh - 1) / UI_PICKER_LIST_H;
    if (vis < 1) {
        vis = 1;
    }
    return vis;
}

static void clamp_top(UiFilePicker *p, int vis);
static void save_name_from_list(UiFilePicker *p);

static void
reveal_sel(UiFilePicker *p, int vis)
{
    if (vis < 1) {
        vis = 1;
    }
    if (p->list_sel < 0) {
        return;
    }
    if (p->list_sel < p->list_top) {
        p->list_top = p->list_sel;
    } else if (p->list_sel >= p->list_top + vis) {
        p->list_top = p->list_sel - vis + 1;
    }
    if (p->list_top < 0) {
        p->list_top = 0;
    }
    clamp_top(p, vis);
}

/* Keep display, navigation and acceptance on the same visible rows. */
static unsigned short g_pick_rows[FS_MAX_ENTRIES];
static int g_pick_count;
static int (*g_show_hidden)(void);

void
fileui_picker_hidden_handler(int (*show_hidden)(void))
{
    g_show_hidden = show_hidden;
}

static void
index_picker_rows(void)
{
    int i, show = g_show_hidden && g_show_hidden();

    g_pick_count = 0;
    if (!g_pick_model) return;
    for (i = 0; i < g_pick_model->listing.n; i++) {
        if (!show && (g_pick_model->listing.ents[i].attr & FS_ATTR_HIDDEN)) continue;
        g_pick_rows[g_pick_count++] = i;
    }
}

static FolderRecord *
pick_record(int row)
{
    return &g_pick_model->listing.ents[g_pick_rows[row]];
}

static int
list_count(void)
{
    return g_pick_model ? g_pick_count : 0;
}

static void
clamp_top(UiFilePicker *p, int vis)
{
    int maxs, n;

    if (vis < 1) {
        vis = 1;
    }
    n = list_count();
    maxs = n - vis;
    if (maxs < 0) {
        maxs = 0;
    }
    if (p->list_top < 0) {
        p->list_top = 0;
    }
    if (p->list_top > maxs) {
        p->list_top = maxs;
    }
}

/* Directory, list, Save name, Drive, Desktop, Open/Save/Select, Cancel.
 * An empty list is not a stop. */
static int
pick_chain(const UiFilePicker *p, int *slots)
{
    int n;

    n = 0;
    slots[n++] = PICK_DIR;
    if (list_count() > 0) {
        slots[n++] = PICK_LIST;
    }
    if (p->save_mode == 1) {
        slots[n++] = PICK_NAME;
    }
    slots[n++] = PICK_DRIVE;
    slots[n++] = PICK_DESKTOP;
    slots[n++] = PICK_ACTION;
    slots[n++] = PICK_CANCEL;
    return n;
}

static void
pick_set_focus(UiFilePicker *p, int slot)
{
    PickGeom g;
    int n;

    p->focus = slot;
    if (slot == PICK_NAME) {
        n = (int)strlen(p->filename);
        p->name_field.focused = 1;
        p->name_field.caret = n;
        p->name_field.sel_a = n;
        p->name_field.sel_b = n;
        /* Name policy is refreshed when the directory changes. */
    } else {
        p->name_field.focused = 0;
    }
    if (slot == PICK_LIST) {
        n = list_count();
        if (n > 0 && (p->list_sel < 0 || p->list_sel >= n)) {
            p->list_sel = 0;
        }
        if (n > 0) {
            pick_geom(p, &g);
            reveal_sel(p, list_vis(&g));
        }
    }
    invalidate_picker();
}

static void
pick_move_focus(UiFilePicker *p, int dir)
{
    int slots[8], n;

    n = pick_chain(p, slots);
    pick_set_focus(p, ui_focus_next(slots, n, p->focus, dir));
}

/* After a directory change, the list is what the keys should move. */
static void
focus_browsing(UiFilePicker *p)
{
    if (list_count() > 0) {
        pick_set_focus(p, PICK_LIST);
    } else if (p->save_mode == 1) {
        pick_set_focus(p, PICK_NAME);
    } else {
        pick_set_focus(p, PICK_DIR);
    }
}

static int
col_btn_x(const PickGeom *g)
{
    return g->x + g->w - 16 - UI_PICKER_BTN_W;
}

static int
drive_btn_y(const PickGeom *g)
{
    return g->y + 40;
}

static int
desk_btn_y(const PickGeom *g)
{
    return drive_btn_y(g) + UI_BTN_H + PICK_BTN_GAP;
}

static void
list_scroll_rect(const PickGeom *g, int *x, int *y, int *h)
{
    *x = g->lx + g->lw - UI_SCROLL_W;
    *y = g->ly;
    *h = g->lh;
}

static void
scroll_by(UiFilePicker *p, int delta, int vis)
{
    p->list_top += delta;
    clamp_top(p, vis);
    invalidate_picker();
}

void
fileui_picker_wheel(int mx, int my, int dy)
{
    UiFilePicker *p;
    PickGeom g;
    int vis, top;

    if (dy == 0) {
        return;
    }
    p = &g_picker;
    pick_geom(p, &g);
    if (!ui_in_rect(mx, my, g.lx, g.ly, g.lw, g.lh)) {
        return;
    }
    vis = list_vis(&g);
    top = ui_wheel_rows(p->list_top, list_count(), vis, dy, 1);
    if (top != p->list_top) {
        p->list_top = top;
        invalidate_picker();
    }
}

static void
arm_list_arrow(int dir, int vis)
{
    UiFilePicker *p;
    int before;

    p = &g_picker;
    g_plist_arrow = dir;
    before = p->list_top;
    scroll_by(p, dir == 1 ? -1 : 1, vis);
    if (p->list_top != before) {
        g_plist_live = 1;
        g_plist_next = (long)GrMsecTime() + UI_SCROLL_ARROW_DELAY;
    } else {
        g_plist_live = 0;
    }
}

static void
list_arrow_up(void)
{
    if (g_plist_arrow == 0) {
        return;
    }
    g_plist_arrow = 0;
    g_plist_live = 0;
    invalidate_picker();
}

static long
list_repeat_ms(void)
{
    if (!g_plist_live) {
        return -1;
    }
    return g_plist_next;
}

static void
list_arrow_tick(void)
{
    UiFilePicker *p;
    PickGeom g;
    int before, vis;

    if (!g_plist_live) {
        return;
    }
    if ((long)(GrMsecTime() - (unsigned long)g_plist_next) < 0) {
        return;
    }
    p = &g_picker;
    pick_geom(p, &g);
    vis = list_vis(&g);
    before = p->list_top;
    scroll_by(p, g_plist_arrow == 1 ? -1 : 1, vis);
    if (p->list_top == before) {
        g_plist_live = 0;
        return;
    }
    g_plist_next = (long)GrMsecTime() + UI_SCROLL_ARROW_REPEAT;
}

static void
picker_wait(GrEvent *ev, int poll)
{
    long wake, rep;

    wake = poll ? (long)GrMsecTime() + 40 : ui_clock_wake_ms();
    rep = list_repeat_ms();
    if (rep >= 0 && (long)(rep - wake) < 0) {
        wake = rep;
    }
    ui_idle_tick();
    ui_wait_event(ev, ui_idle_wake(wake));
}

static int
list_bar_top(const UiFilePicker *p)
{
    if (g_scroll_hold) {
        return g_scroll_hold_top;
    }
    return p->list_top;
}

static void
inval_list_bar(const PickGeom *g)
{
    int x, y, h;

    list_scroll_rect(g, &x, &y, &h);
    ui_invalidate(x, y, UI_SCROLL_W, h);
}

/* A deferred thumb writes the rows once. No movement does not repaint. */
static void
scroll_commit(void)
{
    UiFilePicker *p;
    PickGeom g;
    int vis, top;

    g_scroll_drag = 0;
    if (!g_scroll_hold) {
        return;
    }
    p = &g_picker;
    top = g_scroll_hold_top;
    g_scroll_hold = 0;
    pick_geom(p, &g);
    vis = list_vis(&g);
    if (p->list_top == top) {
        return;
    }
    p->list_top = top;
    clamp_top(p, vis);
    invalidate_picker();
}

/* 1 when the point is on the list scrollbar. A thumb press starts a drag. */
static int
scroll_press(const PickGeom *g, int mx, int my)
{
    UiFilePicker *p;
    int x, y, h, vis, n, track, thumb, pos, page;

    list_scroll_rect(g, &x, &y, &h);
    if (!ui_in_rect(mx, my, x, y, UI_SCROLL_W, h)) {
        return 0;
    }
    p = &g_picker;
    vis = list_vis(g);
    n = list_count();
    clamp_top(p, vis);
    scroll_commit();
    if (ui_in_rect(mx, my, x, y, UI_SCROLL_W, UI_ARROW)) {
        arm_list_arrow(1, vis);
        return 1;
    }
    if (ui_in_rect(mx, my, x, y + h - UI_ARROW, UI_SCROLL_W, UI_ARROW)) {
        arm_list_arrow(2, vis);
        return 1;
    }
    if (n <= vis) {
        return 1;
    }
    page = vis - 1;
    if (page < 1) {
        page = 1;
    }
    track = h - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, vis, n);
    pos = ui_thumb_pos(track, thumb, p->list_top, vis, n);
    if (thumb > 0 && my < y + UI_ARROW + pos) {
        scroll_by(p, -page, vis);
    } else if (thumb > 0 && my >= y + UI_ARROW + pos + thumb) {
        scroll_by(p, page, vis);
    } else if (thumb > 0) {
        g_scroll_drag = 1;
        g_scroll_grab = my - (y + UI_ARROW + pos);
        if (!ui_live_scroll()) {
            g_scroll_hold = 1;
            g_scroll_hold_top = p->list_top;
        }
    }
    return 1;
}

static void
scroll_drag(const PickGeom *g, int my)
{
    UiFilePicker *p;
    int x, y, h, vis, n, track, thumb, range, maxs, pos;

    if (!g_scroll_drag) {
        return;
    }
    p = &g_picker;
    list_scroll_rect(g, &x, &y, &h);
    (void)x;
    vis = list_vis(g);
    n = list_count();
    track = h - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, vis, n);
    range = track - thumb;
    maxs = n - vis;
    if (range > 0 && maxs > 0 && thumb > 0) {
        pos = my - (y + UI_ARROW) - g_scroll_grab;
        pos = plat_clamp_int(pos, 0, range);
        pos = (int)(((long)pos * (long)maxs) / (long)range);
        if (g_scroll_hold) {
            if (pos != g_scroll_hold_top) {
                g_scroll_hold_top = pos;
                inval_list_bar(g);
            }
            return;
        }
        p->list_top = pos;
        clamp_top(p, vis);
        invalidate_picker();
    }
}

static void
reload_pick(void)
{
    ui_cursor_begin_wait();
    if (g_pick_model) {
        fs_model_release(g_pick_model);
        g_pick_model = NULL;
    }
    if (g_picker.save_mode == 1) {
        fileui_field_name_set(g_picker.filename, &g_picker.name_field,
                              g_picker.filename, 0, g_picker.dir);
    }
    g_pick_model = fs_model_acquire(g_picker.dir);
    index_picker_rows();
    if (g_pick_model != NULL && fs_volume_is_removable(fs_volume_of(g_picker.dir))) {
        if (g_media_changed) {
            g_media_changed(fs_volume_of(g_picker.dir));
        }
    }
    g_picker.list_top = 0;
    g_picker.list_sel = 0;
    g_list_click_row = -1;
    invalidate_picker();
    ui_cursor_end_wait();
}

static void
pop_reset(void)
{
    g_pop_open = 0;
    g_pop_n = 0;
    g_pop_hilite = -1;
    g_pop_arm = 0;
    g_pop_skip_top = 0;
}

static void
pop_close(void)
{
    invalidate_picker();
    pop_reset();
}

static void
copy_path(char *dst, const char *src)
{
    int i;

    if (dst == NULL) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    for (i = 0; i < FS_PATH_N - 1 && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    dst[i] = '\0';
}

static int
path_is_root(const char *path)
{
    char parent[FS_PATH_N];

    if (path == NULL || path[0] == '\0' || path[1] != ':') {
        return 1;
    }
    if (fs_parent(path, parent, (int)sizeof(parent)) != 0) {
        return 1;
    }
    return plat_pathcasecmp(parent, path) == 0;
}

static int
parent_of(const char *cur, char *parent)
{
    if (fs_parent(cur, parent, FS_PATH_N) != 0) {
        return 0;
    }
    if (plat_pathcasecmp(parent, cur) == 0) {
        return 0;
    }
    return 1;
}

/* Same shape as the desktop caption: "C:" or "C: (label)". */
static void
vol_caption(const Volume *v, char *out, int n)
{
    int i;

    if (out == NULL || n < 3) {
        return;
    }
    if (v == NULL) {
        out[0] = '\0';
        return;
    }
    out[0] = (char)v->letter;
    out[1] = ':';
    if (v->label[0] == '\0' || n < 7) {
        out[2] = '\0';
        return;
    }
    out[2] = ' ';
    out[3] = '(';
    i = 0;
    while (v->label[i] != '\0' && 4 + i + 2 < n) {
        out[4 + i] = v->label[i];
        i++;
    }
    out[4 + i] = ')';
    out[5 + i] = '\0';
}

static const UiIcon *
vol_icon(const Volume *v)
{
    if (v != NULL && v->drive == PLAT_DRIVE_FLOPPY) {
        return icon_floppy();
    }
    if (v != NULL && v->drive == PLAT_DRIVE_CDROM) {
        return icon_cdrom();
    }
    return icon_disk();
}

static void
dir_caption(const char *dir, char *out, int n)
{
    const Volume *v;

    if (out == NULL || n < 2) {
        return;
    }
    out[0] = '\0';
    if (path_is_root(dir)) {
        v = fs_volume_letter(fs_volume_of(dir));
        if (v != NULL) {
            vol_caption(v, out, n);
            if (out[0] != '\0') {
                return;
            }
        }
        if (dir != NULL && dir[0] != '\0') {
            out[0] = dir[0];
            out[1] = ':';
            out[2] = '\0';
            return;
        }
    }
    fs_basename(dir, out, n);
}

static int
pop_max_rows(const PickGeom *g)
{
    int avail, n, bottom;

    /* Stop above the Open/Save button so a deep path does not cover it. */
    bottom = g->y + g->h - 16 - 2 * UI_BTN_H - 8;
    avail = (bottom - 4) - (g->y + 12);
    n = (avail - 2) / POP_ROW_H;
    if (n < 2) {
        n = 2;
    }
    if (n > POP_MAX) {
        n = POP_MAX;
    }
    return n;
}

static void
pop_add(const char *path, int volume)
{
    PopRow *r;
    const Volume *v;

    if (g_pop_n >= POP_MAX) {
        return;
    }
    r = &g_pop[g_pop_n];
    copy_path(r->path, path);
    r->volume = volume;
    if (volume) {
        v = fs_volume_letter(fs_volume_of(path));
        vol_caption(v, r->label, (int)sizeof(r->label));
        if (r->label[0] == '\0') {
            r->label[0] = (path != NULL && path[0] != '\0') ? path[0] : 'C';
            r->label[1] = ':';
            r->label[2] = '\0';
        }
    } else {
        fs_basename(path, r->label, (int)sizeof(r->label));
    }
    g_pop_n++;
}

static void
build_pop(const char *dir)
{
    PickGeom g;
    char cur[FS_PATH_N];
    char parent[FS_PATH_N];
    int limit, guard;

    g_pop_n = 0;
    g_pop_hilite = -1;
    if (dir == NULL || dir[0] == '\0') {
        return;
    }
    pick_geom(&g_picker, &g);
    limit = pop_max_rows(&g);
    copy_path(cur, dir);
    guard = 0;
    while (guard < POP_MAX + 4) {
        guard++;
        if (path_is_root(cur) || g_pop_n >= limit - 1) {
            while (!path_is_root(cur) && parent_of(cur, parent)) {
                copy_path(cur, parent);
            }
            pop_add(cur, 1);
            break;
        }
        pop_add(cur, 0);
        if (!parent_of(cur, parent)) {
            break;
        }
        copy_path(cur, parent);
    }
}

static void
pop_metrics(const PickGeom *g, int *x, int *y, int *w, int *h)
{
    int i, tw, need, maxw, maxr;

    *x = g->x + 16;
    *y = g->y + 12;
    *h = g_pop_n * POP_ROW_H + 2;
    if (*h < 2) {
        *h = 2;
    }
    need = UI_PICKER_DIRBTN_W;
    for (i = 0; i < g_pop_n; i++) {
        tw = 24 + ui_text_width(g_pop[i].label) + 8;
        if (tw > need) {
            need = tw;
        }
    }
    maxr = g->x + g->w - 16 - UI_PICKER_BTN_W - 8;
    maxw = maxr - *x;
    if (maxw < UI_PICKER_DIRBTN_W) {
        maxw = (g->x + g->w - 4) - *x;
    }
    if (need > maxw) {
        need = maxw;
    }
    if (need < 40) {
        need = 40;
    }
    *w = need;
}

int
fileui_picker_hits(int x, int y, int w, int h)
{
    UiState *ui;
    PickGeom g;
    int px, py, pw, ph;

    ui = ui_get();
    if (!ui->modal.open) {
        return 0;
    }
    pick_geom(&g_picker, &g);
    if (ui_damage_overlap(g.x, g.y, g.w + UI_SHADOW, g.h + UI_SHADOW, x, y, w, h)) {
        return 1;
    }
    if (g_pop_open && g_pop_n > 0) {
        pop_metrics(&g, &px, &py, &pw, &ph);
        if (ui_damage_overlap(px, py, pw + UI_SHADOW, ph + UI_SHADOW, x, y, w, h)) {
            return 1;
        }
    }
    return 0;
}

static int
pop_row_at(const PickGeom *g, int mx, int my)
{
    int x, y, w, h, row;

    if (!g_pop_open || g_pop_n < 1) {
        return -1;
    }
    pop_metrics(g, &x, &y, &w, &h);
    if (!ui_in_rect(mx, my, x, y, w, h)) {
        return -1;
    }
    row = (my - (y + 1)) / POP_ROW_H;
    if (row < 0 || row >= g_pop_n) {
        return -1;
    }
    return row;
}

static int g_blink_row;

static void
pop_blink_paint(int inverted, void *ctx)
{
    PickGeom g;
    int x, y, w, h;

    (void)ctx;
    g_pop_hilite = inverted ? g_blink_row : -1;
    pick_geom(&g_picker, &g);
    pop_metrics(&g, &x, &y, &w, &h);
    ui_invalidate(x, y, w + UI_SHADOW, h + UI_SHADOW);
}

static void
pop_choose(int row)
{

    if (row < 0 || row >= g_pop_n) {
        pop_close();
        return;
    }
    g_blink_row = row;
    g_pop_hilite = row;
    ui_choice_blink(pop_blink_paint, NULL);
    if (plat_pathcasecmp(g_pop[row].path, g_picker.dir) == 0) {
        pop_close();
        return;
    }
    copy_path(g_picker.dir, g_pop[row].path);
    pop_close();
    ui_frame();
    reload_pick();
    focus_browsing(&g_picker);
}

static void
draw_pop(const PickGeom *g)
{
    int x, y, w, h, i, iy;
    const Volume *v;
    const UiIcon *ic;
    GrColor fg, bg;

    if (!g_pop_open || g_pop_n < 1) {
        return;
    }
    pop_metrics(g, &x, &y, &w, &h);
    ui_drop_shadow(x, y, w, h);
    ui_fill_white(x, y, x + w - 1, y + h - 1);
    GrBox(x, y, x + w - 1, y + h - 1, GrBlack());
    for (i = 0; i < g_pop_n; i++) {
        iy = y + 1 + i * POP_ROW_H;
        if (i == g_pop_hilite) {
            ui_fill_black(x + 1, iy, x + w - 2, iy + POP_ROW_H - 1);
            fg = GrWhite();
            bg = GrBlack();
        } else {
            fg = GrBlack();
            bg = GrWhite();
        }
        if (g_pop[i].volume) {
            v = fs_volume_letter(fs_volume_of(g_pop[i].path));
            ic = vol_icon(v);
        } else {
            ic = icon_for_name(1, g_pop[i].label, g_pop[i].path);
        }
        ui_icon_blit16(x + 4, iy, ic, i == g_pop_hilite);
        ui_clip_push(x + 1, iy, x + w - 2, iy + POP_ROW_H - 1);
        ui_text(x + 24, iy + 1, g_pop[i].label, fg, bg);
        ui_clip_pop();
    }
}

static int
pop_on_key(long k)
{
    int previous = g_pop_hilite;

    if (!g_pop_open) {
        return 0;
    }
    g_pop_arm = 0;
    g_pop_skip_top = 0;
    if (k == GrKey_Escape || k == 27) {
        pop_close();
        return 1;
    }
    if (ui_choice_navigate(k, g_pop_n, &g_pop_hilite)) {
        if (previous != g_pop_hilite) {
            invalidate_picker();
        }
        return 1;
    }
    if (k == GrKey_Return || k == '\n' || k == '\r') {
        if (g_pop_hilite >= 0) {
            pop_choose(g_pop_hilite);
        }
        return 1;
    }
    return 1;
}

static void
field_drag(int mx)
{
    UiFilePicker *p;
    PickGeom g;

    p = &g_picker;
    pick_geom(p, &g);
    ui_field_drag(p->filename, &p->name_field, mx, ui_field_text_x(g.fx));
}

void
fileui_draw_picker(void)
{
    UiState *ui;
    UiFilePicker *p;
    PickGeom g;
    int i, row, vis, iy, row_r, bar_top, drive_x, drive_w;
    char name[40];
    char path[FS_PATH_N];
    const char *full;
    const UiIcon *ic;
    const FolderRecord *e;
    const Volume *volume;

    ui = ui_get();
    if (!ui->modal.open) {
        return;
    }
    p = &g_picker;
    pick_geom(p, &g);

    ui_draw_modal_frame(g.x, g.y, g.w, g.h);

    if (!g_pop_open) {
        dir_caption(p->dir, name, (int)sizeof(name));
        ui_draw_popup(g.x + 16, g.y + 12, UI_PICKER_DIRBTN_W, UI_PICKER_DIRBTN_H, name,
                      0, p->focus == PICK_DIR);
    }

    ui_fill_white(g.lx, g.ly, g.lx + g.lw - 1, g.ly + g.lh - 1);
    GrBox(g.lx, g.ly, g.lx + g.lw - 1, g.ly + g.lh - 1, GrBlack());

    vis = list_vis(&g);
    clamp_top(p, vis);
    row_r = g.lx + g.lw - UI_SCROLL_W - 1;
    /* A scrollbar-only update must not walk the file rows. */
    if (g_pick_model && ui_clip_hits(g.lx + 1, g.ly + 1, row_r, g.ly + g.lh - 2)) {
        for (i = 0; i < vis; i++) {
            row = p->list_top + i;
            if (row >= list_count()) {
                break;
            }
            e = pick_record(row);
            iy = g.ly + 1 + i * UI_PICKER_LIST_H;
            if (iy + UI_PICKER_LIST_H > g.ly + g.lh) {
                break;
            }
            /* The row inverts only while the list owns the keys. */
            full = NULL;
            if (fs_join(path, (int)sizeof(path), p->dir, e->label) == 0) {
                full = path;
            }
            ic = icon_for_name(e->attr & FS_ATTR_DIR, e->label, full);
            if (row == p->list_sel && p->focus == PICK_LIST) {
                ui_fill_black(g.lx + 1, iy, row_r, iy + UI_PICKER_LIST_H - 1);
                ui_icon_draw(g.lx + 4, iy, ic, ICON_SMALL, 1, e->attr & FS_ATTR_HIDDEN);
                ui_clip_push(g.lx + 1, iy, row_r, iy + UI_PICKER_LIST_H - 1);
                ui_text_font(&GrFont_PC8x8, g.lx + 24, iy + 4, e->label, GrWhite(),
                             GrBlack());
                ui_clip_pop();
            } else {
                ui_icon_draw(g.lx + 4, iy, ic, ICON_SMALL, 0, e->attr & FS_ATTR_HIDDEN);
                ui_clip_push(g.lx + 1, iy, row_r, iy + UI_PICKER_LIST_H - 1);
                ui_text_font(&GrFont_PC8x8, g.lx + 24, iy + 4, e->label, GrBlack(),
                             GrWhite());
                ui_clip_pop();
            }
        }
    }
    bar_top = list_bar_top(p);
    ui_draw_vscroll(g.lx + g.lw - UI_SCROLL_W, g.ly, g.lh, bar_top, vis, list_count(),
                    g_plist_arrow);

    /* Cached metadata only: painting must not probe removable media. */
    volume = fs_volume_letter(fs_volume_of(p->dir));
    if (volume != NULL) {
        vol_caption(volume, name, (int)sizeof(name));
    } else {
        name[0] = p->dir[0];
        name[1] = ':';
        name[2] = '\0';
    }
    drive_w = 16 + 4
              + GrFontStringWidth(&GrFont_PC8x8, name, (int)strlen(name), GR_BYTE_TEXT);
    /* Keep even an 11-character volume label inside the header. */
    drive_x = g.x + g.w - 16 - drive_w;
    ui_icon_blit16(drive_x, g.y + 14, vol_icon(volume), 0);
    ui_text_font(&GrFont_PC8x8, drive_x + 20, g.y + 18, name, GrBlack(), GrWhite());
    ui_draw_button(col_btn_x(&g), drive_btn_y(&g), UI_PICKER_BTN_W, UI_BTN_H, "Drive",
                   0, p->focus == PICK_DRIVE);
    ui_draw_button(col_btn_x(&g), desk_btn_y(&g), UI_PICKER_BTN_W, UI_BTN_H, "Desktop",
                   0, p->focus == PICK_DESKTOP);
    /* While the Save name is focused, Return still saves, so the ring stays. */
    ui_draw_button(
        g.x + g.w - 16 - UI_PICKER_BTN_W, g.y + g.h - 16 - 2 * UI_BTN_H - 8,
        UI_PICKER_BTN_W, UI_BTN_H,
        (p->save_mode == 1)   ? "Save"
        : (p->save_mode == 2) ? "Select"
        : p->action           ? p->action
                              : "Open",
        0, p->focus == PICK_ACTION || (p->save_mode == 1 && p->focus == PICK_NAME));
    ui_draw_button(g.x + g.w - 16 - UI_PICKER_BTN_W, g.y + g.h - 16 - UI_BTN_H,
                   UI_PICKER_BTN_W, UI_BTN_H, "Cancel", 0, p->focus == PICK_CANCEL);
    if (p->save_mode == 1) {
        ui_text_font(&GrFont_PC8x14, g.lx, g.fy - SAVE_LABEL_GAP - SAVE_LABEL_H,
                     "Save this document as:", GrBlack(), GrWhite());
        ui_field_draw(g.fx, g.fy, g.fw, g.fh, p->filename, &p->name_field);
    }
    draw_pop(&g);
}

int
fileui_picker_ibeam(int x, int y)
{
    UiState *ui;
    PickGeom g;
    int px, py, pw, ph;

    ui = ui_get();
    if (!ui->modal.open || g_picker.save_mode != 1) {
        return 0;
    }
    pick_geom(&g_picker, &g);
    if (g_pop_open) {
        pop_metrics(&g, &px, &py, &pw, &ph);
        if (ui_in_rect(x, y, px, py, pw, ph)) return 0;
    }
    if (g_field_drag) return 1;
    return ui_in_rect(x, y, g.fx, g.fy, g.fw, g.fh);
}

static int
hit_btn_col(int mx, int my, int which)
{
    PickGeom g;
    int bx;

    pick_geom(&g_picker, &g);
    bx = col_btn_x(&g);
    if (which == 1) { /* drive */
        return ui_in_rect(mx, my, bx, drive_btn_y(&g), UI_PICKER_BTN_W, UI_BTN_H);
    }
    if (which == 5) { /* desktop */
        return ui_in_rect(mx, my, bx, desk_btn_y(&g), UI_PICKER_BTN_W, UI_BTN_H);
    }
    if (which == 2) { /* open / save */
        return ui_in_rect(mx, my, bx, g.y + g.h - 16 - 2 * UI_BTN_H - 8,
                          UI_PICKER_BTN_W, UI_BTN_H);
    }
    if (which == 3) { /* cancel */
        return ui_in_rect(mx, my, bx, g.y + g.h - 16 - UI_BTN_H, UI_PICKER_BTN_W,
                          UI_BTN_H);
    }
    if (which == 4) { /* directory button */
        return ui_in_rect(mx, my, g.x + 16, g.y + 12, UI_PICKER_DIRBTN_W,
                          UI_PICKER_DIRBTN_H);
    }
    return 0;
}

static void
accept_current(void)
{
    strncpy(g_pick_out, g_picker.dir, FS_PATH_N - 1);
    g_pick_out[FS_PATH_N - 1] = '\0';
    g_pick_result = 1;
}

static void
accept_save(void)
{

    if (!fs_valid_name(g_picker.dir, g_picker.filename)) {
        ui_error(fs_err_text(FS_ERR_BADNAME));
        return;
    }
    if (fs_join(g_pick_out, (int)sizeof(g_pick_out), g_picker.dir, g_picker.filename)
        == 0) {
        g_pick_result = 1;
    } else {
        plat_beep();
    }
}

static void
enter_sel(void)
{
    char next[FS_PATH_N];
    FolderRecord *e;
    if (g_pick_model == NULL || g_picker.list_sel < 0
        || g_picker.list_sel >= list_count()) {
        if (g_picker.save_mode == 2) {
            accept_current();
        } else {
            plat_beep();
        }
        return;
    }
    e = pick_record(g_picker.list_sel);
    if (e->attr & FS_ATTR_DIR) {
        if (fs_join(next, (int)sizeof(next), g_picker.dir, e->label) == 0) {
            strncpy(g_picker.dir, next, FS_PATH_N - 1);
            reload_pick();
            focus_browsing(&g_picker);
        }
        return;
    }
    if (g_picker.save_mode == 2) {
        plat_beep();
        return;
    }
    if (g_picker.save_mode == 1) {
        fileui_field_name_set(g_picker.filename, &g_picker.name_field, e->label, 1,
                              g_picker.dir);
        g_picker.focus = PICK_NAME;
        invalidate_picker();
        return;
    }
    if (fs_join(g_pick_out, (int)sizeof(g_pick_out), g_picker.dir, e->label) == 0) {
        g_pick_result = 1;
    }
}

static void
field_press(int mx, int my, long time, int shift)
{
    UiFilePicker *p;
    PickGeom g;

    p = &g_picker;
    pick_geom(p, &g);
    ui_field_press(p->filename, &p->name_field, mx, my, ui_field_text_x(g.fx), time,
                   shift);
    g_field_drag = 1;
}

static void
cycle_drive(void)
{
    int n, i, cur, next;
    const Volume *v;

    n = fs_volume_count();
    if (n <= 0) {
        return;
    }
    cur = fs_volume_of(g_picker.dir);
    next = 0;
    for (i = 0; i < n; i++) {
        v = fs_volume_at(i);
        if (v && v->letter == cur) {
            next = (i + 1) % n;
            break;
        }
    }
    v = fs_volume_at(next);
    if (v) {
        strncpy(g_picker.dir, v->root, FS_PATH_N - 1);
        g_picker.dir[FS_PATH_N - 1] = '\0';
        reload_pick();
    }
}

/* Open the Desktop folder beside the program. Create it when it is missing. */
static void
go_desktop(void)
{
    char desk[FS_PATH_N];

    if (fs_ensure_desktop() != 0 || fs_desktop_path(desk, (int)sizeof(desk)) != 0) {
        plat_beep();
        return;
    }
    copy_path(g_picker.dir, desk);
    reload_pick();
    focus_browsing(&g_picker);
}

static void
open_dir_menu(int opening_press)
{
    build_pop(g_picker.dir);
    if (g_pop_n < 1) {
        plat_beep();
        return;
    }
    g_pop_open = 1;
    g_pop_hilite = -1;
    g_pop_arm = g_pop_skip_top = opening_press;
    invalidate_picker();
}

/* 1 when this click is the second half of a double-click on row. */
static int
list_double_click(int row, int mx, int my, long time)
{
    int dbl;

    dbl = 0;
    if (g_list_click_row == row && time >= g_list_click_time
        && time - g_list_click_time < (long)ui_dblclick_ms() && mx - g_list_click_x < 4
        && mx - g_list_click_x > -4 && my - g_list_click_y < 4
        && my - g_list_click_y > -4) {
        dbl = 1;
    }
    g_list_click_row = row;
    g_list_click_time = time;
    g_list_click_x = mx;
    g_list_click_y = my;
    if (dbl) {
        g_list_click_row = -1;
    }
    return dbl;
}

static void
picker_press(int mx, int my, long time, int shift)
{
    PickGeom g;
    int row, vis;
    pick_geom(&g_picker, &g);
    g_field_drag = 0;
    scroll_commit();
    if (g_pop_open) {
        row = pop_row_at(&g, mx, my);
        if (row >= 0) {
            g_pop_hilite = row;
            g_pop_arm = 1;
            g_pop_skip_top = 0;
            invalidate_picker();
            return;
        }
        /* Outside the menu, including Save and the file list. Consume it. */
        pop_close();
        return;
    }
    if (hit_btn_col(mx, my, 1)) {
        pick_set_focus(&g_picker, PICK_DRIVE);
        cycle_drive();
        return;
    }
    if (hit_btn_col(mx, my, 5)) {
        pick_set_focus(&g_picker, PICK_DESKTOP);
        go_desktop();
        return;
    }
    if (hit_btn_col(mx, my, 2)) {
        pick_set_focus(&g_picker, PICK_ACTION);
        if (g_picker.save_mode == 1) {
            accept_save();
            return;
        }
        if (g_picker.save_mode == 2) {
            accept_current();
            return;
        }
        enter_sel();
        return;
    }
    if (hit_btn_col(mx, my, 3)) {
        pick_set_focus(&g_picker, PICK_CANCEL);
        g_pick_result = -1;
        return;
    }
    if (hit_btn_col(mx, my, 4)) {
        pick_set_focus(&g_picker, PICK_DIR);
        open_dir_menu(1);
        return;
    }
    if (g_picker.save_mode == 1 && ui_in_rect(mx, my, g.fx, g.fy, g.fw, g.fh)) {
        g_picker.focus = PICK_NAME;
        field_press(mx, my, time, shift);
        return;
    }
    if (scroll_press(&g, mx, my)) {
        return;
    }
    if (ui_in_rect(mx, my, g.lx, g.ly, g.lw - UI_SCROLL_W, g.lh) && g_pick_model) {
        vis = list_vis(&g);
        row = g_picker.list_top + (my - g.ly) / UI_PICKER_LIST_H;
        if (row >= 0 && row < list_count() && row < g_picker.list_top + vis) {
            g_picker.focus = PICK_LIST;
            g_picker.name_field.focused = 0;
            g_picker.list_sel = row;
            /* One click selects. A double-click opens the folder or file. */
            if (list_double_click(row, mx, my, time)) {
                enter_sel();
            } else {
                save_name_from_list(&g_picker);
                invalidate_picker();
            }
        }
    }
}

static void
picker_pointer(GrEvent *ev)
{
    int mx, my;

    mx = (int)ev->p2;
    my = (int)ev->p3;
    ui_pointer_position(mx, my);
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        picker_press(mx, my, ev->time, (ev->kbstat & GRKBS_SHIFT) ? 1 : 0);
    } else if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        g_field_drag = 0;
        scroll_commit();
        list_arrow_up();
        if (g_pop_open && g_pop_arm) {
            PickGeom g;
            int row;
            pick_geom(&g_picker, &g);
            row = pop_row_at(&g, mx, my);
            g_pop_arm = 0;
            row = ui_choice_release(row, g_pop_skip_top, hit_btn_col(mx, my, 4));
            g_pop_skip_top = 0;
            if (row >= 0) {
                pop_choose(row);
            } else if (row != UI_CHOICE_KEEP) {
                pop_close();
            }
        }
    } else if (ev->type == GREV_MMOVE && g_pop_open) {
        PickGeom g;
        int row;
        pick_geom(&g_picker, &g);
        row = pop_row_at(&g, mx, my);
        if (g_pop_skip_top && row == 0) {
            row = -1;
        }
        if (row != g_pop_hilite) {
            g_pop_hilite = row;
            invalidate_picker();
        }
    } else if (ev->type == GREV_MMOVE && g_scroll_drag) {
        PickGeom g;
        pick_geom(&g_picker, &g);
        scroll_drag(&g, my);
    } else if (ev->type == GREV_MMOVE && g_field_drag) {
        field_drag(mx);
    }
    ui_cursor_update(mx, my);
}

static int
list_nav_key(long k)
{
    return k == GrKey_Up || k == GrKey_Down || k == GrKey_PageUp || k == GrKey_PageDown
           || k == GrKey_Home || k == GrKey_End;
}

/* Up/Down step one row. Page Up/Down move by the fully visible rows and
 * shift list_top by the same count so the highlight stays put. Home/End
 * jump to the ends. The list is single-selection, so Shift does not extend.
 * At the first or last row the key still reveals that row. */
static void
nav_list(UiFilePicker *p, long k)
{
    PickGeom g;
    int n, vis, idx, prev, page;

    if (g_pick_model == NULL) {
        return;
    }
    n = list_count();
    if (n <= 0) {
        return;
    }
    pick_geom(p, &g);
    vis = list_vis(&g);
    idx = p->list_sel;
    if (idx < 0 || idx >= n) {
        idx = (k == GrKey_End) ? n - 1 : 0;
        p->list_sel = idx;
        reveal_sel(p, vis);
        invalidate_picker();
        return;
    }
    prev = idx;
    if (k == GrKey_Home) {
        if (idx == 0) {
            reveal_sel(p, vis);
            invalidate_picker();
            return;
        }
        idx = 0;
    } else if (k == GrKey_End) {
        if (idx + 1 >= n) {
            reveal_sel(p, vis);
            invalidate_picker();
            return;
        }
        idx = n - 1;
    } else if (k == GrKey_PageUp || k == GrKey_PageDown) {
        page = vis;
        if (page < 1) {
            page = 1;
        }
        if (k == GrKey_PageUp) {
            if (idx == 0) {
                reveal_sel(p, vis);
                invalidate_picker();
                return;
            }
            idx -= page;
            if (idx < 0) {
                idx = 0;
            }
        } else if (idx + 1 >= n) {
            reveal_sel(p, vis);
            invalidate_picker();
            return;
        } else {
            idx += page;
            if (idx >= n) {
                idx = n - 1;
            }
        }
    } else if (k == GrKey_Up && idx > 0) {
        idx--;
    } else if (k == GrKey_Down && idx + 1 < n) {
        idx++;
    } else if (k == GrKey_Up || k == GrKey_Down) {
        reveal_sel(p, vis);
        invalidate_picker();
        return;
    } else {
        return;
    }
    p->list_sel = idx;
    if (k == GrKey_PageUp || k == GrKey_PageDown) {
        p->list_top += idx - prev;
    }
    reveal_sel(p, vis);
    invalidate_picker();
}

/* Copy a selected file's name into the save field and leave that field
 * unfocused, so only the list row is highlighted. */
static void
save_name_from_list(UiFilePicker *p)
{
    FolderRecord *e;
    int n;

    if (p->save_mode != 1 || p->name_field.focused) {
        return;
    }
    if (g_pick_model == NULL || p->list_sel < 0 || p->list_sel >= list_count()) {
        return;
    }
    e = pick_record(p->list_sel);
    if (e->attr & FS_ATTR_DIR) {
        return;
    }
    if (strcmp(p->filename, e->label) != 0) {
        ui_field_clear_history(&p->name_field);
    }
    n = 0;
    while (n < UI_FIELD_N - 1 && e->label[n] != '\0') {
        p->filename[n] = e->label[n];
        n++;
    }
    p->filename[n] = '\0';
    p->name_field.caret = n;
    p->name_field.sel_a = n;
    p->name_field.sel_b = n;
    p->name_field.focused = 0;
    /* Name policy is refreshed when the directory changes. */
}

static int
field_edit_key(long k)
{
    if (k == GrKey_Left || k == GrKey_Right) {
        return 1;
    }
    if (k == GrKey_BackSpace || k == 8) {
        return 1;
    }
    if (k == GrKey_Delete || k == 0x7F || k == GrKey_Control_Backspace) {
        return 1;
    }
    if (k == GrKey_Control_A || k == GrKey_Control_C || k == GrKey_Control_X
        || k == GrKey_Control_V) {
        return 1;
    }
    if (k >= 0x20 && k <= 0x7E) {
        return 1;
    }
    return 0;
}

/* List had focus. A typed key replaces the name; Left/Right edit it. */
static void
field_from_list(UiFilePicker *p, long k, int extend)
{
    int n;

    n = (int)strlen(p->filename);
    p->focus = PICK_NAME;
    p->name_field.focused = 1;
    /* Name policy is refreshed when the directory changes. */
    if (k == GrKey_Left || k == GrKey_Right) {
        p->name_field.caret = n;
        p->name_field.sel_a = n;
        p->name_field.sel_b = n;
    } else {
        p->name_field.sel_a = 0;
        p->name_field.sel_b = n;
        p->name_field.caret = n;
    }
    if (ui_field_key(p->filename, &p->name_field, k, extend)) {
        invalidate_picker();
    }
}

static void
nav_focused_list(UiFilePicker *p, long k)
{
    int prev;

    if (p->save_mode == 1 && list_count() <= 0) {
        return;
    }
    prev = p->list_sel;
    if (p->save_mode == 1) {
        p->name_field.focused = 0;
    }
    nav_list(p, k);
    if (p->save_mode == 1 && p->list_sel != prev) {
        save_name_from_list(p);
        invalidate_picker();
    }
}

/* -1 none, 0 file, 1 directory. */
static int
sel_kind(void)
{
    UiFilePicker *p;
    FolderRecord *e;

    p = &g_picker;
    if (g_pick_model == NULL || p->list_sel < 0 || p->list_sel >= list_count()) {
        return -1;
    }
    e = pick_record(p->list_sel);
    if (e->attr & FS_ATTR_DIR) {
        return 1;
    }
    return 0;
}

static int
key_return(long k)
{
    return k == GrKey_Return || k == '\n' || k == '\r';
}

static void
pick_activate(UiFilePicker *p)
{
    if (p->focus == PICK_DIR) {
        open_dir_menu(0);
        return;
    }
    if (p->focus == PICK_DRIVE) {
        cycle_drive();
        return;
    }
    if (p->focus == PICK_DESKTOP) {
        go_desktop();
        return;
    }
    if (p->focus == PICK_ACTION) {
        if (p->save_mode == 1) {
            accept_save();
        } else if (p->save_mode == 2) {
            /* Choose-folder confirms the folder on screen. */
            accept_current();
        } else {
            enter_sel();
        }
        return;
    }
    if (p->focus == PICK_CANCEL) {
        g_pick_result = -1;
    }
}

static void
picker_on_key(GrEvent *ev)
{
    UiFilePicker *p;
    long k;
    int extend, step;

    if (ev->p2 != GRKEY_KEYCODE && ev->p2 > 1) {
        return;
    }
    extend = (ev->kbstat & GRKBS_SHIFT) ? 1 : 0;
    k = ui_field_map_nav(ev->p1, &extend);
    if (pop_on_key(k)) {
        return;
    }
    if (k == GrKey_Escape || k == 27) {
        g_pick_result = -1;
        return;
    }
    p = &g_picker;
    step = ui_tab_direction(ev);
    if (step != 0) {
        pick_move_focus(p, step);
        return;
    }
    if (p->focus == PICK_NAME) {
        if (key_return(k)) {
            accept_save();
            return;
        }
        /* Up, Down, and Page stay in the name. They do not move the list. */
        if (ui_field_event(p->filename, &p->name_field, ev)) {
            invalidate_picker();
        }
        return;
    }
    if (p->focus == PICK_LIST) {
        if (list_nav_key(k)) {
            nav_focused_list(p, k);
            return;
        }
        if (p->save_mode == 1 && field_edit_key(k)) {
            field_from_list(p, k, extend);
            return;
        }
        if (key_return(k)) {
            /* Open the folder and stay in the dialog. An empty
             * choose-folder or Save list must not accept and close.
             * A file in Open still opens. */
            if (sel_kind() < 0 && p->save_mode != 0) {
                plat_beep();
            } else {
                enter_sel();
            }
            return;
        }
        if (p->save_mode != 1 && k == GrKey_Right) {
            pick_move_focus(p, 1);
            return;
        }
        if (p->save_mode != 1 && k == GrKey_Left) {
            pick_move_focus(p, -1);
            return;
        }
        return;
    }
    if (key_return(k) || k == ' ') {
        pick_activate(p);
        return;
    }
    if (k == GrKey_Right || k == GrKey_Down) {
        pick_move_focus(p, 1);
        return;
    }
    if (k == GrKey_Left || k == GrKey_Up) {
        pick_move_focus(p, -1);
    }
}

static void
close_pick(void)
{
    UiState *ui;

    ui = ui_get();
    g_field_drag = 0;
    g_scroll_drag = 0;
    g_scroll_hold = 0;
    g_plist_arrow = 0;
    g_plist_live = 0;
    invalidate_picker();
    pop_reset();
    ui->modal.open = 0;
    if (g_pick_model) {
        fs_model_release(g_pick_model);
        g_pick_model = NULL;
    }
    ui_frame();
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
}

/* A directory, a zip archive, or a folder inside a zip can be listed.
 * Anything else is a file. */
static int
seed_is_folder(const char *path)
{
    int zip_dir;

    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    if (fs_is_dir(path) || fs_zip_is_file(path)) {
        return 1;
    }
    if (!fs_zip_is_inside(path)) {
        return 0;
    }
    zip_dir = 0;
    if (fs_zip_stat(path, &zip_dir, NULL, NULL) != 0) {
        return 0;
    }
    return zip_dir ? 1 : 0;
}

static void
seed_copy(UiFilePicker *p, const char *path)
{
    char parent[FS_PATH_N];

    if (path == NULL || path[0] == '\0') {
        return;
    }
    /* The window location of a sound, picture, or document is the file.
     * The picker lists the folder that contains it. */
    if (!seed_is_folder(path) && fs_parent(path, parent, (int)sizeof(parent)) == 0
        && strcmp(parent, path) != 0) {
        path = parent;
    }
    strncpy(p->dir, path, FS_PATH_N - 1);
    p->dir[FS_PATH_N - 1] = '\0';
}

static void
seed_dir(UiFilePicker *p)
{
    UiState *ui;
    const char *path;

    ui = ui_get();
    strcpy(p->dir, "C:/");
    path = NULL;
    if (g_pick_seed[0] != '\0') {
        path = g_pick_seed;
        seed_copy(p, path);
        g_pick_seed[0] = '\0';
        return;
    }
    if (ui->active_win >= 0 && ui->active_win < UI_MAX_WINDOWS
        && ui->windows[ui->active_win].in_use && ui->windows[ui->active_win].location) {
        path = ui->windows[ui->active_win].location(&ui->windows[ui->active_win]);
        seed_copy(p, path);
    }
}

int
fileui_pick_folder(char *out, int n)
{
    UiState *ui;
    GrEvent ev;
    ui = ui_get();
    memset(&g_picker, 0, sizeof(g_picker));
    seed_dir(&g_picker);
    g_picker.save_mode = 2;
    fileui_picker_prepare(g_picker.save_mode);
    ui->modal.open = 1;
    g_pick_result = 0;
    g_pick_out[0] = '\0';
    g_field_drag = 0;
    pop_reset();
    reload_pick();
    focus_browsing(&g_picker);
    ui_frame();
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    while (g_pick_result == 0) {
        perf_loop_begin();
        picker_wait(&ev, 0);
        if (ui_filter_event(&ev)) {
            /* Help consumed this event; the picker remains open. */
        } else if (ev.type == GREV_NULL) {
            list_arrow_tick();
        } else if (ev.type == GREV_KEY) {
            if (ui_perf_key(&ev) || ui_mem_key(&ev)) {
                /* F11 and F10 toggle the meters and stay here. */
            } else if (ui_keyboard_accept(&ev)) {
                ui_keyboard_activity();
                picker_on_key(&ev);
                ui_cursor_update(ui->mouse_x, ui->mouse_y);
            }
        } else if (ev.type == GREV_MOUSE || ev.type == GREV_MMOVE) {
            if (!ui_wheel_dispatch(&ev)) {
                picker_pointer(&ev);
            }
        } else if (ev.type == GREV_WMEND) {
            g_pick_result = -1;
        }
        ui_frame();
        perf_loop_end();
        ui_clock_refresh();
    }
    close_pick();
    if (g_pick_result == 1 && out && n > 0) {
        strncpy(out, g_pick_out, (size_t)n - 1);
        out[n - 1] = '\0';
        return 1;
    }
    return 0;
}

int
fileui_pick_folder_at(const char *start, char *out, int n)
{
    g_pick_seed[0] = '\0';
    if (start != NULL && start[0] != '\0') {
        strncpy(g_pick_seed, start, FS_PATH_N - 1);
        g_pick_seed[FS_PATH_N - 1] = '\0';
    }
    return fileui_pick_folder(out, n);
}

static int
pick_run(char *out, int n, int mode, const char *defname, int (*keep_open)(void *),
         void *ctx)
{
    UiState *ui;
    GrEvent ev;
    ui = ui_get();
    memset(&g_picker, 0, sizeof(g_picker));
    seed_dir(&g_picker);
    g_picker.save_mode = mode;
    if (mode == 0) {
        g_picker.action = defname;
    }
    if (mode == 1) {
        /* Caret at the end, black text on the white field, as in Save dialog.png. */
        if (defname && defname[0]) {
            fileui_field_name_set(g_picker.filename, &g_picker.name_field, defname, 0,
                                  g_picker.dir);
        } else {
            fileui_field_name_set(g_picker.filename, &g_picker.name_field,
                                  "UNTITLED.TXT", 0, g_picker.dir);
        }
    }
    fileui_picker_prepare(g_picker.save_mode);
    ui->modal.open = 1;
    g_pick_result = 0;
    g_pick_out[0] = '\0';
    g_field_drag = 0;
    pop_reset();
    reload_pick();
    if (mode == 1) {
        pick_set_focus(&g_picker, PICK_NAME);
    } else {
        focus_browsing(&g_picker);
    }
    ui_frame();
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    while (g_pick_result == 0) {
        perf_loop_begin();
        if (keep_open && !keep_open(ctx)) {
            g_pick_result = -1;
            perf_loop_end();
            break;
        }
        picker_wait(&ev, keep_open != NULL);
        if (ui_filter_event(&ev)) {
            /* Help consumed this event; the picker remains open. */
        } else if (ev.type == GREV_NULL) {
            list_arrow_tick();
        } else if (ev.type == GREV_KEY) {
            if (ui_perf_key(&ev) || ui_mem_key(&ev)) {
                /* F11 and F10 toggle the meters and stay here. */
            } else if (ui_keyboard_accept(&ev)) {
                ui_keyboard_activity();
                picker_on_key(&ev);
                ui_cursor_update(ui->mouse_x, ui->mouse_y);
            }
        } else if (ev.type == GREV_MOUSE || ev.type == GREV_MMOVE) {
            if (!ui_wheel_dispatch(&ev)) {
                picker_pointer(&ev);
            }
        } else if (ev.type == GREV_WMEND) {
            g_pick_result = -1;
        }
        ui_frame();
        perf_loop_end();
        ui_clock_refresh();
    }
    close_pick();
    if (g_pick_result == 1 && out && n > 0) {
        strncpy(out, g_pick_out, (size_t)n - 1);
        out[n - 1] = '\0';
        return 1;
    }
    return 0;
}

int
fileui_pick_file(char *out, int n)
{
    return pick_run(out, n, 0, NULL, NULL, NULL);
}

int
fileui_pick_file_checked(char *out, int n, const char *action, int (*keep_open)(void *),
                         void *ctx)
{
    return pick_run(out, n, 0, action, keep_open, ctx);
}

int
fileui_pick_save(char *out, int n, const char *defname)
{
    return pick_run(out, n, 1, defname, NULL, NULL);
}

int
fileui_pick_save_at(const char *start, char *out, int n, const char *defname)
{
    g_pick_seed[0] = '\0';
    if (start != NULL && start[0] != '\0') {
        strncpy(g_pick_seed, start, FS_PATH_N - 1);
        g_pick_seed[FS_PATH_N - 1] = '\0';
    }
    return pick_run(out, n, 1, defname, NULL, NULL);
}

static UiCursorKind
picker_cursor(int x, int y)
{
    return fileui_picker_ibeam(x, y) ? UI_CUR_IBEAM : UI_CUR_NORMAL;
}

void
fileui_picker_prepare(int mode)
{
    UiState *ui;

    ui = ui_get();
    g_picker.save_mode = mode;
    ui->modal.draw = fileui_draw_picker;
    ui->modal.invalidate = invalidate_picker;
    ui->modal.hits = fileui_picker_hits;
    ui->modal.cursor = picker_cursor;
    ui->modal.wheel = fileui_picker_wheel;
}

void
fileui_picker_media_handler(void (*handler)(int volume))
{
    g_media_changed = handler;
}

int
fileui_picker_mode(void)
{
    return g_picker.save_mode;
}
