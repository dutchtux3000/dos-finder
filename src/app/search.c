#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mgrxkeys.h>
#include "ui/finderui.h"
#include "app/app.h"
#include "cd/cdplay.h"
#include "platform/plat.h"
#include "sound/sound.h"

#define SRCH_W 600
#define SRCH_H 420
#define SRCH_MIN_W 360
#define SRCH_MIN_H 220
#define SRCH_PAD 8
#define SRCH_LABEL_W 128
#define SRCH_FIELD_H 18
#define SRCH_ROW 24
#define SRCH_BTN_GAP 4
#define SRCH_LIST_GAP 16
#define SRCH_LOC_W 168

/* Text buffers are 0..2. Tab walks g_tab_order, which puts the
 * folder button between Location and the text field. */
#define FOCUS_NAME   0
#define FOCUS_LOC    1
#define FOCUS_TEXT   2
#define FOCUS_BROWSE 3
#define FOCUS_BTN    4
#define FOCUS_LOCATE 5
#define FOCUS_LIST   6
#define FOCUS_N      7

#define PRESS_NONE   0
#define PRESS_BTN    1
#define PRESS_UP     2
#define PRESS_DOWN   3
#define PRESS_PAGE   4
#define PRESS_THUMB  5
#define PRESS_BROWSE 6
#define PRESS_LOCATE 7

struct SearchGeom {
    int cx, cy, cw, ch;
    int icon_x, icon_y;
    int label_x, field_x, field_w, field_loc_w;
    int row_y[3];
    int btn_x, btn_y;
    int browse_x, browse_y;
    int locate_x;
    int list_x, list_y, list_w, list_h;
    int sb_x, sb_y, sb_h;
    int rows_w;
    int size_x, kind_x, date_x, loc_x, loc_w;
};

static const int g_tab_order[FOCUS_N] = {
    FOCUS_NAME,
    FOCUS_LOC,
    FOCUS_BROWSE,
    FOCUS_TEXT,
    FOCUS_LOCATE,
    FOCUS_BTN,
    FOCUS_LIST
};

static char g_text[3][UI_FIELD_N];
static UiTextField g_field[3];
static FsSearchHit *g_hits;
static int g_nhits;
/* The Search window while a walk is publishing hits into the list. */
static UiWindow *g_live;
/* 1 when this walk paused a file that was playing. */
static int g_sound_held;
static int g_sel = -1;
static int g_top;
static int g_sort;
static int g_sort_dir;
static int g_focus;
static int g_press;
static int g_over;
static int g_grab;
static long g_click_time;
static int g_click_x, g_click_y, g_click_row = -1;

static void
copy_cap(char *dst, int n, const char *src)
{
    int i;

    if (dst == NULL || n < 1) {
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
search_geom(const UiWindow *w, struct SearchGeom *g)
{
    int fixed, name_w;

    ui_window_content_rect(w, &g->cx, &g->cy, &g->cw, &g->ch);
    /* 32 px mark to the left of the labels. Art is gfx/icons/search.png. */
    g->icon_x = g->cx + SRCH_PAD;
    g->label_x = g->icon_x + ICON_SIZE + SRCH_PAD;
    g->field_x = g->label_x + SRCH_LABEL_W;
    g->field_w = g->cx + g->cw - SRCH_PAD - g->field_x;
    if (g->field_w < 40) {
        g->field_w = 40;
    }
    g->row_y[0] = g->cy + SRCH_PAD;
    g->row_y[1] = g->row_y[0] + SRCH_ROW;
    g->row_y[2] = g->row_y[1] + SRCH_ROW;
    g->icon_y = g->row_y[0];
    g->btn_y = g->row_y[2] + SRCH_ROW + SRCH_BTN_GAP;
    g->btn_x = g->cx + g->cw - SRCH_PAD - UI_BTN_W;
    g->locate_x = g->btn_x - SRCH_PAD - UI_BTN_W;
    /* Right edge matches the fields above and below. The gap on the
     * left of the button stays SRCH_PAD. */
    g->browse_x = g->field_x + g->field_w - UI_BTN_H;
    g->browse_y = g->row_y[1] + (SRCH_FIELD_H - UI_BTN_H) / 2;
    g->field_loc_w = g->browse_x - SRCH_PAD - g->field_x;
    if (g->field_loc_w < 40) {
        g->field_loc_w = 40;
        g->browse_x = g->field_x + g->field_loc_w + SRCH_PAD;
    }
    g->list_x = g->cx;
    /* 16 px of clear space, then the double rule above the header. */
    g->list_y = g->btn_y + UI_BTN_H + SRCH_LIST_GAP + 2;
    g->list_w = g->cw;
    if (g->list_w < UI_SCROLL_W + 40) {
        g->list_w = UI_SCROLL_W + 40;
    }
    g->list_h = g->cy + g->ch - g->list_y;
    if (g->list_h < UI_LIST_HEADER_H + UI_LIST_ROW_H) {
        g->list_h = UI_LIST_HEADER_H + UI_LIST_ROW_H;
    }
    g->sb_x = g->list_x + g->list_w - UI_SCROLL_W;
    g->sb_y = g->list_y;
    /* The grow box covers this corner, so the down arrow stops above it. */
    g->sb_h = g->list_h - (UI_GROWBOX - UI_FRAME);
    if (g->sb_h < 1) {
        g->sb_h = 1;
    }
    g->rows_w = g->list_w - UI_SCROLL_W;
    fixed = UI_LIST_COL_SIZE + UI_LIST_COL_KIND + UI_LIST_COL_DATE + SRCH_LOC_W;
    name_w = g->rows_w - fixed;
    if (name_w < 40) {
        name_w = 40;
    }
    g->size_x = g->list_x + name_w;
    g->kind_x = g->size_x + UI_LIST_COL_SIZE;
    g->date_x = g->kind_x + UI_LIST_COL_KIND;
    g->loc_x = g->date_x + UI_LIST_COL_DATE;
    g->loc_w = g->list_x + g->rows_w - g->loc_x;
    if (g->loc_w < 8) {
        g->loc_w = 8;
    }
}

static int
list_vis(const struct SearchGeom *g)
{
    int h, n;

    h = g->list_h - UI_LIST_HEADER_H;
    if (h < UI_LIST_ROW_H) {
        return 1;
    }
    n = h / UI_LIST_ROW_H;
    if (n < 1) {
        return 1;
    }
    return n;
}

static void
clamp_top(int vis)
{
    int maxs;

    if (g_top < 0) {
        g_top = 0;
    }
    maxs = g_nhits - vis;
    if (maxs < 0) {
        maxs = 0;
    }
    if (g_top > maxs) {
        g_top = maxs;
    }
}

static void
reveal_sel(int vis)
{
    if (g_sel < 0) {
        return;
    }
    if (g_sel < g_top) {
        g_top = g_sel;
    }
    if (g_sel >= g_top + vis) {
        g_top = g_sel - vis + 1;
    }
    clamp_top(vis);
}

static void
scroll_by(int delta, int vis)
{
    g_top += delta;
    clamp_top(vis);
}

static void
move_sel(long key, int vis)
{
    int page;

    if (g_nhits <= 0) {
        return;
    }
    page = vis;
    if (page < 1) {
        page = 1;
    }
    if (g_sel < 0 || g_sel >= g_nhits) {
        if (key == GrKey_End) {
            g_sel = g_nhits - 1;
        } else {
            g_sel = 0;
        }
        reveal_sel(vis);
        app_sync_menus();
        return;
    }
    if (key == GrKey_Up) {
        if (g_sel > 0) {
            g_sel--;
        }
    } else if (key == GrKey_Down) {
        if (g_sel + 1 < g_nhits) {
            g_sel++;
        }
    } else if (key == GrKey_Home) {
        g_sel = 0;
    } else if (key == GrKey_End) {
        g_sel = g_nhits - 1;
    } else if (key == GrKey_PageUp) {
        g_sel -= page;
        if (g_sel < 0) {
            g_sel = 0;
        }
    } else if (key == GrKey_PageDown) {
        g_sel += page;
        if (g_sel >= g_nhits) {
            g_sel = g_nhits - 1;
        }
    }
    reveal_sel(vis);
    app_sync_menus();
}

static int
selection_ok(void)
{
    return g_hits != NULL && g_sel >= 0 && g_sel < g_nhits;
}

static void
fmt_size(const FsSearchHit *h, char *buf, int n)
{
    if (h->attr & FS_ATTR_DIR) {
        copy_cap(buf, n, "-");
        return;
    }
    fs_format_size(h->size, buf, n);
}

static void
fmt_kind(const FsSearchHit *h, char *buf)
{
    FolderEntry ent;
    int kind;

    memset(&ent, 0, sizeof(ent));
    copy_cap(ent.label, (int)sizeof(ent.label), h->name);
    ent.size = h->size;
    ent.mtime = h->mtime;
    ent.attr = h->attr;
    kind = fs_kind(&ent);
    if (kind == 0) {
        strcpy(buf, "Folder");
    } else if (kind == 1) {
        strcpy(buf, "Text");
    } else if (kind == 2) {
        strcpy(buf, "Application");
    } else if (kind == 4) {
        strcpy(buf, "Picture");
    } else if (kind == 5) {
        strcpy(buf, "Sound");
    } else {
        strcpy(buf, "Document");
    }
}

/* Same UTC MM/DD/YYYY the folder list prints. Unknown (0) stays "-". */
static void
fmt_date(unsigned long t, char *buf)
{
    unsigned long days, y, m, d;
    static const int mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int leap, i, dim;

    if (t == 0) {
        strcpy(buf, "-");
        return;
    }
    days = t / 86400ul;
    y = 1970;
    m = 1;
    while (1) {
        leap = ((y % 4) == 0 && ((y % 100) != 0 || (y % 400) == 0));
        dim = 365 + leap;
        if (days >= (unsigned long)dim) {
            days -= (unsigned long)dim;
            y++;
        } else {
            break;
        }
    }
    for (i = 0; i < 12; i++) {
        dim = mdays[i];
        if (i == 1) {
            leap = ((y % 4) == 0 && ((y % 100) != 0 || (y % 400) == 0));
            dim += leap;
        }
        if (days >= (unsigned long)dim) {
            days -= (unsigned long)dim;
        } else {
            m = (unsigned long)(i + 1);
            break;
        }
    }
    d = days + 1;
    sprintf(buf, "%02lu/%02lu/%04lu", m, d, y);
}

static const UiIcon *
hit_icon(const FsSearchHit *h)
{
    if (h->attr & FS_ATTR_TRACK) {
        return icon_track();
    }
    return icon_for_name(h->attr & FS_ATTR_DIR, h->name);
}

static void
fmt_location(const FsSearchHit *h, char *buf, int n, int col_w)
{
    char parent[FS_PATH_N];
    int chars;

    parent[0] = '\0';
    if (fs_parent(h->path, parent, (int)sizeof(parent)) != 0) {
        copy_cap(buf, n, "-");
        return;
    }
    chars = (col_w - 8) / 6;
    if (chars < 1) {
        chars = 1;
    }
    if (chars > 60) {
        chars = 60;
    }
    fs_fit_path(buf, n, parent, chars);
}

static void
dither_box(int x, int y, int w, int h)
{
    int i, j;

    for (j = 0; j < h; j++) {
        for (i = 0; i < w; i++) {
            if (((i + j) & 1) == 0) {
                GrPlot(x + i, y + j, GrWhite());
            }
        }
    }
}

static int
search_default(void)
{
    return g_focus <= FOCUS_TEXT || g_focus == FOCUS_BTN;
}

/* Same 32 px underline a file window draws under the active column. */
static void
draw_col_mark(int col_x, int col_right, int y)
{
    int x1, x2;

    x1 = col_x + 4;
    x2 = x1 + 32;
    if (x2 > col_right - 1) {
        x2 = col_right - 1;
    }
    if (x2 > x1) {
        GrLine(x1, y, x2, y, GrBlack());
    }
}

static void
draw_search(UiWindow *w)
{
    struct SearchGeom g;
    UiState *ui;
    int i, vis, active, yy, row_top, row_bot;
    int fg_i, pressed;
    const FsSearchHit *h;
    const char *labels[3];
    char sizeb[32], kindb[20], dateb[16], locb[80];
    GrColor fg, bg;

    labels[0] = "Find filename:";
    labels[1] = "Location:";
    labels[2] = "Search in text:";
    search_geom(w, &g);
    ui_icon_blit(g.icon_x, g.icon_y, icon_search(), 0);
    ui = ui_get();
    active = (ui->active_win == (int)(w - ui->windows));
    for (i = 0; i < 3; i++) {
        g_field[i].focused = (active && g_focus == i);
        ui_text(g.label_x, g.row_y[i] + 2, labels[i], GrBlack(), GrWhite());
        ui_field_draw(g.field_x, g.row_y[i],
                      i == FOCUS_LOC ? g.field_loc_w : g.field_w,
                      SRCH_FIELD_H, g_text[i], &g_field[i]);
    }
    pressed = (g_press == PRESS_BROWSE && g_over);
    ui_draw_button(g.browse_x, g.browse_y, UI_BTN_H, UI_BTN_H, "",
                   pressed, g_focus == FOCUS_BROWSE);
    ui_icon_blit16(g.browse_x + (UI_BTN_H - ICON_SMALL) / 2,
                   g.browse_y + (UI_BTN_H - ICON_SMALL) / 2,
                   icon_folder(), pressed);
    pressed = (g_press == PRESS_BTN && g_over);
    ui_draw_button(g.btn_x, g.btn_y, UI_BTN_W, UI_BTN_H, "Search",
                   pressed, search_default());
    pressed = (g_press == PRESS_LOCATE && g_over);
    ui_draw_button(g.locate_x, g.btn_y, UI_BTN_W, UI_BTN_H, "Locate",
                   pressed, g_focus == FOCUS_LOCATE);
    if (!selection_ok()) {
        dither_box(g.locate_x + 1, g.btn_y + 1, UI_BTN_W - 2, UI_BTN_H - 2);
    }

    vis = list_vis(&g);
    clamp_top(vis);
    row_top = g.list_y + UI_LIST_HEADER_H;
    row_bot = g.list_y + g.list_h - 1;
    ui_clip_push(g.list_x, row_top, g.list_x + g.rows_w - 1, row_bot);
    for (i = g_top; i < g_nhits; i++) {
        yy = row_top + (i - g_top) * UI_LIST_ROW_H;
        if (yy > row_bot) {
            break;
        }
        h = &g_hits[i];
        fg_i = (i == g_sel);
        fg = fg_i ? GrWhite() : GrBlack();
        bg = fg_i ? GrBlack() : GrWhite();
        if (fg_i) {
            ui_fill_black(g.list_x, yy, g.list_x + g.rows_w - 1,
                          yy + UI_LIST_ROW_H - 1);
        }
        ui_icon_blit16(g.list_x + 2, yy, hit_icon(h), fg_i);
        ui_clip_push(g.list_x + 22, yy, g.size_x - 1, yy + UI_LIST_ROW_H - 1);
        ui_text_font(&GrFont_PC6x8, g.list_x + 22, yy + 4, h->name, fg, bg);
        ui_clip_pop();
        fmt_size(h, sizeb, (int)sizeof(sizeb));
        ui_text_font(&GrFont_PC6x8, g.size_x + 4, yy + 4, sizeb, fg, bg);
        fmt_kind(h, kindb);
        ui_text_font(&GrFont_PC6x8, g.kind_x + 4, yy + 4, kindb, fg, bg);
        fmt_date(h->mtime, dateb);
        ui_text_font(&GrFont_PC6x8, g.date_x + 4, yy + 4, dateb, fg, bg);
        fmt_location(h, locb, (int)sizeof(locb), g.loc_w);
        ui_clip_push(g.loc_x, yy, g.list_x + g.rows_w - 1, yy + UI_LIST_ROW_H - 1);
        ui_text_font(&GrFont_PC6x8, g.loc_x + 4, yy + 4, locb, fg, bg);
        ui_clip_pop();
    }
    ui_clip_pop();

    ui_fill_white(g.list_x, g.list_y, g.list_x + g.rows_w - 1,
                  g.list_y + UI_LIST_HEADER_H - 1);
    /* Two 1 px rules with a 1 px gap, as on a file window's header. */
    GrLine(g.list_x, g.list_y - 2, g.list_x + g.list_w - 1, g.list_y - 2,
           GrBlack());
    GrLine(g.list_x, g.list_y, g.list_x + g.list_w - 1, g.list_y, GrBlack());
    GrLine(g.list_x, g.list_y + UI_LIST_HEADER_H - 1,
           g.list_x + g.rows_w - 1, g.list_y + UI_LIST_HEADER_H - 1, GrBlack());
    GrLine(g.size_x, g.list_y, g.size_x, row_bot, GrBlack());
    GrLine(g.kind_x, g.list_y, g.kind_x, row_bot, GrBlack());
    GrLine(g.date_x, g.list_y, g.date_x, row_bot, GrBlack());
    GrLine(g.loc_x, g.list_y, g.loc_x, row_bot, GrBlack());
    ui_text_font(&GrFont_PC8x8, g.list_x + 4, g.list_y + 3, "Name",
                 GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, g.size_x + 4, g.list_y + 3, "Size",
                 GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, g.kind_x + 4, g.list_y + 3, "Kind",
                 GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, g.date_x + 4, g.list_y + 3, "Date",
                 GrBlack(), GrWhite());
    ui_text_font(&GrFont_PC8x8, g.loc_x + 4, g.list_y + 3, "Location",
                 GrBlack(), GrWhite());
    if (g_sort == 1) {
        draw_col_mark(g.size_x, g.kind_x, g.list_y + 12);
    } else if (g_sort == 2) {
        draw_col_mark(g.kind_x, g.date_x, g.list_y + 12);
    } else if (g_sort == 3) {
        draw_col_mark(g.date_x, g.loc_x, g.list_y + 12);
    } else if (g_sort == 4) {
        draw_col_mark(g.loc_x, g.list_x + g.rows_w, g.list_y + 12);
    } else {
        draw_col_mark(g.list_x, g.size_x, g.list_y + 12);
    }

    pressed = 0;
    if (g_press == PRESS_UP) {
        pressed = 1;
    } else if (g_press == PRESS_DOWN) {
        pressed = 2;
    }
    ui_draw_vscroll(g.sb_x, g.sb_y, g.sb_h, g_top, vis, g_nhits, pressed);
}

static int
search_pump(void *ctx)
{
    (void)ctx;
    return ui_progress_cancelled();
}

static void publish_found(unsigned long nfiles);

static void
search_discover(void *ctx, const char *title, const char *path,
                unsigned long nfiles, unsigned long ndirs)
{
    /* nfiles is the hit count and ndirs is the entries examined.
     * ui_draw_progress turns that pair into the Search headline.
     * The hit is already stored, so the list can show it before the
     * progress window paints. */
    (void)ctx;
    publish_found(nfiles);
    ui_progress_discover(title != NULL ? title : "Search", path, nfiles, ndirs);
}

/* A playing file pauses for the walk. A file that is already paused
 * stays paused, and the disc is left alone. */
static void
hold_sound(void)
{
    if (g_sound_held || !sound_is_playing()) {
        return;
    }
    sound_pause();
    g_sound_held = 1;
}

static void
release_sound(void)
{
    if (!g_sound_held) {
        return;
    }
    g_sound_held = 0;
    sound_resume();
}

static void
search_end(void *ctx)
{
    (void)ctx;
    ui_progress_end();
    release_sound();
}

static int
hit_kind_rank(const FsSearchHit *h)
{
    FolderEntry ent;

    memset(&ent, 0, sizeof(ent));
    copy_cap(ent.label, (int)sizeof(ent.label), h->name);
    ent.attr = h->attr;
    return fs_kind(&ent);
}

static void
hit_parent(const FsSearchHit *h, char *out, int n)
{
    out[0] = '\0';
    if (fs_parent(h->path, out, n) != 0) {
        out[0] = '\0';
    }
}

/* Folders stay above files. Direction flips only inside each group. */
static int
cmp_hit(const FsSearchHit *a, const FsSearchHit *b)
{
    int r, ka, kb, da, db;
    char pa[FS_PATH_N], pb[FS_PATH_N];

    da = (a->attr & FS_ATTR_DIR) ? 0 : 1;
    db = (b->attr & FS_ATTR_DIR) ? 0 : 1;
    if (da != db) {
        return da - db;
    }
    r = 0;
    switch (g_sort) {
    case 1:
        if (a->size < b->size) {
            r = -1;
        } else if (a->size > b->size) {
            r = 1;
        } else {
            r = plat_pathcasecmp(a->name, b->name);
        }
        break;
    case 2:
        ka = hit_kind_rank(a);
        kb = hit_kind_rank(b);
        if (ka != kb) {
            r = ka - kb;
        } else {
            r = plat_pathcasecmp(a->name, b->name);
        }
        break;
    case 3:
        if (a->mtime < b->mtime) {
            r = -1;
        } else if (a->mtime > b->mtime) {
            r = 1;
        } else {
            r = plat_pathcasecmp(a->name, b->name);
        }
        break;
    case 4:
        hit_parent(a, pa, (int)sizeof(pa));
        hit_parent(b, pb, (int)sizeof(pb));
        r = plat_pathcasecmp(pa, pb);
        if (r == 0) {
            r = plat_pathcasecmp(a->name, b->name);
        }
        break;
    default:
        r = plat_pathcasecmp(a->name, b->name);
        break;
    }
    if (r == 0) {
        r = plat_pathcasecmp(a->path, b->path);
    }
    if (g_sort_dir) {
        r = -r;
    }
    return r;
}

static int
cmp_hit_qsort(const void *va, const void *vb)
{
    return cmp_hit((const FsSearchHit *)va, (const FsSearchHit *)vb);
}

static void
sort_hits(void)
{
    int i;
    char keep[FS_PATH_N];
    int follow;

    if (g_hits == NULL || g_nhits < 2) {
        return;
    }
    follow = 0;
    keep[0] = '\0';
    if (g_sel >= 0 && g_sel < g_nhits) {
        copy_cap(keep, (int)sizeof(keep), g_hits[g_sel].path);
        follow = 1;
    }
    qsort(g_hits, (size_t)g_nhits, sizeof(*g_hits), cmp_hit_qsort);
    g_click_row = -1;
    if (!follow) {
        return;
    }
    g_sel = -1;
    for (i = 0; i < g_nhits; i++) {
        if (strcmp(g_hits[i].path, keep) == 0) {
            g_sel = i;
            break;
        }
    }
}

/* The walk appends each hit, then calls discover. Show that hit in the
 * current sort order and scroll it into view. The progress frame paints
 * the window after this returns. */
static void
publish_found(unsigned long nfiles)
{
    struct SearchGeom geom;
    char path[FS_PATH_N];
    int n, i, vis;

    if (g_hits == NULL) {
        return;
    }
    if (nfiles > (unsigned long)FS_MAX_ENTRIES) {
        n = FS_MAX_ENTRIES;
    } else {
        n = (int)nfiles;
    }
    if (n <= g_nhits) {
        return;
    }
    copy_cap(path, (int)sizeof(path), g_hits[n - 1].path);
    g_nhits = n;
    g_sel = -1;
    sort_hits();
    for (i = 0; i < g_nhits; i++) {
        if (strcmp(g_hits[i].path, path) == 0) {
            g_sel = i;
            break;
        }
    }
    if (g_live == NULL) {
        return;
    }
    search_geom(g_live, &geom);
    vis = list_vis(&geom);
    reveal_sel(vis);
    ui_invalidate_window(g_live);
}

static void
choose_column(int col)
{
    if (col == g_sort) {
        g_sort_dir = !g_sort_dir;
    } else {
        g_sort = col;
        g_sort_dir = 0;
    }
    sort_hits();
    app_sync_menus();
}

static int
column_at(const struct SearchGeom *g, int mx)
{
    if (mx >= g->loc_x) {
        return 4;
    }
    if (mx >= g->date_x) {
        return 3;
    }
    if (mx >= g->kind_x) {
        return 2;
    }
    if (mx >= g->size_x) {
        return 1;
    }
    return 0;
}

static void
install_hits(FsSearchHit *hits, int n)
{
    FsSearchHit *shrunk;

    g_click_row = -1;
    if (n < 0) {
        n = 0;
    }
    if (n > FS_MAX_ENTRIES) {
        n = FS_MAX_ENTRIES;
    }
    /* The walk already published into this buffer. Drop the alias
     * before realloc so a moved block is not freed twice. */
    if (hits == g_hits) {
        g_hits = NULL;
    }
    if (n <= 0) {
        free(hits);
        free(g_hits);
        g_hits = NULL;
        g_nhits = 0;
        g_sel = -1;
        g_top = 0;
        app_sync_menus();
        return;
    }
    if (n < FS_MAX_ENTRIES) {
        shrunk = (FsSearchHit *)realloc(hits, (size_t)n * sizeof(*hits));
        if (shrunk != NULL) {
            hits = shrunk;
        }
    }
    free(g_hits);
    g_hits = hits;
    g_nhits = n;
    g_sel = -1;
    sort_hits();
    g_sel = 0;
    g_top = 0;
    app_sync_menus();
}

static void
run_search(UiWindow *w)
{
    FsSearchHit *hits;
    FsHooks hk;
    char location[FS_PATH_N];
    int n, trunc, err;

    if (g_text[FOCUS_NAME][0] == '\0' && g_text[FOCUS_TEXT][0] == '\0') {
        plat_beep();
        return;
    }
    copy_cap(location, (int)sizeof(location), g_text[FOCUS_LOC]);
    if (app_zip_prepare(location) != 0) {
        return;
    }
    hits = (FsSearchHit *)malloc((size_t)FS_MAX_ENTRIES * sizeof(*hits));
    if (hits == NULL) {
        ui_error(fs_err_text(ENOMEM));
        return;
    }
    free(g_hits);
    g_hits = hits;
    g_nhits = 0;
    g_sel = -1;
    g_top = 0;
    g_click_row = -1;
    app_sync_menus();
    memset(&hk, 0, sizeof(hk));
    hk.pump = search_pump;
    hk.discover = search_discover;
    hk.end = search_end;
    n = 0;
    trunc = 0;
    g_live = w;
    ui_invalidate_window(w);
    ui_cursor_begin_wait();
    ui_frame();
    hold_sound();
    err = fs_search(g_text[FOCUS_NAME], location, g_text[FOCUS_TEXT],
                   hits, FS_MAX_ENTRIES, &n, &trunc, &hk);
    release_sound();
    ui_cursor_end_wait();
    g_live = NULL;
    install_hits(hits, n);
    ui_invalidate_window(w);
    if (err == FS_ERR_CANCEL) {
        return;
    }
    if (err == FS_ERR_TOOMANY || trunc) {
        ui_alert(fs_err_text(FS_ERR_TOOMANY));
        return;
    }
    if (err != 0) {
        ui_error(fs_err_text(err));
    }
}

static void
open_hit(int idx)
{
    FsSearchHit *h;
    int number;

    if (g_hits == NULL || idx < 0 || idx >= g_nhits) {
        ui_alert("Select an item to open.");
        return;
    }
    h = &g_hits[idx];
    if ((h->attr & FS_ATTR_DIR) || fs_zip_is_file(h->path)) {
        app_open_folder(h->path, 70, 50);
        return;
    }
    if (fs_is_app_name(h->name)) {
        ui_alert("DOS Finder cannot run programs yet.");
        return;
    }
    if (h->attr & FS_ATTR_TRACK) {
        number = 0;
        if (sscanf(h->name, "Track %d", &number) == 1 && number > 0) {
            cdplay_open_track(fs_volume_of(h->path), number);
        } else {
            plat_beep();
        }
        return;
    }
    app_open_document(h->path);
}

static void
locate_hit(int idx)
{
    char parent[FS_PATH_N];
    FsSearchHit *h;
    FolderView *view;
    int slot, i;

    if (!selection_ok() || idx != g_sel) {
        plat_beep();
        return;
    }
    h = &g_hits[idx];
    parent[0] = '\0';
    if (fs_parent(h->path, parent, (int)sizeof(parent)) != 0
        || parent[0] == '\0') {
        plat_beep();
        return;
    }
    slot = app_open_folder(parent, 70, 50);
    if (slot < 0) {
        return;
    }
    view = (FolderView *)ui_get()->windows[slot].model;
    if (view == NULL) {
        return;
    }
    folder_state_clear_sel(view);
    for (i = 0; i < view->n; i++) {
        if (view->ents[i].file != NULL
            && plat_pathcasecmp(view->ents[i].file->label, h->name) == 0) {
            view->ents[i].selected = 1;
            view->primary = i;
            view->anchor = i;
            break;
        }
    }
    app_list_reveal();
    app_icon_reveal();
    app_sync_menus();
    ui_mark_dirty();
}

static void
pick_location(UiWindow *w)
{
    char picked[FS_PATH_N];
    const char *seed;

    seed = NULL;
    if (fs_is_dir(g_text[FOCUS_LOC]) || fs_zip_contains(g_text[FOCUS_LOC])) {
        seed = g_text[FOCUS_LOC];
    }
    if (!ui_pick_folder_at(seed, picked, (int)sizeof(picked))) {
        return;
    }
    copy_cap(g_text[FOCUS_LOC], UI_FIELD_N, picked);
    g_field[FOCUS_LOC].caret = (int)strlen(g_text[FOCUS_LOC]);
    g_field[FOCUS_LOC].sel_a = g_field[FOCUS_LOC].caret;
    g_field[FOCUS_LOC].sel_b = g_field[FOCUS_LOC].caret;
    ui_invalidate_window(w);
}

static void
focus_step(int dir)
{
    int i, n;

    n = 0;
    for (i = 0; i < FOCUS_N; i++) {
        if (g_tab_order[i] == g_focus) {
            n = i;
            break;
        }
    }
    n += dir;
    if (n < 0) {
        n = FOCUS_N - 1;
    }
    if (n >= FOCUS_N) {
        n = 0;
    }
    g_focus = g_tab_order[n];
}

static int
button_hit(const struct SearchGeom *g, int press, int mx, int my)
{
    int x, y, w;

    w = UI_BTN_W;
    x = g->btn_x;
    y = g->btn_y;
    if (press == PRESS_BROWSE) {
        x = g->browse_x;
        y = g->browse_y;
        w = UI_BTN_H;
    } else if (press == PRESS_LOCATE) {
        x = g->locate_x;
    } else if (press != PRESS_BTN) {
        return 0;
    }
    return ui_in_rect(mx, my, x, y, w, UI_BTN_H);
}

static int
press_button(UiWindow *w, int focus, int press)
{
    UiState *ui;

    g_focus = focus;
    g_press = press;
    g_over = 1;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = (int)(w - ui->windows);
    ui_invalidate_window(w);
    return 1;
}

static int
scroll_press(UiWindow *w, const struct SearchGeom *g, int mx, int my)
{
    UiState *ui;
    int vis, n, track, thumb, pos, page;

    if (!ui_in_rect(mx, my, g->sb_x, g->sb_y, UI_SCROLL_W, g->sb_h)) {
        return 0;
    }
    vis = list_vis(g);
    n = g_nhits;
    clamp_top(vis);
    g_focus = FOCUS_LIST;
    page = vis;
    if (page < 1) {
        page = 1;
    }
    if (g->sb_h >= UI_ARROW
        && ui_in_rect(mx, my, g->sb_x, g->sb_y, UI_SCROLL_W, UI_ARROW)) {
        scroll_by(-1, vis);
        g_press = PRESS_UP;
    } else if (g->sb_h >= 2 * UI_ARROW
               && ui_in_rect(mx, my, g->sb_x, g->sb_y + g->sb_h - UI_ARROW,
                             UI_SCROLL_W, UI_ARROW)) {
        scroll_by(1, vis);
        g_press = PRESS_DOWN;
    } else if (n > vis && g->sb_h >= 2 * UI_ARROW) {
        track = g->sb_h - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, vis, n);
        pos = ui_thumb_pos(track, thumb, g_top, vis, n);
        if (thumb > 0 && my < g->sb_y + UI_ARROW + pos) {
            scroll_by(-page, vis);
            g_press = PRESS_PAGE;
        } else if (thumb > 0 && my >= g->sb_y + UI_ARROW + pos + thumb) {
            scroll_by(page, vis);
            g_press = PRESS_PAGE;
        } else if (thumb > 0) {
            g_press = PRESS_THUMB;
            g_grab = my - (g->sb_y + UI_ARROW + pos);
        } else {
            g_press = PRESS_PAGE;
        }
    } else {
        g_press = PRESS_PAGE;
    }
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = (int)(w - ui->windows);
    ui_invalidate_window(w);
    return 1;
}

static void
thumb_drag(const struct SearchGeom *g, int my)
{
    int vis, n, track, thumb, range, maxs, pos;

    vis = list_vis(g);
    n = g_nhits;
    track = g->sb_h - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, vis, n);
    range = track - thumb;
    maxs = n - vis;
    if (range <= 0 || maxs <= 0 || thumb <= 0) {
        return;
    }
    pos = my - (g->sb_y + UI_ARROW) - g_grab;
    pos = plat_clamp_int(pos, 0, range);
    g_top = (int)(((long)pos * (long)maxs) / (long)range);
    clamp_top(vis);
}

static void
list_press(UiWindow *w, const struct SearchGeom *g, int mx, int my, long when)
{
    int rel, row, dx, dy, dbl;

    g_focus = FOCUS_LIST;
    if (my < g->list_y + UI_LIST_HEADER_H) {
        choose_column(column_at(g, mx));
        ui_invalidate_window(w);
        return;
    }
    rel = my - (g->list_y + UI_LIST_HEADER_H);
    row = g_top + rel / UI_LIST_ROW_H;
    if (row < 0 || row >= g_nhits) {
        g_sel = -1;
        g_click_row = -1;
        app_sync_menus();
        ui_invalidate_window(w);
        return;
    }
    dx = mx - g_click_x;
    dy = my - g_click_y;
    if (dx < 0) {
        dx = -dx;
    }
    if (dy < 0) {
        dy = -dy;
    }
    dbl = (row == g_click_row
           && when - g_click_time < (long)ui_dblclick_ms()
           && dx <= 4 && dy <= 4);
    g_sel = row;
    g_click_time = when;
    g_click_x = mx;
    g_click_y = my;
    g_click_row = row;
    app_sync_menus();
    ui_invalidate_window(w);
    if (dbl) {
        g_click_row = -1;
        open_hit(row);
    }
}

static int
search_capture_key(UiWindow *w, GrEvent *ev)
{
    long k;
    int extend;
    char *text;
    UiTextField *f;

    /* Field editing stays here so Delete and Select All do not hit
     * the file menu. Ctrl+O and the other menu shortcuts still leave. */
    if (g_focus > FOCUS_TEXT) {
        return 0;
    }
    if (ev->kbstat & GRKBS_ALT) {
        return 0;
    }
    k = ev->p1;
    text = g_text[g_focus];
    f = &g_field[g_focus];
    if (k == GrKey_Delete || k == 0x7F || k == GrKey_Control_Backspace) {
        ui_field_key(text, f, k, 0);
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->kbstat & GRKBS_CTRL) {
        if (k == GrKey_Control_A || k == GrKey_Control_C
            || k == GrKey_Control_X || k == GrKey_Control_V) {
            ui_field_key(text, f, k, 0);
            ui_invalidate_window(w);
            return 1;
        }
        return 0;
    }
    extend = 0;
    k = ui_field_map_nav(k, &extend);
    if (ui_field_key(text, f, k, extend)) {
        ui_invalidate_window(w);
        return 1;
    }
    return 0;
}

static int
search_event(UiWindow *w, GrEvent *ev)
{
    struct SearchGeom g;
    UiState *ui;
    long k;
    int extend, mx, my, i, vis;
    int was, over;

    if (ev->type == GREV_KEY) {
        extend = 0;
        k = ui_field_map_nav(ev->p1, &extend);
        if (k == GrKey_BackTab
            || ((k == '\t' || k == GrKey_Tab) && (ev->kbstat & GRKBS_SHIFT))) {
            focus_step(-1);
            ui_invalidate_window(w);
            return 1;
        }
        if (k == '\t' || k == GrKey_Tab) {
            focus_step(1);
            ui_invalidate_window(w);
            return 1;
        }
        if (k == GrKey_Return || k == '\n' || k == '\r') {
            if (g_focus == FOCUS_LIST) {
                open_hit(g_sel);
            } else if (g_focus == FOCUS_BROWSE) {
                pick_location(w);
            } else if (g_focus == FOCUS_LOCATE) {
                locate_hit(g_sel);
            } else {
                run_search(w);
            }
            return 1;
        }
        search_geom(w, &g);
        vis = list_vis(&g);
        if (k == GrKey_Up || k == GrKey_Down || k == GrKey_Home
            || k == GrKey_End || k == GrKey_PageUp || k == GrKey_PageDown) {
            if (g_focus == FOCUS_LIST) {
                move_sel(k, vis);
                ui_invalidate_window(w);
            }
            return 1;
        }
        return 1;
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    search_geom(w, &g);
    if (ev->type == GREV_MMOVE) {
        if (g_press == PRESS_THUMB) {
            thumb_drag(&g, my);
            ui_invalidate_window(w);
            return 1;
        }
        if (g_press == PRESS_BTN || g_press == PRESS_BROWSE
            || g_press == PRESS_LOCATE) {
            over = button_hit(&g, g_press, mx, my);
            if (over != g_over) {
                g_over = over;
                ui_invalidate_window(w);
            }
            return 1;
        }
        if (g_focus >= FOCUS_NAME && g_focus <= FOCUS_TEXT) {
            ui_field_drag(g_text[g_focus], &g_field[g_focus], mx,
                          ui_field_text_x(g.field_x));
            ui_invalidate_window(w);
        }
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        was = g_press;
        over = g_over;
        g_press = PRESS_NONE;
        g_over = 0;
        ui_invalidate_window(w);
        if (was == PRESS_BTN && over) {
            run_search(w);
        } else if (was == PRESS_BROWSE && over) {
            pick_location(w);
        } else if (was == PRESS_LOCATE && over) {
            locate_hit(g_sel);
        }
        return 1;
    }
    if (ev->type != GREV_MOUSE || ev->p1 != GRMOUSE_LB_PRESSED) {
        return 1;
    }
    for (i = 0; i < 3; i++) {
        if (ui_in_rect(mx, my, g.field_x, g.row_y[i],
                       i == FOCUS_LOC ? g.field_loc_w : g.field_w,
                       SRCH_FIELD_H)) {
            g_focus = i;
            g_field[i].focused = 1;
            ui_field_press(g_text[i], &g_field[i], mx, my,
                           ui_field_text_x(g.field_x), ev->time,
                           (ev->kbstat & GRKBS_SHIFT) != 0);
            ui = ui_get();
            ui->tracking = UI_TRACK_CARET;
            ui->track_win = (int)(w - ui->windows);
            ui_invalidate_window(w);
            return 1;
        }
    }
    if (ui_in_rect(mx, my, g.browse_x, g.browse_y, UI_BTN_H, UI_BTN_H)) {
        return press_button(w, FOCUS_BROWSE, PRESS_BROWSE);
    }
    if (ui_in_rect(mx, my, g.btn_x, g.btn_y, UI_BTN_W, UI_BTN_H)) {
        return press_button(w, FOCUS_BTN, PRESS_BTN);
    }
    if (ui_in_rect(mx, my, g.locate_x, g.btn_y, UI_BTN_W, UI_BTN_H)) {
        g_focus = FOCUS_LOCATE;
        if (!selection_ok()) {
            plat_beep();
            ui_invalidate_window(w);
            return 1;
        }
        return press_button(w, FOCUS_LOCATE, PRESS_LOCATE);
    }
    if (scroll_press(w, &g, mx, my)) {
        return 1;
    }
    if (ui_in_rect(mx, my, g.list_x, g.list_y, g.rows_w, g.list_h)) {
        list_press(w, &g, mx, my, ev->time);
        return 1;
    }
    return 1;
}

static int
search_ibeam(UiWindow *w, int x, int y)
{
    struct SearchGeom g;
    int i;

    search_geom(w, &g);
    for (i = 0; i < 3; i++) {
        if (ui_in_rect(x, y, g.field_x, g.row_y[i],
                       i == FOCUS_LOC ? g.field_loc_w : g.field_w,
                       SRCH_FIELD_H)) {
            return 1;
        }
    }
    return 0;
}

static int
search_close(UiWindow *w)
{
    (void)w;
    free(g_hits);
    g_hits = NULL;
    g_nhits = 0;
    g_sel = -1;
    g_top = 0;
    g_sort = 0;
    g_sort_dir = 0;
    app_sync_menus();
    g_press = PRESS_NONE;
    g_over = 0;
    g_click_row = -1;
    return 1;
}

static void
default_location(char *out, int n)
{
    UiState *ui;
    UiWindow *win;
    FolderView *view;
    char front[FS_PATH_N];
    char top[FS_PATH_N];
    char inst[FS_PATH_N];
    int i, best, zi;

    front[0] = '\0';
    top[0] = '\0';
    inst[0] = '\0';
    ui = ui_get();
    if (ui->active_win >= 0 && ui->active_win < UI_MAX_WINDOWS) {
        win = &ui->windows[ui->active_win];
        if (win->in_use && win->kind == UI_WK_FOLDER && win->model != NULL) {
            view = (FolderView *)win->model;
            if (view->path != NULL && view->path[0] != '\0') {
                copy_cap(front, (int)sizeof(front), view->path);
            }
        }
    }
    best = -1;
    zi = -1;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        win = &ui->windows[i];
        if (!win->in_use || win->kind != UI_WK_FOLDER || win->model == NULL) {
            continue;
        }
        view = (FolderView *)win->model;
        if (view->path == NULL || view->path[0] == '\0') {
            continue;
        }
        if (win->z > zi) {
            zi = win->z;
            best = i;
        }
    }
    if (best >= 0) {
        view = (FolderView *)ui->windows[best].model;
        copy_cap(top, (int)sizeof(top), view->path);
    }
    if (plat_install_dir(inst, (int)sizeof(inst)) != 0) {
        inst[0] = '\0';
    }
    if (fs_search_default_location(front[0] != '\0' ? front : NULL,
                                   top[0] != '\0' ? top : NULL,
                                   inst, out, n) != 0) {
        copy_cap(out, n, "C:/");
    }
}

static void
init_fields(const char *location)
{
    int i;

    memset(g_text, 0, sizeof(g_text));
    memset(g_field, 0, sizeof(g_field));
    for (i = 0; i < 3; i++) {
        g_field[i].name_mode = 0;
        g_field[i].maxlen = UI_FIELD_N - 1;
    }
    copy_cap(g_text[FOCUS_LOC], UI_FIELD_N, location);
    g_field[FOCUS_LOC].caret = (int)strlen(g_text[FOCUS_LOC]);
    g_field[FOCUS_LOC].sel_a = g_field[FOCUS_LOC].caret;
    g_field[FOCUS_LOC].sel_b = g_field[FOCUS_LOC].caret;
    g_focus = FOCUS_NAME;
    g_press = PRESS_NONE;
    g_over = 0;
    g_click_row = -1;
}

int
app_search_front_is(void)
{
    UiState *ui;
    int front;

    ui = ui_get();
    front = ui->active_win;
    return front >= 0 && front < UI_MAX_WINDOWS
        && ui->windows[front].in_use
        && ui->windows[front].draw_content == draw_search;
}

void
app_search_open_selection(void)
{
    open_hit(g_sel);
}

int
app_search_can_locate(void)
{
    return app_search_front_is() && selection_ok();
}

void
app_search_locate(void)
{
    locate_hit(g_sel);
}

void
app_search_get_info(void)
{
    if (!selection_ok()) {
        ui_alert("Select an item.");
        return;
    }
    if (g_hits[g_sel].attr & FS_ATTR_TRACK) {
        plat_beep();
        return;
    }
    app_info_show(g_hits[g_sel].path);
}

static int
search_wheel(UiWindow *w, int mx, int my, int dx, int dy)
{
    struct SearchGeom g;
    int vis, top;

    (void)dx;
    search_geom(w, &g);
    if (dy != 0 && ui_in_rect(mx, my, g.list_x, g.list_y, g.list_w, g.list_h)) {
        vis = list_vis(&g);
        top = ui_wheel_rows(g_top, g_nhits, vis, dy, 1);
        if (top != g_top) {
            g_top = top;
            ui_invalidate_window(w);
        }
    }
    return 1;
}

void
app_search(void)
{
    UiState *ui;
    UiWindow *w;
    char loc[FS_PATH_N];
    int i, x, y;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use
            && ui->windows[i].draw_content == draw_search) {
            ui_window_raise(i);
            return;
        }
    }
    default_location(loc, (int)sizeof(loc));
    x = (UI_SCREEN_W - SRCH_W) / 2;
    y = (UI_SCREEN_H - SRCH_H) / 2;
    if (x < 0) {
        x = 0;
    }
    if (y < UI_MENUBAR_H) {
        y = UI_MENUBAR_H;
    }
    i = ui_window_create(UI_WK_DIALOG, "Search", x, y, SRCH_W, SRCH_H);
    if (i < 0) {
        return;
    }
    free(g_hits);
    g_hits = NULL;
    g_nhits = 0;
    g_sel = -1;
    g_top = 0;
    init_fields(loc);
    w = &ui->windows[i];
    w->has_grow = 1;
    w->has_zoom = 1;
    w->min_w = SRCH_MIN_W;
    w->min_h = SRCH_MIN_H;
    w->draw_content = draw_search;
    w->capture_key = search_capture_key;
    w->event_content = search_event;
    w->on_wheel = search_wheel;
    w->ibeam_at = search_ibeam;
    w->close_query = search_close;
    ui_invalidate_window(w);
}
