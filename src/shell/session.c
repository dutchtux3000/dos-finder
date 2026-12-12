#include "shell/window.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "shell/session.h"
#include "ui/finderui.h"
#include "shell/app.h"
#include "shell/prefs.h"
#include "apps/editor/editor.h"
#include "apps/picture/picture.h"
#include "platform/plat.h"

#define SESSION_LINE_N 512
#define SESSION_VALUES 14

typedef struct {
    char kind;
    char path[UI_PATH_N];
    int x, y, w, h;
    int view, sort, dir, scale;
    int zoomed, rx, ry, rw, rh;
    int active;
    int scroll_x, scroll_y;
    unsigned caret;
    char app_id[APP_ID_N];
} SavedWindow;

static int g_enabled;
static int g_desktop;
static int g_count;
static SavedWindow g_windows[UI_MAX_WINDOWS];
static const char *g_run_dir;
static int g_run_restore;
static unsigned long (*g_remote_id)(const char *);
static int (*g_remote_restore)(const char *, int, int, int);
static int (*g_is_transient)(const char *);

void
session_transient_paths(int (*is_transient)(const char *))
{
    g_is_transient = is_transient;
}

void
session_remote_handler(unsigned long (*path_id)(const char *),
                       int (*restore)(const char *, int, int, int))
{
    g_remote_id = path_id;
    g_remote_restore = restore;
}

int
session_has_remote_windows(void)
{
    int i;

    for (i = 0; i < g_count; i++) {
        if (g_windows[i].kind == 'R') return 1;
    }
    return 0;
}

static int
session_host(const char *name, char *host)
{
    char dir[PLAT_PATH_N], path[PLAT_PATH_N];

    if (g_run_dir != NULL) {
        return snprintf(host, PLAT_PATH_N, "%s/%s", g_run_dir, name) >= PLAT_PATH_N ? -1
                                                                                    : 0;
    }

    if (plat_install_dir(dir, sizeof(dir)) != 0
        || fs_join(path, sizeof(path), dir, name) != 0) {
        return -1;
    }
    return plat_host_path(path, host, PLAT_PATH_N);
}

static void
log_result(unsigned long started, const char *op, const char *path, int error,
           int count)
{
    plat_log_step(started, "windows %s %s: result=%s count=%d error=%d (%s)", op, path,
                  error ? "failed" : "ok", count, error,
                  error ? strerror(error) : "none");
}

static int
valid_path(const char *path)
{
    return path[0] != '\0' && path[1] == ':'
           && ((path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z'))
           && (path[2] == '/' || path[2] == '\\') && strlen(path) < UI_PATH_N
           && strpbrk(path, "\r\n\t") == NULL;
}

static int
parse_position(const char *s, SavedWindow *out)
{
    long v[3];
    char *end;
    int i;

    for (i = 0; i < 3; i++) {
        errno = 0;
        v[i] = strtol(s, &end, 10);
        if (s == end || errno == ERANGE || v[i] < 0
            || v[i] > (i == 2 ? (long)ED_MAX_BYTES : 10000000L)
            || (i < 2 ? *end != ' ' : *end != '\0')) {
            return 0;
        }
        s = end + (i < 2 ? 1 : 0);
    }
    out->scroll_x = (int)v[0];
    out->scroll_y = (int)v[1];
    out->caret = (unsigned)v[2];
    return 1;
}

static int
valid_app_id(const char *s)
{
    int n, i;
    char c;

    if (s == NULL || s[0] == '\0') return 0;
    n = (int)strlen(s);
    if (n >= APP_ID_N) return 0;
    for (i = 0; i < n; i++) {
        c = s[i];
        if (c >= 'A' && c <= 'Z') continue;
        if (c >= '0' && c <= '9') continue;
        if (c == '.' || c == '_') continue;
        return 0;
    }
    return 1;
}

static int
parse_window(char *s, SavedWindow *out)
{
    int v[SESSION_VALUES], i;
    long n;
    char *end;

    memset(out, 0, sizeof(*out));
    out->kind = *s++;
    if ((out->kind != 'F' && out->kind != 'D' && out->kind != 'P' && out->kind != 'R')
        || *s++ != '\t') {
        return 0;
    }
    for (i = 0; i < SESSION_VALUES; i++) {
        errno = 0;
        n = strtol(s, &end, 10);
        if (s == end || *end != '\t' || errno == ERANGE || n < -32768L || n > 32767L) {
            return 0;
        }
        v[i] = (int)n;
        s = end + 1;
    }
    if (!(out->kind == 'R' ? *s == '@' && strlen(s) < UI_PATH_N && !strpbrk(s, "\r\n\t")
                           : valid_path(s))
        || v[2] < 1 || v[3] < 1 || v[2] > 8192 || v[3] > 8192 || v[4] < 0 || v[4] > 1
        || v[5] < 0 || v[5] > 3 || v[6] < 0 || v[6] > 1 || v[7] < PIC_ZOOM_HALF
        || v[7] > PIC_ZOOM_FIT || v[8] < 0 || v[8] > 1 || v[13] < 0 || v[13] > 1
        || (v[8] && (v[11] < 1 || v[12] < 1 || v[11] > 8192 || v[12] > 8192))) {
        return 0;
    }
    out->x = v[0];
    out->y = v[1];
    out->w = v[2];
    out->h = v[3];
    out->view = v[4];
    out->sort = v[5];
    out->dir = v[6];
    out->scale = v[7];
    out->zoomed = v[8];
    out->rx = v[9];
    out->ry = v[10];
    out->rw = v[11];
    out->rh = v[12];
    out->active = v[13];
    strcpy(out->path, s);
    return 1;
}

void
session_load(void)
{
    FILE *fp;
    char host[PLAT_PATH_N], line[SESSION_LINE_N];
    size_t n;
    int c, error;
    unsigned long started;

    g_enabled = g_desktop = g_count = 0;
    if (session_host("FINDER.WIN", host) != 0) return;
    started = plat_msec();
    plat_log("windows load begin path=%s", host);
    fp = fopen(host, "r");
    if (fp == NULL) {
        error = errno;
        log_result(started, "load", host, error, 0);
        return;
    }
    if (fgets(line, sizeof(line), fp) == NULL
        || (strcmp(line, "FINDER.WIN 1\n") != 0
            && strcmp(line, "FINDER.WIN 1\r\n") != 0)) {
        fclose(fp);
        log_result(started, "load", host, EINVAL, 0);
        return;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        n = strlen(line);
        if (n == sizeof(line) - 1 && line[n - 1] != '\n') {
            while ((c = fgetc(fp)) != EOF && c != '\n') {
            }
            continue;
        }
        while (n > 0 && (line[n - 1] == '\r' || line[n - 1] == '\n')) {
            line[--n] = '\0';
        }
        if (strcmp(line, "remember=1") == 0) {
            g_enabled = 1;
        } else if (strcmp(line, "remember=0") == 0) {
            g_enabled = 0;
        } else if (strcmp(line, "desktop=1") == 0) {
            g_desktop = 1;
        } else if (strcmp(line, "desktop=0") == 0) {
            g_desktop = 0;
        } else if (strncmp(line, "window=", 7) == 0 && g_count < UI_MAX_WINDOWS
                   && parse_window(line + 7, &g_windows[g_count])) {
            g_count++;
        } else if (g_count > 0 && strncmp(line, "position=", 9) == 0) {
            parse_position(line + 9, &g_windows[g_count - 1]);
        } else if (g_count > 0 && strncmp(line, "app=", 4) == 0
                   && valid_app_id(line + 4)) {
            strncpy(g_windows[g_count - 1].app_id, line + 4, APP_ID_N - 1);
            g_windows[g_count - 1].app_id[APP_ID_N - 1] = '\0';
        }
    }
    error = ferror(fp) ? (errno ? errno : EIO) : 0;
    if (fclose(fp) != 0 && error == 0) {
        error = errno ? errno : EIO;
    }
    if (error) {
        g_enabled = g_desktop = g_count = 0;
    }
    log_result(started, "load", host, error, g_count);
}

int
session_enabled(void)
{
    return g_enabled;
}

/* DOS rename cannot replace an existing file. Keep a backup until the
 * complete temporary file is in place; a failed commit keeps the old file. */
static int
write_session(int enabled, const SavedWindow *list, int count, int desktop)
{
    FILE *fp;
    char host[PLAT_PATH_N], temp[PLAT_PATH_N], backup[PLAT_PATH_N];
    int i, error, had_old;
    const SavedWindow *s;
    unsigned long started;

    if (session_host("FINDER.WIN", host) != 0 || session_host("FINDER.WNT", temp) != 0
        || session_host("FINDER.WNB", backup) != 0) {
        return -1;
    }
    started = plat_msec();
    plat_log("windows save begin path=%s enabled=%d count=%d", host, enabled, count);
    fp = fopen(temp, "w");
    if (fp == NULL) {
        log_result(started, "save", host, errno, count);
        return -1;
    }
    fprintf(fp, "FINDER.WIN 1\nremember=%d\ndesktop=%d\n", enabled, desktop);
    for (i = 0; i < count; i++) {
        s = &list[i];
        fprintf(
            fp,
            "window=%c\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\n",
            s->kind, s->x, s->y, s->w, s->h, s->view, s->sort, s->dir, s->scale,
            s->zoomed, s->rx, s->ry, s->rw, s->rh, s->active, s->path);
        if (s->app_id[0] != '\0') {
            fprintf(fp, "app=%s\n", s->app_id);
        }
        if (g_run_dir != NULL) {
            fprintf(fp, "position=%d %d %u\n", s->scroll_x, s->scroll_y, s->caret);
        }
    }
    error = ferror(fp) ? (errno ? errno : EIO) : 0;
    if (fclose(fp) != 0 && error == 0) {
        error = errno ? errno : EIO;
    }
    had_old = 0;
    if (!error) {
        if (remove(backup) != 0 && errno != ENOENT) {
            error = errno;
        }
        if (!error) {
            if (rename(host, backup) == 0) {
                had_old = 1;
            } else if (errno != ENOENT) {
                error = errno;
            }
        }
        if (!error && rename(temp, host) != 0) {
            error = errno;
            if (had_old && rename(backup, host) != 0) {
                plat_log("windows rollback %s: error=%d (%s); previous session in %s",
                         host, errno, strerror(errno), backup);
            }
        } else if (!error && had_old) {
            remove(backup);
        }
    }
    if (error) {
        remove(temp);
    }
    log_result(started, "save", host, error, count);
    return error ? -1 : 0;
}

int
session_save_enabled(int enabled)
{
    enabled = enabled ? 1 : 0;
    if (enabled == g_enabled) return 0;
    if (write_session(enabled, g_windows, g_count, g_desktop) != 0) return -1;
    g_enabled = enabled;
    return 0;
}

static int
capture_window(const UiWindow *w, SavedWindow *s)
{
    const FolderView *m;

    memset(s, 0, sizeof(*s));
    if (!w->in_use || w->model == NULL) return 0;
    if (w->kind == UI_WK_FOLDER) {
        m = (const FolderView *)w->model;
        s->kind = g_remote_id && g_remote_id(m->path) ? 'R' : 'F';
        strcpy(s->path, m->path);
        s->view = m->view;
        s->sort = m->sort;
        s->dir = m->sort_dir;
    } else if (w->kind == UI_WK_DOCUMENT) {
        if (!editor_window_state(w, s->path, sizeof(s->path), &s->caret)) return 0;
        s->kind = 'D';
        strncpy(s->app_id, "EDITOR.APP", sizeof(s->app_id) - 1);
    } else if (w->kind == UI_WK_PICTURE) {
        s->kind = 'P';
        if (!picture_window_state(w, s->path, sizeof(s->path), &s->scale)) return 0;
        strncpy(s->app_id, "PICTURE.APP", sizeof(s->app_id) - 1);
    } else {
        return 0;
    }
    if (s->kind != 'R'
        && (!valid_path(s->path) || (g_is_transient && g_is_transient(s->path)))) {
        return 0;
    }
    s->x = w->x;
    s->y = w->y;
    s->w = w->w;
    s->h = w->h;
    s->zoomed = w->zoomed;
    s->rx = w->rest_x;
    s->ry = w->rest_y;
    s->rw = w->rest_w;
    s->rh = w->rest_h;
    s->scroll_x = w->scroll_x;
    s->scroll_y = w->scroll_y;
    return 1;
}

int
session_save_windows(void)
{
    SavedWindow list[UI_MAX_WINDOWS], tmp;
    UiState *ui;
    int order[UI_MAX_WINDOWS], i, j, n, count;

    if (!g_enabled && g_run_dir == NULL) return 0;
    ui = ui_get();
    n = count = 0;
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (!ui->windows[i].in_use) continue;
        j = n;
        while (j > 0 && ui->windows[order[j - 1]].z > ui->windows[i].z) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = i;
        n++;
    }
    for (i = 0; i < n; i++) {
        if (capture_window(&ui->windows[order[i]], &tmp)) {
            tmp.active = order[i] == ui->active_win;
            list[count++] = tmp;
        }
    }
    if (write_session(g_enabled, list, count, ui->active_win == -1) != 0) return -1;
    memcpy(g_windows, list, (size_t)count * sizeof(list[0]));
    g_count = count;
    g_desktop = ui->active_win == -1;
    return 0;
}

int
session_save_run(const char *dir)
{
    int result;

    g_run_dir = dir;
    result = session_save_windows();
    g_run_dir = NULL;
    return result;
}

void
session_load_run(const char *dir)
{
    g_run_dir = dir;
    session_load();
    g_run_dir = NULL;
    g_run_restore = 1;
}

void
session_restore(void)
{
    UiState *ui;
    UiWindow *w;
    FolderView *m;
    const SavedWindow *s;
    int i, idx, front, held, count, attempts, j, run_restore;
    unsigned long started, one, attempted[UI_MAX_WINDOWS], id;

    if (!g_enabled && !g_run_restore) return;
    run_restore = g_run_restore;
    g_run_restore = 0;
    started = plat_msec();
    plat_log("windows restore begin count=%d", g_count);
    ui = ui_get();
    held = ui->hold_frames;
    ui->hold_frames = 1;
    front = -1;
    count = 0;
    attempts = 0;
    ui_zoom_suppress(1);
    for (i = 0; i < g_count; i++) {
        s = &g_windows[i];
        one = plat_msec();
        plat_log("windows restore entry begin kind=%c path=%s", s->kind, s->path);
        if (s->kind == 'P' || s->kind == 'D') {
            const char *app_id;
            const char *builtin;

            builtin = s->kind == 'P' ? "PICTURE.APP" : "EDITOR.APP";
            app_id = s->app_id[0] != '\0' ? s->app_id : builtin;
            if (strcmp(app_id, builtin) != 0) {
                plat_log_step(one, "windows restore %s: skipped (app unavailable)",
                              s->path);
                continue;
            }
        }
        if (s->kind == 'P' && finder_screen_bpp() < 8) {
            plat_log_step(one, "windows restore %s: skipped (fewer than 256 colors)",
                          s->path);
            continue;
        }
        if (s->kind != 'R' && !fs_exists(s->path)) {
            plat_log_step(one, "windows restore %s: skipped (path unavailable)",
                          s->path);
            continue;
        }
        if (s->kind == 'R') {
            if (!g_remote_id || !g_remote_restore || !(id = g_remote_id(s->path))) {
                continue;
            }
            for (j = 0; j < attempts && attempted[j] != id; j++) {
            }
            ui->hold_frames = held;
            ui_mark_dirty();
            idx = g_remote_restore(s->path, j == attempts, s->x, s->y);
            ui->hold_frames = 1;
            if (j == attempts) {
                attempted[attempts++] = id;
            }
        } else if (s->kind == 'F') {
            if (!fs_is_dir(s->path) && !fs_zip_is_file(s->path)) {
                plat_log_step(one, "windows restore %s: skipped (no longer a folder)",
                              s->path);
                continue;
            }
            idx = app_open_folder(s->path, s->x, s->y);
        } else if (s->kind == 'P') {
            idx = picture_open_path(s->path);
        } else {
            /* A replaced file must not change the saved window's kind. */
            if (fs_is_dir(s->path) || fs_is_image_name(s->path)
                || (fs_is_app_name(s->path)
                    && plat_pathcasecmp(strrchr(s->path, '.'), ".BAT") != 0)
                || fs_zip_is_file(s->path) || fs_zip_is_inside(s->path)) {
                plat_log_step(one, "windows restore %s: skipped (no longer a document)",
                              s->path);
                continue;
            }
            idx = editor_open_text(s->path);
        }
        if (idx < 0 || idx >= UI_MAX_WINDOWS) {
            plat_log_step(one, "windows restore %s: result=%d (failed or cancelled)",
                          s->path, idx);
            continue;
        }
        w = &ui->windows[idx];
        if ((s->kind == 'F' || s->kind == 'R') && w->model != NULL) {
            m = (FolderView *)w->model;
            if (run_restore) {
                m->view = s->view;
                m->sort = s->sort;
                m->sort_dir = s->dir;
                folder_state_sort(m);
                folder_state_record_view(m);
            }
        } else if (s->kind == 'P') {
            picture_set_zoom(s->scale);
        }
        w->x = s->x;
        w->y = s->y;
        w->w = s->w;
        w->h = s->h;
        w->zoomed = s->zoomed;
        w->rest_x = s->rx;
        w->rest_y = s->ry;
        w->rest_w = s->rw;
        w->rest_h = s->rh;
        w->scroll_x = s->scroll_x;
        w->scroll_y = s->scroll_y;
        if (s->kind == 'D') {
            editor_restore_caret(w, s->caret);
        }
        ui_clamp_windows();
        if (s->active) {
            front = idx;
        }
        count++;
        plat_log_step(one, "windows restore %s: result=ok window=%d", s->path, idx);
    }
    ui_zoom_suppress(0);
    if (front >= 0) {
        ui_window_raise(front);
    }
    if (g_desktop) {
        ui->active_win = -1;
    }
    ui->hold_frames = held;
    ui_mark_dirty();
    app_sync_menus();
    log_result(started, "restore", "FINDER.WIN", 0, count);
}
