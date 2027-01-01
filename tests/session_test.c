#include "shell/window.h"
#include <assert.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>
#include <strings.h>
#include "../src/shell/session.c"

static UiState test_ui;
static struct _GR_driverInfo driver;
static struct _GR_videoMode mode;
const struct _GR_driverInfo *const GrDriverInfo = &driver;
static char test_root[] = "/tmp/finder-session-XXXXXX";
static FolderView folder;
static FolderModel listing;
static EditorDoc document;
static struct {
    char path[UI_PATH_N];
    int scale;
} picture;
static int depth = 8, open_count, missing, failed_open, unavailable_logs;
static const char *forbid_exists;
static char opened[UI_MAX_WINDOWS][UI_PATH_N];
static char last_log[1024];
static unsigned long clock_now;

int
ui_screen_width(void)
{
    return mode.width;
}

int
ui_screen_height(void)
{
    return mode.height;
}

UiState *
ui_get(void)
{
    return &test_ui;
}
void
ui_zoom_open(int x, int y, int w, int h)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
}
void
ui_zoom_cancel(void)
{
}
void
ui_zoom_suppress(int on)
{
    (void)on;
}
void
ui_zoom_store(UiWindow *w)
{
    (void)w;
}
void
ui_mark_dirty(void)
{
    test_ui.dirty = 1;
}
void
ui_invalidate_window(const UiWindow *w)
{
    (void)w;
}
static int expected_window_errors;
void
ui_error(const char *text)
{
    assert(strcmp(text, "Too many windows to open.") == 0);
    assert(expected_window_errors > 0);
    expected_window_errors--;
}
void
app_sync_menus(void)
{
}
int
finder_screen_bpp(void)
{
    return depth;
}
int
plat_pathcasecmp(const char *a, const char *b)
{
    return strcasecmp(a, b);
}
unsigned long
plat_msec(void)
{
    return ++clock_now;
}
void
plat_log(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vsnprintf(last_log, sizeof(last_log), fmt, args);
    va_end(args);
}
void
plat_log_step(unsigned long started, const char *fmt, ...)
{
    va_list args;
    assert(started > 0 && started <= plat_msec());
    va_start(args, fmt);
    vsnprintf(last_log, sizeof(last_log), fmt, args);
    va_end(args);
    if (strstr(last_log, "app unavailable") != NULL) {
        unavailable_logs++;
    }
}
int
plat_install_dir(char *out, int n)
{
    snprintf(out, (size_t)n, "C:/APP");
    return 0;
}
int
plat_host_path(const char *path, char *out, int n)
{
    assert(strncmp(path, "C:/APP/", 7) == 0);
    snprintf(out, (size_t)n, "%s/%s", test_root, path + 7);
    return 0;
}
int
fs_exists(const char *path)
{
    assert(test_ui.hold_frames);
    assert(forbid_exists == NULL || strcmp(path, forbid_exists) != 0);
    return !(missing && strstr(path, "NOTE.TXT"));
}
int
fs_is_dir(const char *path)
{
    return strcmp(path, "C:/FOLDER") == 0;
}
int
fs_zip_is_file(const char *path)
{
    (void)path;
    return 0;
}
int
fs_zip_is_inside(const char *path)
{
    return strstr(path, ".ZIP/") != NULL;
}
void
folder_state_sort(FolderView *m)
{
    assert(m->view == 1 && m->sort == 2 && m->sort_dir == 1);
}
int
app_catalog_id_valid(const char *id)
{
    size_t n = strlen(id);

    return n > 4 && n < APP_ID_N && !strcmp(id + n - 4, ".APP");
}

int
app_module_capture_document(int slot, char *id, char *path, char *state)
{
    UiWindow *w = &test_ui.windows[slot];
    unsigned caret;

    if (w->kind == UI_WK_PICTURE) {
        strcpy(id, "PICTURE.APP");
        strcpy(path, picture.path);
        snprintf(state, APP_SESSION_STATE_N, "1 %d", picture.scale);
        return 1;
    }
    if (editor_window_state(w, path, UI_PATH_N, &caret)) {
        strcpy(id, "EDITOR.APP");
        snprintf(state, APP_SESSION_STATE_N, "1 %u", caret);
        return 1;
    }
    return 0;
}

static int
open_window(const char *path, UiWindowKind kind, void *model)
{
    int idx;
    assert(test_ui.hold_frames || path[0] == '@');
    snprintf(opened[open_count++], UI_PATH_N, "%s", path);
    if (failed_open && kind == UI_WK_DOCUMENT) return -1;
    idx = app_window_create(kind, "test", 10, 40, 300, 200);
    assert(idx >= 0);
    test_ui.windows[idx].model = model;
    return idx;
}
int
app_open_folder(const char *path, int x, int y)
{
    (void)x;
    (void)y;
    return open_window(path, UI_WK_FOLDER, &folder);
}
int
app_module_open_saved_document(const char *id, const char *path, const char *state)
{
    if (!strcmp(id, "PICTURE.APP")) {
        assert(strcmp(path, "C:/PICS.ZIP/G4.TIF") == 0);
        return depth >= 8 && fs_exists(path)
                   ? open_window(path, UI_WK_PICTURE, &picture)
                   : -1;
    }
    if (!strcmp(id, "EDITOR.APP")) {
        return fs_exists(path) ? open_window(path, UI_WK_DOCUMENT, &document) : -1;
    }
    if (!strcmp(id, "VIEWER.APP")) {
        assert(!strcmp(path, "C:/OLD.EXE") && !strcmp(state, "1 2 0 42"));
        return open_window(path, UI_WK_TEXT, &document);
    }
    if (!strcmp(id, "OTHER.APP") && !strcmp(state, "private data")) {
        return open_window(path, UI_WK_TEXT, &document);
    }
    return -1;
}

void
app_module_restore_document(int slot, const char *state)
{
    unsigned value;

    if (test_ui.windows[slot].kind == UI_WK_TEXT) {
        assert(!strcmp(state, "private data") || !strcmp(state, "1 2 0 42"));
        return;
    }
    assert(sscanf(state, "1 %u", &value) == 1);
    if (test_ui.windows[slot].kind == UI_WK_PICTURE) {
        picture.scale = (int)value;
    } else {
        editor_restore_caret(&test_ui.windows[slot], value);
    }
}

static void
clear_ui(void)
{
    memset(&test_ui, 0, sizeof(test_ui));
    test_ui.active_win = -1;
    open_count = 0;
}
static void
seed_windows(void)
{
    UiWindow *w;
    clear_ui();
    folder.data = &listing;
    folder.path = listing.path;
    strcpy(folder.path, "C:/FOLDER");
    folder.view = 1;
    folder.sort = 2;
    folder.sort_dir = 1;
    strcpy(document.path, "C:/NOTE.TXT");
    document.untitled = 0;
    strcpy(picture.path, "C:/PICS.ZIP/G4.TIF");
    picture.scale = PIC_ZOOM_FIT;
    /* Slot order differs from stacking order; picture, folder, document. */
    w = &test_ui.windows[0];
    w->kind = UI_WK_FOLDER;
    w->model = &folder;
    w->z = 8;
    w = &test_ui.windows[1];
    w->kind = UI_WK_DOCUMENT;
    w->model = &document;
    w->z = 12;
    w = &test_ui.windows[2];
    w->kind = UI_WK_PICTURE;
    w->model = &picture;
    w->z = 3;
    for (open_count = 0; open_count < 3; open_count++) {
        w = &test_ui.windows[open_count];
        w->in_use = 1;
        w->x = 900;
        w->y = 700;
        w->w = 500;
        w->h = 300;
    }
    test_ui.windows[3].in_use = 1;
    test_ui.windows[3].kind = UI_WK_DIALOG;
    test_ui.windows[3].model = &folder;
    test_ui.windows[3].z = 30;
    test_ui.windows[4].in_use = 1;
    test_ui.windows[4].kind = UI_WK_TEXT;
    test_ui.windows[4].model = &document;
    test_ui.windows[4].z = 31;
    test_ui.active_win = 1;
}
static void
assert_restored(int count)
{
    int i;
    assert(open_count == count && !test_ui.hold_frames);
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        UiWindow *w;
        w = &test_ui.windows[i];
        if (!w->in_use) continue;
        assert(w->x >= 0 && w->y >= UI_MENUBAR_H);
        assert(w->x + w->w <= 640 && w->y + w->h <= 480);
        assert(w->w == 500 && w->h == 300);
    }
}
static int remote_asks[3];

static unsigned long
remote_id(const char *path)
{
    if (strncmp(path, "@1:/", 4) == 0) return 1;
    if (strncmp(path, "@2:/", 4) == 0) return 2;
    return 0;
}

static int
transient_picture(const char *path)
{
    return strcmp(path, "C:/PICS.ZIP/G4.TIF") == 0;
}

static int
remote_restore(const char *path, int ask, int x, int y)
{
    unsigned long id;

    assert(!test_ui.hold_frames);
    id = remote_id(path);
    assert(id > 0 && id <= 2 && x == 30 && y == 50);
    assert(ask == (remote_asks[id] == 0));
    if (ask) {
        remote_asks[id]++;
    }
    if (id == 2) return -1;
    return open_window(path, UI_WK_FOLDER, &folder);
}

static void
test_remote_restore(const char *host)
{
    static const char *const paths[] = {"@1:/", "@2:/", "@1:/remote", "@2:/other"};
    const char *position;
    FILE *fp;
    int i;

    clear_ui();
    fp = fopen(host, "w");
    assert(fp);
    fputs("FINDER.WIN 1\nremember=1\ndesktop=0\n", fp);
    position = "30\t50\t500\t300\t1\t2\t1\t0\t0\t0\t0\t0\t0\t0";
    for (i = 0; i < 4; i++) {
        fprintf(fp, "window=R\t%s\t%s\n", position, paths[i]);
    }
    assert(fclose(fp) == 0);
    session_remote_handler(remote_id, remote_restore);
    session_load();
    assert(session_has_remote_windows());
    session_restore();
    assert_restored(2);
    assert(!strcmp(opened[0], paths[0]) && !strcmp(opened[1], paths[2]));
    assert(remote_asks[1] == 1 && remote_asks[2] == 1);
}

int
main(void)
{
    char host[PLAT_PATH_N], temp[PLAT_PATH_N], line[SESSION_LINE_N];
    FILE *fp;
    int i;
    assert(mkdtemp(test_root));
    driver.curmode = &mode;
    mode.width = 640;
    mode.height = 480;
    assert(session_host("FINDER.WIN", host) == 0);
    session_load();
    assert(!session_enabled());
    seed_windows();
    assert(session_save_enabled(0) == 0 && session_save_windows() == 0);
    assert(access(host, F_OK) != 0); /* Default-off quit writes nothing. */
    /* A launch snapshot ignores remember=off, restores BAT as text, and
     * leaves the regular session file and preference untouched. */
    snprintf(temp, sizeof(temp), "%s/RUN", test_root);
    assert(mkdir(temp, 0700) == 0);
    strcpy(document.path, "C:/START.BAT");
    document.text.len = 100;
    document.text.caret = 42;
    test_ui.windows[1].scroll_y = 80;
    assert(session_save_run(temp) == 0 && !session_enabled());
    assert(access(host, F_OK) != 0);
    folder.view = folder.sort = folder.sort_dir = 0;
    clear_ui();
    session_load_run(temp);
    session_restore();
    assert(folder.view == 1 && folder.sort == 2 && folder.sort_dir == 1);
    assert(folder.initial_view == 1 && folder.initial_sort == 2
           && folder.initial_sort_dir == 1);
    assert(!session_enabled() && open_count == 3);
    assert(!strcmp(opened[2], "C:/START.BAT") && document.text.caret == 42);
    assert(test_ui.windows[2].scroll_y == 80 && document.scroll_y == 80);
    snprintf(line, sizeof(line), "%s/RUN/FINDER.WIN", test_root);
    assert(unlink(line) == 0 && rmdir(temp) == 0);
    seed_windows();
    assert(session_save_enabled(1) == 0);
    assert(session_save_windows() == 0);
    assert(g_count == 3 && g_windows[0].kind == 'A' && g_windows[2].kind == 'A');
    assert(strstr(last_log, "result=ok count=3 error=0"));
    session_load();
    assert(session_enabled() && g_count == 3);
    assert(strcmp(g_windows[0].app_id, "PICTURE.APP") == 0);
    assert(strcmp(g_windows[2].app_id, "EDITOR.APP") == 0);
    folder.view = folder.sort = folder.sort_dir = 0;
    picture.scale = PIC_ZOOM_FULL;
    clear_ui();
    session_restore();
    assert_restored(3);
    assert(strcmp(opened[0], "C:/PICS.ZIP/G4.TIF") == 0);
    assert(strcmp(opened[1], "C:/FOLDER") == 0);
    assert(strcmp(opened[2], "C:/NOTE.TXT") == 0);
    assert(picture.scale == PIC_ZOOM_FIT && test_ui.active_win == 2);
    assert(folder.view == 0 && folder.sort == 0 && folder.sort_dir == 0);
    folder.view = 1;
    folder.sort = 3;
    folder.sort_dir = 0;
    clear_ui();
    session_restore();
    assert_restored(3);
    assert(folder.view == 1 && folder.sort == 3 && folder.sort_dir == 0);
    /* Lower depth skips pictures before even querying their path. */
    depth = 4;
    clear_ui();
    session_restore();
    assert_restored(2);
    assert(strcmp(opened[0], "C:/FOLDER") == 0);
    depth = 8;
    missing = 1;
    clear_ui();
    session_restore();
    assert_restored(2);
    missing = 0;
    failed_open = 1;
    clear_ui();
    session_restore();
    assert(open_count == 3 && ui_count_kind(UI_WK_DOCUMENT) == 0);
    assert(!test_ui.hold_frames);
    failed_open = 0;
    /* Desktop focus survives even though a window is topmost. */
    seed_windows();
    test_ui.active_win = -1;
    test_ui.windows[0].zoomed = 1;
    test_ui.windows[0].rest_x = 10;
    test_ui.windows[0].rest_y = 40;
    test_ui.windows[0].rest_w = 500;
    test_ui.windows[0].rest_h = 300;
    assert(session_save_windows() == 0);
    clear_ui();
    session_load();
    session_restore();
    assert(test_ui.active_win == -1 && test_ui.windows[1].zoomed);
    assert(test_ui.windows[1].w == 636 && test_ui.windows[1].rest_w == 500);
    /* Disabling persists immediately; quit and startup leave the list unused. */
    assert(session_save_enabled(0) == 0);
    session_load();
    assert(!session_enabled());
    clear_ui();
    session_restore();
    assert(open_count == 0);
    assert(session_save_windows() == 0);
    /* Failed settings writes preserve the saved choice and file. */
    assert(session_host("FINDER.WNT", temp) == 0);
    assert(mkdir(temp, 0700) == 0);
    assert(session_save_enabled(1) != 0 && !session_enabled());
    assert(strstr(last_log, "result=failed") && strstr(last_log, "error="));
    assert(rmdir(temp) == 0);
    session_load();
    assert(!session_enabled());
    /* Each quit replaces the list; unnamed documents and closed windows
     * must not survive through the previous session's records. */
    assert(session_save_enabled(1) == 0);
    seed_windows();
    document.untitled = 1;
    assert(session_save_windows() == 0 && g_count == 2);
    session_transient_paths(transient_picture);
    assert(session_save_windows() == 0 && g_count == 1 && g_windows[0].kind == 'F');
    session_transient_paths(NULL);
    clear_ui();
    assert(session_save_windows() == 0);
    session_load();
    assert(session_enabled() && g_count == 0);
    session_restore();
    assert(open_count == 0 && test_ui.active_win == -1);
    /* Corrupt, oversized, incomplete, and unknown records are ignored. */
    fp = fopen(host, "w");
    assert(fp);
    fputs("FINDER.WIN 1\nremember=1\n", fp);
    fputs("window=D\t999999999999999999999999999999999999999\t0\n", fp);
    fputs("window=X\t0\nwindow=\n", fp);
    for (i = 0; i < 700; i++) {
        fputc('x', fp);
    }
    fputs("\n", fp);
    assert(fclose(fp) == 0);
    session_load();
    assert(session_enabled() && g_count == 0);
    fp = fopen(host, "w");
    assert(fp);
    fputs("FINDER.WIN 99\nremember=1\n", fp);
    fclose(fp);
    session_load();
    assert(!session_enabled() && g_count == 0);
    test_remote_restore(host);
    /* A legacy picture line has no app id and still opens Picture Viewer. */
    fp = fopen(host, "w");
    assert(fp);
    fputs("FINDER.WIN 1\nremember=1\ndesktop=0\n", fp);
    fputs(
        "window=P\t10\t40\t200\t150\t0\t0\t0\t1\t0\t0\t0\t0\t0\t0\tC:/PICS.ZIP/G4.TIF\n",
        fp);
    assert(fclose(fp) == 0);
    depth = 8;
    unavailable_logs = 0;
    clear_ui();
    session_load();
    assert(session_enabled() && g_count == 1 && g_windows[0].app_id[0] == '\0');
    session_restore();
    assert(open_count == 1);
    assert(strcmp(opened[0], "C:/PICS.ZIP/G4.TIF") == 0);
    assert(unavailable_logs == 0);
    /* An unknown app is logged and skipped before the file is queried. */
    fp = fopen(host, "w");
    assert(fp);
    fputs("FINDER.WIN 1\nremember=1\ndesktop=0\n", fp);
    fputs(
        "window=P\t10\t40\t200\t150\t0\t0\t0\t1\t0\t0\t0\t0\t0\t0\tC:/PICS.ZIP/G4.TIF\n",
        fp);
    fputs("app=OTHER.APP\n", fp);
    assert(fclose(fp) == 0);
    unavailable_logs = 0;
    clear_ui();
    session_load();
    assert(strcmp(g_windows[0].app_id, "OTHER.APP") == 0);
    session_restore();
    assert(open_count == 0 && unavailable_logs == 1);
    /* A legacy document line has no app id and still opens the editor. */
    fp = fopen(host, "w");
    assert(fp);
    fputs("FINDER.WIN 1\nremember=1\ndesktop=0\n", fp);
    fputs("window=D\t10\t40\t200\t150\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\tC:/NOTE.TXT\n",
          fp);
    assert(fclose(fp) == 0);
    unavailable_logs = 0;
    clear_ui();
    session_load();
    assert(session_enabled() && g_count == 1 && g_windows[0].app_id[0] == '\0');
    session_restore();
    assert(open_count == 1 && strcmp(opened[0], "C:/NOTE.TXT") == 0);
    assert(unavailable_logs == 0);
    /* An unknown document app is logged and skipped before the file is queried. */
    fp = fopen(host, "w");
    assert(fp);
    fputs("FINDER.WIN 1\nremember=1\ndesktop=0\n", fp);
    fputs("window=D\t10\t40\t200\t150\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\tC:/SKIP.TXT\n",
          fp);
    fputs("app=OTHER.APP\n", fp);
    assert(fclose(fp) == 0);
    unavailable_logs = 0;
    forbid_exists = "C:/SKIP.TXT";
    clear_ui();
    session_load();
    assert(strcmp(g_windows[0].app_id, "OTHER.APP") == 0);
    session_restore();
    assert(open_count == 0 && unavailable_logs == 1);
    forbid_exists = NULL;
    fp = fopen(host, "w");
    assert(fp);
    fputs("FINDER.WIN 1\nremember=1\n", fp);
    fputs("window=A\t10\t40\t200\t150\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\tC:/OTHER.TXT\n",
          fp);
    fputs("app=OTHER.APP\nstate=private data\n", fp);
    assert(fclose(fp) == 0);
    clear_ui();
    session_load();
    session_restore();
    assert(open_count == 1 && test_ui.windows[0].kind == UI_WK_TEXT);
    fp = fopen(host, "w");
    assert(fp);
    fputs("FINDER.WIN 1\nremember=1\n", fp);
    fputs("window=V\t10\t40\t200\t150\t2\t0\t0\t0\t0\t0\t0\t0\t0\t0\tC:/OLD.EXE\n", fp);
    fputs("position=16 0 42\n", fp);
    assert(fclose(fp) == 0);
    clear_ui();
    session_load();
    session_restore();
    assert(open_count == 1 && test_ui.windows[0].scroll_x == 16);
    /* No paths or window data leak into the ordinary INI. */
    assert(session_host("FINDER.INI", line) == 0 && access(line, F_OK) != 0);
    assert(unlink(host) == 0 && rmdir(test_root) == 0);
    clear_ui();
    assert(APP_MAX_FOLDER_WINDOWS == 16 && UI_MAX_WINDOWS == 32);
    for (i = 0; i < APP_MAX_FOLDER_WINDOWS; i++) {
        assert(app_window_create(UI_WK_FOLDER, "Folder", 10, 40, 300, 200) == i);
        assert(test_ui.windows[i].has_info && test_ui.windows[i].has_scroll);
    }
    expected_window_errors = 1;
    assert(app_window_create(UI_WK_FOLDER, "Extra folder", 10, 40, 300, 200) == -1);
    assert(expected_window_errors == 0);
    for (i = APP_MAX_FOLDER_WINDOWS; i < UI_MAX_WINDOWS; i++) {
        assert(app_window_create(UI_WK_DOCUMENT, "Document", 10, 40, 300, 200) == i);
        assert(test_ui.windows[i].content_cursor == UI_CUR_IBEAM);
    }
    expected_window_errors = 1;
    assert(app_window_create(UI_WK_DOCUMENT, "Full", 10, 40, 300, 200) == -1);
    assert(expected_window_errors == 0);
    puts("session_test ok");
    return 0;
}
