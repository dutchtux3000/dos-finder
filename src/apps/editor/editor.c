#include "host/app_alloc.h"
#include "apps/editor/menu.h"
#include "fileui/fileui.h"
#include "shell/window.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "apps/editor/editor.h"
#include "apps/editor/provider.h"
#include "apps/editor/view.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "platform/plat_clip.h"
#include "fs/fs.h"
#include "host/document.h"
#include "host/app_module.h"
#include "shell/app.h"
#include "shell/prefs.h"
#include "apps/editor/wrapset.h"

APP_ALLOC_DEFINE_OWNER()

static int g_untitled_n = 1;

#define EDITOR_WIN_W 440
#define EDITOR_WIN_H 280

static void
set_title(UiWindow *w, EditorDoc *d)
{
    if (d->text.dirty) {
        w->title[0] = '*';
        strncpy(w->title + 1, d->title, UI_TITLE_N - 2);
        w->title[UI_TITLE_N - 1] = '\0';
    } else {
        strncpy(w->title, d->title, UI_TITLE_N - 1);
        w->title[UI_TITLE_N - 1] = '\0';
    }
}

static EditorDoc *
doc_from_win(UiWindow *w)
{
    if (w == NULL || w->kind != UI_WK_DOCUMENT) {
        return NULL;
    }
    return (EditorDoc *)w->model;
}

EditorDoc *
editor_front(void)
{
    UiState *ui;
    int f;
    ui = ui_get();
    f = ui_window_front();
    if (f < 0) {
        return NULL;
    }
    return doc_from_win(&ui->windows[f]);
}

int
editor_front_is_doc(void)
{
    return editor_front() != NULL;
}

void
editor_toggle_wrap(void)
{
    FinderPrefs pref;
    UiState *ui;
    UiWindow *w;
    EditorDoc *d;
    int i;

    prefs_get(&pref);
    pref.wrap = pref.wrap ? 0 : 1;
    prefs_set(&pref);
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        w = &ui->windows[i];
        if (!w->in_use || w->kind != UI_WK_DOCUMENT || w->model == NULL) {
            continue;
        }
        d = (EditorDoc *)w->model;
        d->text.wrap = pref.wrap;
        d->text.wrap_cols = -1;
        if (d->text.wrap) {
            d->scroll_x = 0;
            w->scroll_x = 0;
        }
        editor_update_content_size(d, w);
        editor_scroll_to_caret(d, w);
    }
    ui_mark_dirty();
    if (editor_wrap_commit(pref.wrap) != 0) {
        ui_error("Cannot save Word Wrap.");
    }
}

static int
find_doc_path(const char *logical)
{
    UiState *ui;
    int i;
    EditorDoc *d;
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].kind == UI_WK_DOCUMENT) {
            d = (EditorDoc *)ui->windows[i].model;
            if (d && d->path[0] && plat_pathcasecmp(d->path, logical) == 0) {
                return i;
            }
        }
    }
    return -1;
}

static void
free_doc(EditorDoc *d)
{
    if (d == NULL) {
        return;
    }
    editor_buffer_undo_clear(&d->text);
    editor_buffer_resize(&d->text, d->text.buf, 0);
    editor_buffer_resize(&d->text, d->text.lines, 0);
    if (d->source_doc != 0) {
        finder_document_release(d->source_doc);
        d->source_doc = 0;
    }
    free(d);
}

int
editor_confirm_close(UiWindow *w)
{
    EditorDoc *d;
    int r;
    char msg[180];
    d = doc_from_win(w);
    if (d == NULL) {
        return 1;
    }
    if (d->text.dirty) {
        snprintf(msg, sizeof(msg), "Save changes to \"%s\" before closing?", d->title);
        r = ui_confirm3(msg, "Don't Save", "Cancel", "Save");
        if (r == 3 || r == 0) {
            return 0; /* cancel */
        }
        if (r == 2) {
            if (!editor_save(d)) {
                return 0;
            }
        }
    }
    return 1;
}

void
editor_dispose(UiWindow *w)
{
    if (w == NULL || w->kind != UI_WK_DOCUMENT) return;
    free_doc(doc_from_win(w));
    w->model = NULL;
}

static EditorDoc *
new_doc(void)
{
    EditorDoc *d;
    unsigned cap;
    d = (EditorDoc *)calloc(1, sizeof(*d));
    if (d == NULL) {
        return NULL;
    }
    cap = plat_mem_remaining() / 4u;
    if (cap > ED_MAX_BYTES) {
        cap = ED_MAX_BYTES;
    }
    if (cap < 4096u) {
        cap = 4096u;
    }
    d->text.resize = plat_block_realloc;
    d->text.max_cap = cap;
    d->text.buf = (char *)editor_buffer_resize(&d->text, NULL, 4097u);
    if (d->text.buf == NULL) {
        free(d);
        return NULL;
    }
    d->text.buf[0] = '\0';
    d->text.cap = 4096u;
    d->text.len = 0;
    {
        FinderPrefs pref;
        prefs_get(&pref);
        d->text.wrap = pref.wrap ? 1 : 0;
    }
    editor_buffer_rebuild_lines(&d->text);
    return d;
}

static const char *
editor_location(UiWindow *w)
{
    EditorDoc *d;

    d = (EditorDoc *)w->model;
    if (d == NULL || d->untitled || d->path[0] == '\0') {
        return NULL;
    }
    return d->path;
}

static int
attach_window(EditorDoc *d, int x, int y)
{
    int idx;
    UiWindow *w;
    if (x < 0 || y < 0) {
        app_cascade_point(EDITOR_WIN_W, EDITOR_WIN_H, &x, &y);
    }
    idx = app_window_create(UI_WK_DOCUMENT, d->title, x, y, EDITOR_WIN_W, EDITOR_WIN_H);
    if (idx < 0) {
        return -1;
    }
    w = &ui_get()->windows[idx];
    w->has_info = 0;
    w->model = d;
    w->draw_content = editor_draw;
    ui_window_set_input(w, editor_event);
    w->location = editor_location;
    editor_find_mount(w);
    editor_update_content_size(d, w);
    set_title(w, d);
    {
        UiState *ui;
        ui = ui_get();
        ui_cursor_update(ui->mouse_x, ui->mouse_y);
    }
    return idx;
}

static int
open_document(const char *logical, const char *copy_name, uint32_t supplied)
{
    int idx;
    EditorDoc *d;
    idx = copy_name ? -1 : find_doc_path(logical);
    if (idx >= 0) {
        ui_zoom_cancel();
        ui_window_raise(idx);
        return idx;
    }
    d = new_doc();
    if (d == NULL) {
        ui_zoom_cancel();
        ui_error("There is not enough memory.");
        return -1;
    }
    if (!(supplied ? editor_load_document(d, logical, supplied)
                   : editor_load_into(d, logical))) {
        free_doc(d);
        ui_zoom_cancel();
        return -1;
    }
    if (copy_name) {
        d->untitled = 1;
        d->text.readonly = 0;
        d->path[0] = '\0';
        snprintf(d->title, sizeof(d->title), "%s", copy_name);
    }
    idx = attach_window(d, -1, -1);
    if (idx < 0) {
        free_doc(d);
        ui_zoom_cancel();
        return -1;
    }
    return idx;
}

static int
bind_editor(int entered, int idx)
{
    if (entered < 0) {
        return -1;
    }
    if (idx >= 0 && app_module_bind_window(idx) != 0) {
        editor_dispose(&ui_get()->windows[idx]);
        ui_window_destroy(idx);
        idx = -1;
    }
    app_module_leave_linked(entered);
    return idx;
}

int
editor_open_file(const char *logical)
{
    unsigned long started;
    int entered, idx;

    if (logical == NULL || logical[0] == '\0') {
        return -1;
    }
    started = plat_msec();
    entered = app_module_enter_linked("EDITOR.APP", "Text Editor");
    idx = -1;
    if (entered >= 0) {
        idx = open_document(logical, NULL, 0);
    }
    idx = bind_editor(entered, idx);
    plat_log_step(started, "editor open %s: window %d", logical, idx);
    return idx;
}

int
editor_open_copy(const char *logical, const char *name)
{
    unsigned long started;
    int entered, idx;

    started = plat_msec();
    entered = -1;
    idx = -1;
    if (logical != NULL && logical[0] != '\0') {
        entered = app_module_enter_linked("EDITOR.APP", "Text Editor");
        if (entered >= 0) {
            idx = open_document(logical, name, 0);
        }
    }
    idx = bind_editor(entered, idx);
    plat_log_step(started, "document open copy %s: result %d",
                  logical != NULL ? logical : "(null)", idx);
    return idx;
}

static int
editor_new_untitled_impl(void)
{
    EditorDoc *d;
    int idx;
    d = new_doc();
    if (d == NULL) {
        ui_error("There is not enough memory.");
        return -1;
    }
    if (g_untitled_n == 1) {
        strcpy(d->title, "Untitled");
    } else {
        sprintf(d->title, "Untitled %d", g_untitled_n);
    }
    g_untitled_n++;
    d->untitled = 1;
    d->path[0] = '\0';
    idx = attach_window(d, -1, -1);
    if (idx < 0) {
        free_doc(d);
        return -1;
    }
    return idx;
}

int
editor_new_untitled(void)
{
    unsigned long started;
    int entered, idx;

    started = plat_msec();
    entered = app_module_enter_linked("EDITOR.APP", "Text Editor");
    idx = -1;
    if (entered >= 0) {
        idx = editor_new_untitled_impl();
    }
    idx = bind_editor(entered, idx);
    plat_log_step(started, "editor new: window %d", idx);
    return idx;
}

static int
editor_capture_session(const UiWindow *w, char *path, int capacity, char *state,
                       int state_n)
{
    unsigned caret;

    if (!editor_window_state(w, path, capacity, &caret)) return 0;
    return snprintf(state, state_n, "1 %u", caret) < state_n;
}

static int
editor_can_restore_session(const char *path, const char *state)
{
    unsigned caret;

    return app_module_parse_session_state(state, &caret, 1) && caret <= ED_MAX_BYTES
           && !fs_is_dir(path) && !fs_is_image_name(path)
           && (!fs_is_app_name(path) || !plat_pathcasecmp(strrchr(path, '.'), ".BAT"))
           && !fs_zip_is_file(path) && !fs_zip_is_inside(path);
}

static void
editor_restore_session(UiWindow *w, const char *state)
{
    unsigned caret;

    if (app_module_parse_session_state(state, &caret, 1))
        editor_restore_caret(w, caret);
}

#ifdef FINDER_APP_DXE
static const EditorProviderV1 editor_native = {editor_open_file, editor_open_copy,
                                               editor_new_untitled, editor_window_state,
                                               editor_sync_lock};
#endif

static int32_t
editor_app_init(const DfAppHostApiV1 *host, DfAppHandle app, void **state)
{
    static const AppBoundDocuments documents = {
        editor_retarget_window, editor_capture_session, editor_can_restore_session,
        editor_restore_session};

    if (host == NULL || state == NULL || host->size < sizeof(*host)) {
        return DF_APP_ERROR;
    }
    if (editor_register_menus() != 0
        || app_module_set_bound_close(editor_confirm_close, editor_dispose) != 0
        || app_module_set_bound_documents(&documents) != 0) {
        return DF_APP_ERROR;
    }
#ifdef FINDER_APP_DXE
    if (app_module_set_native_interface("EditorProviderV1", &editor_native,
                                        sizeof(editor_native))
        != 0) {
        return DF_APP_ERROR;
    }
#endif
    APP_ALLOC_BIND(app);
    *state = NULL;
    return DF_APP_OK;
}

/* A direct launch omits the document and opens a new untitled file. */
static int32_t
editor_app_open(void *state, const DfAppOpenRequest *request)
{
    DfAppDocumentInfo info;
    char source[FS_PATH_N];
    const char *copy_name;
    int opened;

    (void)state;
    if (request == NULL || request->size < sizeof(*request)) {
        return DF_APP_ERROR;
    }
    if (request->document == 0) {
        return editor_new_untitled() >= 0 ? DF_APP_OK : DF_APP_ERROR;
    }
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (finder_document_info(request->document, &info) != 0
        || finder_document_logical_path(request->document, source, sizeof(source))
               != 0) {
        return DF_APP_ERROR;
    }
    copy_name =
        info.source == DF_APP_SOURCE_REMOTE || info.source == DF_APP_SOURCE_REMOTE_ZIP
            ? info.name
            : NULL;
    opened = bind_editor(0, open_document(source, copy_name, request->document));
    return opened >= 0 ? DF_APP_OK : DF_APP_ERROR;
}

static void
editor_app_closed(void *state, DfAppWindow window, uint32_t reason)
{
    (void)state;
    (void)window;
    (void)reason;
}

static void
editor_app_shutdown(void *state)
{
    (void)state;
    APP_ALLOC_BIND(0);
}

#ifdef FINDER_APP_DXE
const DfAppApiV1 finder_app_v1 =
#else
const DfAppApiV1 editor_app_v1 =
#endif
    {sizeof(DfAppApiV1),
     DF_APP_ABI_MAJOR,
     DF_APP_ABI_MINOR,
     editor_app_init,
     editor_app_open,
     NULL,
     NULL,
     NULL,
     NULL,
     editor_app_closed,
     editor_app_shutdown};

int
editor_save(EditorDoc *d)
{
    DfAppDocumentInfo info;

    if (d == NULL) {
        return 0;
    }
    if (d->untitled || d->path[0] == '\0') {
        return editor_save_as(d);
    }
    if (d->source_doc != 0) {
        memset(&info, 0, sizeof(info));
        info.size = sizeof(info);
        if (finder_document_info(d->source_doc, &info) == 0
            && (info.source == DF_APP_SOURCE_REMOTE
                || info.source == DF_APP_SOURCE_REMOTE_ZIP)) {
            return editor_save_as(d);
        }
    }
    if (d->text.readonly) {
        ui_error("That item is locked or not writable.");
        return 0;
    }
    if (!editor_write_path(d, d->path)) {
        return 0;
    }
    {
        UiState *ui;
        int i;
        ui = ui_get();
        for (i = 0; i < UI_MAX_WINDOWS; i++) {
            if (ui->windows[i].in_use && ui->windows[i].model == (void *)d) {
                set_title(&ui->windows[i], d);
            }
        }
    }
    app_refresh_folders();
    ui_mark_dirty();
    return 1;
}

int
editor_save_as(EditorDoc *d)
{
    char path[FS_PATH_N], def[FS_NAME_N];
    if (d == NULL) {
        return 0;
    }
    if (d->title[0]) {
        strncpy(def, d->title, sizeof(def) - 1);
        def[sizeof(def) - 1] = '\0';
    } else {
        strcpy(def, "UNTITLED.TXT");
    }
    if (strchr(def, '.') == NULL && strlen(def) < 9) {
        strcat(def, ".TXT");
    }
    if (!fileui_pick_save(path, (int)sizeof(path), def)) {
        return 0;
    }
    if (fs_exists(path)) {
        char msg[160], base[64];
        fs_basename(path, base, (int)sizeof(base));
        snprintf(msg, sizeof(msg), "An item named \"%s\" already exists. Replace it?",
                 base);
        if (ui_confirm(msg, "Cancel", "OK") != 2) {
            return 0;
        }
    }
    if (!editor_write_path(d, path)) {
        return 0;
    }
    {
        UiState *ui;
        int i;
        ui = ui_get();
        for (i = 0; i < UI_MAX_WINDOWS; i++) {
            if (ui->windows[i].in_use && ui->windows[i].model == (void *)d) {
                set_title(&ui->windows[i], d);
            }
        }
    }
    app_refresh_folders();
    ui_mark_dirty();
    return 1;
}

int
editor_revert(EditorDoc *d)
{
    if (d == NULL || d->untitled || d->path[0] == '\0') {
        plat_beep();
        return 0;
    }
    if (d->text.dirty) {
        if (ui_confirm("Discard changes and reload from disk?", "Cancel", "Revert")
            != 2) {
            return 0;
        }
    }
    if (!editor_load_into(d, d->path)) {
        return 0;
    }
    ui_mark_dirty();
    return 1;
}

void
editor_draw(UiWindow *w)
{
    EditorDoc *d;
    int cx, cy, cw, ch, row, col, x, y, r, c;
    int clip_x1, clip_y1, clip_x2, clip_y2;
    unsigned start, end, i, lo, hi, pos;
    char chs[2];
    UiColor black, white, fg, bg;
    int selected;

    d = doc_from_win(w);
    if (d == NULL || d->text.buf == NULL) {
        return;
    }
    editor_update_content_size(d, w);
    d->scroll_x = w->scroll_x;
    d->scroll_y = w->scroll_y;
    editor_text_rect(w, &cx, &cy, &cw, &ch);
    lo = editor_buffer_sel_lo(&d->text);
    hi = editor_buffer_sel_hi(&d->text);
    editor_buffer_caret_position(&d->text, &col, &row);
    ui_clip_get(&clip_x1, &clip_y1, &clip_x2, &clip_y2);
    black = ui_color_black();
    white = ui_color_white();
    for (r = 0; r < d->text.nlines; r++) {
        y = cy + r * ED_CHH - d->scroll_y;
        if (y > clip_y2 || y + ED_CHH - 1 < clip_y1) {
            continue;
        }
        if (y + ED_CHH < cy || y > cy + ch) {
            continue;
        }
        start = d->text.lines[r];
        end = (r + 1 < d->text.nlines) ? d->text.lines[r + 1] : d->text.len;
        if (end > start && d->text.buf[end - 1] == '\n') {
            end--;
        }
        for (i = start, c = 0; i < end; i++, c++) {
            x = cx + c * ED_CHW - d->scroll_x;
            if (x > clip_x2 || x + ED_CHW - 1 < clip_x1) {
                continue;
            }
            if (x + ED_CHW < cx || x > cx + cw) {
                continue;
            }
            pos = i;
            selected = (hi > lo && pos >= lo && pos < hi);
            fg = selected ? white : black;
            bg = selected ? black : white;
            if (selected) {
                ui_fill_black(x, y, x + ED_CHW - 1, y + ED_CHH - 1);
            }
            chs[0] = d->text.buf[i];
            chs[1] = '\0';
            if (chs[0] >= 32 || (unsigned char)chs[0] >= 0x80) {
                ui_text_face(UI_FONT_PC8X14T, x, y, chs, fg, bg);
            }
        }
    }
    if (lo == hi) {
        UiState *ui;
        int focused, caret_h;
        ui = ui_get();
        focused = ui->active_win >= 0 && ui->active_win < UI_MAX_WINDOWS
                  && &ui->windows[ui->active_win] == w;
        if (focused) {
            x = cx + col * ED_CHW - d->scroll_x;
            y = cy + row * ED_CHH - d->scroll_y;
            caret_h = ED_CHH - 1;
            if (caret_h > cy + ch - y) {
                caret_h = cy + ch - y;
            }
            if (x >= cx && x < cx + cw && y >= cy && caret_h > 0
                && editor_find_doc_caret(w) && ui_caret_visible(NULL, x, y, caret_h)) {
                ui_vline(x, y, y + caret_h - 1, black);
            }
        }
    }
}

typedef struct {
    int col, row;
    int sx, sy;
    unsigned lo, hi;
    int nlines;
    int dirty, content_w, content_h;
    int edit_first, edit_last;
} EdSnap;

static int row_of_index(const EditorDoc *d, unsigned idx);

static UiWindow *
win_for_doc(EditorDoc *d)
{
    UiState *ui;
    int i;

    if (d == NULL) {
        return NULL;
    }
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].model == (void *)d) {
            return &ui->windows[i];
        }
    }
    return NULL;
}

void
editor_refresh_edit(EditorDoc *d)
{
    UiWindow *w;

    w = win_for_doc(d);
    if (w == NULL) {
        return;
    }
    editor_update_content_size(d, w);
    editor_scroll_to_caret(d, w);
    set_title(w, d);
    ui_invalidate_window(w);
}

static void
ed_snap(EditorDoc *d, UiWindow *w, EdSnap *s)
{
    const char *end;
    if (w == NULL) {
        w = win_for_doc(d);
    }
    s->sx = 0;
    s->sy = 0;
    s->content_w = s->content_h = 0;
    if (w != NULL) {
        s->sx = w->scroll_x;
        s->sy = w->scroll_y;
        s->content_w = w->content_w;
        s->content_h = w->content_h;
    }
    s->lo = editor_buffer_sel_lo(&d->text);
    s->hi = editor_buffer_sel_hi(&d->text);
    s->nlines = d->text.nlines;
    s->dirty = d->text.dirty;
    /* Backspace at a row boundary can also change the preceding row. */
    s->edit_first = row_of_index(d, s->lo ? s->lo - 1 : 0);
    s->edit_last = row_of_index(d, s->hi);
    if (d->text.wrap) {
        /* Reflow stops at the first unchanged hard line break. */
        end = strchr(d->text.buf + s->hi, '\n');
        s->edit_last =
            row_of_index(d, end ? (unsigned)(end - d->text.buf) : d->text.len);
    }
    editor_buffer_caret_position(&d->text, &s->col, &s->row);
}

static int
row_of_index(const EditorDoc *d, unsigned idx)
{
    int r;
    unsigned end;

    if (d->text.nlines < 1 || d->text.lines == NULL) {
        return 0;
    }
    for (r = 0; r < d->text.nlines; r++) {
        end = (r + 1 < d->text.nlines) ? d->text.lines[r + 1] : d->text.len;
        if (idx < end || r + 1 == d->text.nlines) {
            return r;
        }
    }
    return d->text.nlines - 1;
}

static void
inval_cell(UiWindow *w, int col, int row, int scroll_x, int scroll_y)
{
    int cx, cy, cw, ch, x, y, x2, y2;

    editor_text_rect(w, &cx, &cy, &cw, &ch);
    x = cx + col * ED_CHW - scroll_x;
    y = cy + row * ED_CHH - scroll_y;
    x2 = x + ED_CHW - 1;
    y2 = y + ED_CHH - 1;
    if (x < cx) {
        x = cx;
    }
    if (y < cy) {
        y = cy;
    }
    if (x2 > cx + cw - 1) {
        x2 = cx + cw - 1;
    }
    if (y2 > cy + ch - 1) {
        y2 = cy + ch - 1;
    }
    if (x > x2 || y > y2) {
        return;
    }
    ui_invalidate(x, y, x2 - x + 1, y2 - y + 1);
}

static void
editor_damage(EditorDoc *d, UiWindow *w, const EdSnap *old, int edited)
{
    EdSnap now;
    int r0, r1, a, b, cx, cy, cw, ch, y, h;

    if (d == NULL) {
        ui_mark_dirty();
        return;
    }
    if (w == NULL) {
        w = win_for_doc(d);
    }
    if (w == NULL) {
        ui_mark_dirty();
        return;
    }
    if (edited) {
        editor_update_content_size(d, w);
        editor_scroll_to_caret(d, w);
        set_title(w, d);
    }
    ed_snap(d, w, &now);
    editor_text_rect(w, &cx, &cy, &cw, &ch);
    if (old->dirty != now.dirty) {
        ui_invalidate(w->x, w->y, w->w, UI_FRAME + UI_TITLEBAR_H);
    }
    if (w->has_scroll) {
        if (old->content_w != now.content_w || old->sx != now.sx) {
            ui_invalidate(cx, w->y + w->h - UI_FRAME - UI_SCROLL_W, cw, UI_SCROLL_W);
        }
        if (old->content_h != now.content_h || old->sy != now.sy) {
            int vx, vy, vh;
            ui_vscroll_rect(w, &vx, &vy, &vh);
            ui_invalidate(vx, vy, UI_SCROLL_W, vh);
        }
    }
    if (now.sx != old->sx || now.sy != old->sy) {
        ui_invalidate(cx, cy, cw, ch);
        return;
    }
    if (edited) {
        r0 = old->edit_first < now.edit_first ? old->edit_first : now.edit_first;
        if (old->nlines != now.nlines) {
            /* Rows below the edit move; include the vacated bottom rows. */
            r1 = (old->nlines > now.nlines ? old->nlines : now.nlines) - 1;
        } else {
            r1 = old->edit_last > now.edit_last ? old->edit_last : now.edit_last;
        }
        goto rows;
    }
    if (old->lo == old->hi && now.lo == now.hi) {
        inval_cell(w, old->col, old->row, now.sx, now.sy);
        if (now.col != old->col || now.row != old->row) {
            inval_cell(w, now.col, now.row, now.sx, now.sy);
        }
        return;
    }
    r0 = old->row;
    r1 = now.row;
    a = row_of_index(d, old->lo);
    b = row_of_index(d, old->hi > 0 ? old->hi - 1 : 0);
    if (a < r0) {
        r0 = a;
    }
    if (b < r0) {
        r0 = b;
    }
    if (a > r1) {
        r1 = a;
    }
    if (b > r1) {
        r1 = b;
    }
    a = row_of_index(d, now.lo);
    b = row_of_index(d, now.hi > 0 ? now.hi - 1 : 0);
    if (a < r0) {
        r0 = a;
    }
    if (b < r0) {
        r0 = b;
    }
    if (a > r1) {
        r1 = a;
    }
    if (b > r1) {
        r1 = b;
    }
rows:
    y = cy + r0 * ED_CHH - now.sy;
    h = (r1 - r0 + 1) * ED_CHH;
    if (y < cy) {
        h -= cy - y;
        y = cy;
    }
    if (y + h > cy + ch) {
        h = cy + ch - y;
    }
    if (h > 0) {
        ui_invalidate(cx, y, cw, h);
    }
}

static int
is_word(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
           || c == '_';
}

static void
select_word(EditorDoc *d)
{
    unsigned a, b;
    a = d->text.caret;
    b = d->text.caret;
    while (a > 0 && is_word((unsigned char)d->text.buf[a - 1])) {
        a--;
    }
    while (b < d->text.len && is_word((unsigned char)d->text.buf[b])) {
        b++;
    }
    d->text.sel_a = a;
    d->text.sel_b = b;
    d->text.caret = b;
    d->text.caret_end = 0;
}

int
editor_event(UiWindow *w, const UiInputEvent *ev)
{
    EditorDoc *d;
    UiState *ui;
    unsigned idx;
    int mx, my, shift;
    EdSnap snap;
    d = doc_from_win(w);
    ui = ui_get();
    if (d == NULL) {
        return 0;
    }
    if (editor_find_event(w, ev)) {
        return 1;
    }
    if (ev->type == UI_INPUT_KEY) {
        editor_key(d, w, ev);
        return 1;
    }
    if (ev->type == UI_INPUT_MOTION && ui->tracking == UI_TRACK_CARET) {
        editor_buffer_undo_break(&d->text);
        editor_mouse_drag((int)ev->x, (int)ev->y);
        return 1;
    }
    if (ev->type != UI_INPUT_BUTTON || ev->button != UI_BUTTON_LEFT_DOWN) {
        return 0;
    }
    ed_snap(d, w, &snap);
    editor_buffer_undo_break(&d->text);
    mx = (int)ev->x;
    my = (int)ev->y;
    shift = (ev->modifiers & UI_MOD_SHIFT) ? 1 : 0;
    idx = editor_index_from_xy(d, w, mx, my);
    if (ev->time - ui->last_click_time < (long)ui_dblclick_ms()
        && mx - ui->last_click_x < 4 && mx - ui->last_click_x > -4) {
        d->text.caret = idx;
        select_word(d);
    } else if (shift) {
        d->text.sel_b = idx;
        d->text.caret = idx;
    } else {
        d->text.caret = idx;
        d->text.sel_a = d->text.sel_b = idx;
    }
    ui->tracking = UI_TRACK_CARET;
    ui->track_win = (int)(w - ui->windows);
    ui->last_click_time = ev->time;
    ui->last_click_x = mx;
    ui->last_click_y = my;
    editor_scroll_to_caret(d, w);
    editor_damage(d, w, &snap, 0);
    return 1;
}

void
editor_mouse_drag(int mx, int my)
{
    UiState *ui;
    UiWindow *w;
    EditorDoc *d;
    EdSnap snap;
    ui = ui_get();
    if (ui->track_win < 0 || ui->track_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &ui->windows[ui->track_win];
    d = doc_from_win(w);
    if (d == NULL) {
        return;
    }
    ed_snap(d, w, &snap);
    d->text.sel_b = editor_index_from_xy(d, w, mx, my);
    d->text.caret = d->text.sel_b;
    editor_scroll_to_caret(d, w);
    editor_damage(d, w, &snap, 0);
}

/* Linux reports Shift+arrows as extended key IDs; DOS keeps the plain
 * arrow and sets UI_MOD_SHIFT. Both should extend the selection. */
static int
key_breaks_undo(long k, int ctrl)
{
    if (k == UI_KEY_CONTROL_LEFT || k == UI_KEY_CONTROL_RIGHT) {
        return 1;
    }
    if (ctrl && (k == UI_KEY_LEFT || k == UI_KEY_RIGHT)) {
        return 1;
    }
    switch (k) {
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
    case UI_KEY_UP:
    case UI_KEY_DOWN:
    case UI_KEY_HOME:
    case UI_KEY_END:
    case UI_KEY_PAGE_UP:
    case UI_KEY_PAGE_DOWN:
        return 1;
    default:
        return 0;
    }
}

static long
nav_key(long k, int *extend)
{
    switch (k) {
    case UI_KEY_SHIFT_LEFT:
        *extend = 1;
        return UI_KEY_LEFT;
    case UI_KEY_SHIFT_RIGHT:
        *extend = 1;
        return UI_KEY_RIGHT;
    case UI_KEY_SHIFT_UP:
        *extend = 1;
        return UI_KEY_UP;
    case UI_KEY_SHIFT_DOWN:
        *extend = 1;
        return UI_KEY_DOWN;
    case UI_KEY_SHIFT_HOME:
        *extend = 1;
        return UI_KEY_HOME;
    case UI_KEY_SHIFT_END:
        *extend = 1;
        return UI_KEY_END;
    case UI_KEY_SHIFT_PAGE_UP:
        *extend = 1;
        return UI_KEY_PAGE_UP;
    case UI_KEY_SHIFT_PAGE_DOWN:
        *extend = 1;
        return UI_KEY_PAGE_DOWN;
    default:
        return k;
    }
}

static void
set_caret(EditorDoc *d, unsigned idx, int extend)
{
    if (idx > d->text.len) {
        idx = d->text.len;
    }
    d->text.caret = idx;
    d->text.caret_end = 0;
    if (extend) {
        d->text.sel_b = idx;
    } else {
        d->text.sel_a = d->text.sel_b = idx;
    }
}

static void
move_caret(EditorDoc *d, UiWindow *w, int dcol, int drow, int extend)
{
    int col, row, nl;
    unsigned start, end, linelen, idx;
    EdSnap snap;
    if (d->text.nlines < 1 || d->text.lines == NULL) {
        return;
    }
    ed_snap(d, w, &snap);
    editor_buffer_caret_position(&d->text, &col, &row);
    col += dcol;
    row += drow;
    if (row < 0) {
        row = 0;
    }
    if (row >= d->text.nlines) {
        row = d->text.nlines - 1;
    }
    if (col < 0) {
        col = 0;
    }
    start = d->text.lines[row];
    end = (row + 1 < d->text.nlines) ? d->text.lines[row + 1] : d->text.len;
    nl = (end > start && d->text.buf[end - 1] == '\n');
    linelen = end - start;
    if (nl) {
        linelen--;
    }
    if ((unsigned)col > linelen) {
        col = (int)linelen;
    }
    idx = start + (unsigned)col;
    d->text.caret = idx;
    d->text.caret_end = 0;
    if (!nl && row + 1 < d->text.nlines && (unsigned)col == (end - start)) {
        d->text.caret_end = 1;
    }
    if (extend) {
        d->text.sel_b = idx;
    } else {
        d->text.sel_a = d->text.sel_b = idx;
    }
    editor_scroll_to_caret(d, w);
    editor_damage(d, w, &snap, 0);
}

void
editor_key(EditorDoc *d, UiWindow *w, const UiInputEvent *ev)
{
    long k;
    int extend, ctrl;
    char ch[8];
    unsigned lo, hi;
    EdSnap snap;
    if (d == NULL) {
        return;
    }
    ed_snap(d, w, &snap);
    k = ev->key;
    extend = (ev->modifiers & UI_MOD_SHIFT) ? 1 : 0;
    ctrl = (ev->modifiers & UI_MOD_CTRL) ? 1 : 0;
    /* Special keys (arrows, Home, End, Page Up/Down, Delete) use
     * zero text bytes. UTF-8 text uses 2..4 bytes. */
    if (ev->key_bytes > 1) {
        return;
    }
    k = nav_key(k, &extend);
    if (key_breaks_undo(k, ctrl)) {
        editor_buffer_undo_break(&d->text);
    }
    /* Linux reports Ctrl+Left as UI_KEY_CONTROL_LEFT. DOS does too, and
     * sets UI_MOD_CTRL. Ctrl+Shift keeps that key and sets UI_MOD_SHIFT.
     * A BIOS that sends the plain arrow with UI_MOD_CTRL is covered too. */
    if (k == UI_KEY_CONTROL_LEFT || (ctrl && k == UI_KEY_LEFT)) {
        set_caret(d, editor_buffer_word_prev(&d->text, d->text.caret), extend);
        editor_scroll_to_caret(d, w);
        editor_damage(d, w, &snap, 0);
        return;
    }
    if (k == UI_KEY_CONTROL_RIGHT || (ctrl && k == UI_KEY_RIGHT)) {
        set_caret(d, editor_buffer_word_next(&d->text, d->text.caret), extend);
        editor_scroll_to_caret(d, w);
        editor_damage(d, w, &snap, 0);
        return;
    }
    if (k == UI_KEY_LEFT) {
        if (d->text.caret > 0) {
            set_caret(d, d->text.caret - 1, extend);
        } else {
            set_caret(d, d->text.caret, extend);
        }
        editor_scroll_to_caret(d, w);
        editor_damage(d, w, &snap, 0);
        return;
    }
    if (k == UI_KEY_RIGHT) {
        if (d->text.caret < d->text.len) {
            set_caret(d, d->text.caret + 1, extend);
        } else {
            set_caret(d, d->text.caret, extend);
        }
        editor_scroll_to_caret(d, w);
        editor_damage(d, w, &snap, 0);
        return;
    }
    if (k == UI_KEY_UP) {
        move_caret(d, w, 0, -1, extend);
        return;
    }
    if (k == UI_KEY_DOWN) {
        move_caret(d, w, 0, 1, extend);
        return;
    }
    if (k == UI_KEY_HOME) {
        int col, row;
        if (d->text.nlines < 1 || d->text.lines == NULL) {
            return;
        }
        editor_buffer_caret_position(&d->text, &col, &row);
        set_caret(d, d->text.lines[row], extend);
        editor_scroll_to_caret(d, w);
        editor_damage(d, w, &snap, 0);
        return;
    }
    if (k == UI_KEY_END) {
        int col, row, nl;
        unsigned start, end;
        if (d->text.nlines < 1 || d->text.lines == NULL) {
            return;
        }
        editor_buffer_caret_position(&d->text, &col, &row);
        start = d->text.lines[row];
        end = (row + 1 < d->text.nlines) ? d->text.lines[row + 1] : d->text.len;
        nl = (end > start && d->text.buf[end - 1] == '\n');
        if (nl) {
            d->text.caret = end - 1;
            d->text.caret_end = 0;
        } else if (row + 1 < d->text.nlines) {
            d->text.caret = end;
            d->text.caret_end = 1;
        } else {
            d->text.caret = end;
            d->text.caret_end = 0;
        }
        if (extend) {
            d->text.sel_b = d->text.caret;
        } else {
            d->text.sel_a = d->text.sel_b = d->text.caret;
        }
        editor_scroll_to_caret(d, w);
        editor_damage(d, w, &snap, 0);
        return;
    }
    if (k == UI_KEY_PAGE_UP) {
        int cx, cy, cw, vh, rows;
        editor_text_rect(w, &cx, &cy, &cw, &vh);
        rows = vh / ED_CHH;
        if (rows < 1) {
            rows = 1;
        }
        move_caret(d, w, 0, -rows, extend);
        return;
    }
    if (k == UI_KEY_PAGE_DOWN) {
        int cx, cy, cw, vh, rows;
        editor_text_rect(w, &cx, &cy, &cw, &vh);
        rows = vh / ED_CHH;
        if (rows < 1) {
            rows = 1;
        }
        move_caret(d, w, 0, rows, extend);
        return;
    }
    if (d->text.readonly) {
        return;
    }
    if (k == UI_KEY_BACKSPACE) {
        lo = editor_buffer_sel_lo(&d->text);
        hi = editor_buffer_sel_hi(&d->text);
        if (hi > lo) {
            editor_buffer_delete_range(&d->text, lo, hi);
        } else if (d->text.caret > 0) {
            editor_buffer_delete_range(&d->text, d->text.caret - 1, d->text.caret);
        } else {
            return;
        }
        editor_damage(d, w, &snap, 1);
        return;
    }
    if (k == UI_KEY_DELETE || k == UI_KEY_CONTROL_BACKSPACE) {
        lo = editor_buffer_sel_lo(&d->text);
        hi = editor_buffer_sel_hi(&d->text);
        if (hi > lo) {
            editor_buffer_delete_range(&d->text, lo, hi);
        } else if (d->text.caret < d->text.len) {
            editor_buffer_delete_range(&d->text, d->text.caret, d->text.caret + 1);
        } else {
            return;
        }
        editor_damage(d, w, &snap, 1);
        return;
    }
    if (k == UI_KEY_RETURN || k == '\n' || k == '\r') {
        editor_buffer_insert(&d->text, "\n", 1);
        editor_damage(d, w, &snap, 1);
        return;
    }
    if (k == '\t' || k == UI_KEY_CONTROL_I) {
        editor_buffer_insert(&d->text, "    ", 4);
        editor_damage(d, w, &snap, 1);
        return;
    }
    if (k >= 0x20 && k <= 0x7E) {
        ch[0] = (char)k;
        editor_buffer_insert(&d->text, ch, 1);
        editor_damage(d, w, &snap, 1);
        return;
    }
    if (k >= 0x80 && k <= 0xFF) {
        ch[0] = (char)k;
        editor_buffer_insert(&d->text, ch, 1);
        editor_damage(d, w, &snap, 1);
        return;
    }
}

void
editor_copy(EditorDoc *d)
{
    unsigned lo, hi;
    if (d == NULL) {
        return;
    }
    lo = editor_buffer_sel_lo(&d->text);
    hi = editor_buffer_sel_hi(&d->text);
    if (hi <= lo) {
        plat_beep();
        return;
    }
    plat_clip_put(d->text.buf + lo, (int)(hi - lo));
}

void
editor_cut(EditorDoc *d)
{
    unsigned lo, hi;
    EdSnap snap;
    if (d == NULL || d->text.readonly) {
        plat_beep();
        return;
    }
    lo = editor_buffer_sel_lo(&d->text);
    hi = editor_buffer_sel_hi(&d->text);
    if (hi <= lo) {
        plat_beep();
        return;
    }
    ed_snap(d, NULL, &snap);
    editor_buffer_undo_break(&d->text);
    plat_clip_put(d->text.buf + lo, (int)(hi - lo));
    editor_buffer_delete_range(&d->text, lo, hi);
    editor_damage(d, NULL, &snap, 1);
}

void
editor_paste(EditorDoc *d)
{
    char tmp[32000];
    int n, i, o;
    EdSnap snap;
    if (d == NULL || d->text.readonly) {
        plat_beep();
        return;
    }
    n = plat_clip_get(tmp, (int)sizeof(tmp) - 1);
    if (n <= 0) {
        plat_beep();
        return;
    }
    o = 0;
    for (i = 0; i < n; i++) {
        if (tmp[i] == '\0') {
            continue;
        }
        tmp[o++] = tmp[i];
    }
    if (o <= 0) {
        return;
    }
    ed_snap(d, NULL, &snap);
    editor_buffer_undo_break(&d->text);
    editor_buffer_insert(&d->text, tmp, (unsigned)o);
    editor_buffer_undo_break(&d->text);
    editor_damage(d, NULL, &snap, 1);
}

void
editor_select_all(EditorDoc *d)
{
    EdSnap snap;
    if (d == NULL) {
        return;
    }
    ed_snap(d, NULL, &snap);
    editor_buffer_undo_break(&d->text);
    d->text.sel_a = 0;
    d->text.sel_b = d->text.len;
    d->text.caret = d->text.len;
    d->text.caret_end = 0;
    editor_damage(d, NULL, &snap, 0);
}

void
editor_clear(EditorDoc *d)
{
    unsigned lo, hi;
    EdSnap snap;
    if (d == NULL || d->text.readonly) {
        plat_beep();
        return;
    }
    lo = editor_buffer_sel_lo(&d->text);
    hi = editor_buffer_sel_hi(&d->text);
    if (hi <= lo) {
        plat_beep();
        return;
    }
    ed_snap(d, NULL, &snap);
    editor_buffer_undo_break(&d->text);
    editor_buffer_delete_range(&d->text, lo, hi);
    editor_damage(d, NULL, &snap, 1);
}

static void
edit_history(EditorDoc *d, int redo)
{
    UiWindow *w;
    EdSnap snap;
    int ok;

    if (d == NULL) {
        plat_beep();
        return;
    }
    if (redo) {
        ok = editor_buffer_can_redo(&d->text);
    } else {
        ok = editor_buffer_can_undo(&d->text);
    }
    if (!ok) {
        plat_beep();
        return;
    }
    w = win_for_doc(d);
    ed_snap(d, w, &snap);
    if (redo) {
        ok = editor_buffer_redo(&d->text);
    } else {
        ok = editor_buffer_undo(&d->text);
    }
    if (!ok) {
        plat_beep();
        return;
    }
    editor_damage(d, w, &snap, 1);
}

void
editor_undo(EditorDoc *d)
{
    edit_history(d, 0);
}

void
editor_redo(EditorDoc *d)
{
    edit_history(d, 1);
}

int
editor_can_undo(void)
{
    EditorDoc *d;

    d = editor_front();
    return d != NULL && editor_buffer_can_undo(&d->text);
}

int
editor_can_redo(void)
{
    EditorDoc *d;

    d = editor_front();
    return d != NULL && editor_buffer_can_redo(&d->text);
}
