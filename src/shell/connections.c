#include "ui/finderui.h"
#include <mgrxkeys.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "shell/app.h"
#include "shell/connections.h"
#include "shell/desktop_model.h"
#include "shell/session.h"
#include "shell/window.h"
#include "fileui/fileui.h"
#include "apps/help/topics.h"
#include "platform/plat.h"

#define MANAGER_W 432
#define MANAGER_H 243
#define EDITOR_H 286
#define EDITOR_OFFSET 24
#define ROW_H 16
#define ROWS 10
#define FIELD_N 5
#define TYPE_FOCUS (-1)
#define CERT_FOCUS FIELD_N
#define PEM_CHOOSE_FOCUS (CERT_FOCUS + 1)
#define PEM_CLEAR_FOCUS (PEM_CHOOSE_FOCUS + 1)
#define SAVE_FOCUS (PEM_CLEAR_FOCUS + 1)
#define CANCEL_FOCUS (SAVE_FOCUS + 1)
#define TYPE_X 105
#define TYPE_Y 8
#define TYPE_ROW_H 15
#define FIELD_TOP 40
#define FIELD_STEP 26
#define FIELD_H 20
#define CERT_Y 174
#define CERT_LABEL "Skip certificate verification"
#define PEM_Y 200
#define PEM_DOTS_W 36
#define PEM_CLEAR_W 64
#define PEM_GAP 8
#define BUTTON_W 94
#define BUTTON_H UI_BTN_H

enum { EDIT_SAVE, EDIT_CANCEL, EDIT_PEM_CHOOSE, EDIT_PEM_CLEAR, EDIT_BUTTONS };
enum { MANAGER_NEW, MANAGER_EDIT, MANAGER_DELETE, MANAGER_CONNECT, MANAGER_BUTTONS };

static const struct {
    const char *value, *label;
} connection_types[] = {{CONNECTION_TYPE_FTPS, "FTP (explicit TLS)"},
                        {CONNECTION_TYPE_FTP, "FTP (no TLS)"}};

#define TYPE_COUNT ((int)(sizeof(connection_types) / sizeof(connection_types[0])))

typedef struct {
    unsigned long id;
    FtpSession *ftp;
} LiveConnection;

static LiveConnection g_live[APP_MAX_FOLDER_WINDOWS];
static unsigned long g_selected;
static unsigned long g_connecting_id;
typedef struct {
    int down, over;
} ConnectionButtons;

static int g_top, g_focus;
static int g_manager_focus = -1;
static ConnectionButtons g_manager_buttons, g_editor_buttons;
static int g_type_hilite, g_type_armed, g_type_opening_click;
static int g_load_error;
static ConnectionProfile g_draft;
static char g_port[6];
static UiTextField g_fields[FIELD_N];

static const char *const labels[] = {"Name", "Host", "Port", "Folder", "Username"};
static const char *const buttons[] = {"New", "Edit", "Delete", "Connect"};
static const char *const edit_buttons[] = {"Save", "Cancel", "...", "Clear"};

static void editor_show(UiWindow *manager, const ConnectionProfile *profile);
static void manager_draw(UiWindow *w);

/* 1 up, 2 down, 3 thumb, 4 track. The bar is always drawn. */
#define BAR_UP 1
#define BAR_DOWN 2
#define BAR_THUMB 3
#define BAR_TRACK 4

static int g_bar_part;
static int g_bar_over;
static int g_bar_grab;
static int g_bar_hold;
static int g_bar_hold_top;
static long g_bar_next;
/* Draw function captured when the arrow or thumb was pressed. */
static void (*g_bar_draw)(UiWindow *w);

static void
manager_list_box(const UiWindow *w, int *x, int *y, int *bw, int *bh)
{
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    *x = cx + 8;
    *y = cy + 8;
    *bw = cw - 16;
    *bh = ROWS * ROW_H + 2;
    (void)ch;
}

static void
manager_bar_rect(const UiWindow *w, int *x, int *y, int *h)
{
    int lx, ly, lw, lh;

    manager_list_box(w, &lx, &ly, &lw, &lh);
    *x = lx + lw - UI_SCROLL_W;
    *y = ly;
    *h = lh;
}

static int
manager_last_top(void)
{
    int last;

    last = connection_profile_count() - ROWS;
    if (last < 0) {
        last = 0;
    }
    return last;
}

static int
manager_scroll_by(int delta)
{
    int before, last;

    before = g_top;
    last = manager_last_top();
    g_top += delta;
    if (g_top < 0) {
        g_top = 0;
    }
    if (g_top > last) {
        g_top = last;
    }
    return g_top != before;
}

static void
manager_arm(UiWindow *w, int part)
{
    UiState *ui;

    g_bar_part = part;
    g_bar_over = 1;
    g_bar_draw = w->draw_content;
    ui = ui_get();
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = (int)(w - ui->windows);
}

/* 1 when the press landed on the list scrollbar. */
static int
manager_bar_press(UiWindow *w, int mx, int my)
{
    int x, y, h, n, track, thumb, pos, page;

    manager_bar_rect(w, &x, &y, &h);
    if (!ui_in_rect(mx, my, x, y, UI_SCROLL_W, h)) {
        return 0;
    }
    n = connection_profile_count();
    if (g_top < 0) {
        g_top = 0;
    }
    if (g_top > manager_last_top()) {
        g_top = manager_last_top();
    }
    g_bar_hold = 0;
    g_bar_next = 0;
    if (n > 0) {
        g_manager_focus = -1;
    }
    if (ui_in_rect(mx, my, x, y, UI_SCROLL_W, UI_ARROW)) {
        if (manager_scroll_by(-1)) {
            g_bar_next = (long)GrMsecTime() + UI_SCROLL_ARROW_DELAY;
        }
        manager_arm(w, BAR_UP);
        return 1;
    }
    if (h >= 2 * UI_ARROW
        && ui_in_rect(mx, my, x, y + h - UI_ARROW, UI_SCROLL_W, UI_ARROW)) {
        if (manager_scroll_by(1)) {
            g_bar_next = (long)GrMsecTime() + UI_SCROLL_ARROW_DELAY;
        }
        manager_arm(w, BAR_DOWN);
        return 1;
    }
    if (n > ROWS && h >= 2 * UI_ARROW) {
        page = ROWS - 1;
        if (page < 1) {
            page = 1;
        }
        track = h - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, ROWS, n);
        pos = ui_thumb_pos(track, thumb, g_top, ROWS, n);
        if (thumb > 0 && my < y + UI_ARROW + pos) {
            manager_scroll_by(-page);
            manager_arm(w, BAR_TRACK);
            return 1;
        }
        if (thumb > 0 && my >= y + UI_ARROW + pos + thumb) {
            manager_scroll_by(page);
            manager_arm(w, BAR_TRACK);
            return 1;
        }
        if (thumb > 0) {
            g_bar_grab = my - (y + UI_ARROW + pos);
            if (!ui_live_scroll()) {
                g_bar_hold = 1;
                g_bar_hold_top = g_top;
            }
            manager_arm(w, BAR_THUMB);
            return 1;
        }
    }
    manager_arm(w, BAR_TRACK);
    return 1;
}

static void
manager_bar_move(const UiWindow *w, int mx, int my)
{
    int x, y, h, n, track, thumb, range, maxs, pos, over;

    manager_bar_rect(w, &x, &y, &h);
    if (g_bar_part == BAR_THUMB) {
        n = connection_profile_count();
        track = h - 2 * UI_ARROW;
        thumb = ui_thumb_len(track, ROWS, n);
        range = track - thumb;
        maxs = n - ROWS;
        if (range <= 0 || maxs <= 0 || thumb <= 0) {
            return;
        }
        pos = my - (y + UI_ARROW) - g_bar_grab;
        if (pos < 0) {
            pos = 0;
        }
        if (pos > range) {
            pos = range;
        }
        pos = (int)(((long)pos * (long)maxs) / (long)range);
        if (g_bar_hold) {
            g_bar_hold_top = pos;
            return;
        }
        g_top = pos;
        return;
    }
    if (g_bar_part == BAR_UP || g_bar_part == BAR_DOWN) {
        over = ui_in_rect(mx, my, x, g_bar_part == BAR_UP ? y : y + h - UI_ARROW,
                          UI_SCROLL_W, UI_ARROW);
        g_bar_over = over;
    }
}

static void
manager_bar_release(void)
{
    if (g_bar_hold) {
        g_top = g_bar_hold_top;
    }
    g_bar_hold = 0;
    g_bar_part = 0;
    g_bar_over = 0;
    g_bar_next = 0;
}

long
app_connections_wake(long until)
{
    if ((g_bar_part != BAR_UP && g_bar_part != BAR_DOWN) || !g_bar_over
        || g_bar_next == 0) {
        return until;
    }
    if (g_bar_next < until) {
        return g_bar_next;
    }
    return until;
}

void
app_connections_tick(void)
{
    UiState *ui;
    UiWindow *w;
    long now;

    if ((g_bar_part != BAR_UP && g_bar_part != BAR_DOWN) || !g_bar_over
        || g_bar_next == 0) {
        return;
    }
    ui = ui_get();
    if (ui->tracking != UI_TRACK_BTN || ui->track_win < 0
        || ui->track_win >= UI_MAX_WINDOWS) {
        return;
    }
    w = &ui->windows[ui->track_win];
    if (!w->in_use || w->draw_content != g_bar_draw) {
        g_bar_part = 0;
        g_bar_over = 0;
        g_bar_hold = 0;
        g_bar_next = 0;
        return;
    }
    now = GrMsecTime();
    if (now < g_bar_next) {
        return;
    }
    if (!manager_scroll_by(g_bar_part == BAR_UP ? -1 : 1)) {
        g_bar_next = 0;
        return;
    }
    g_bar_next = now + UI_SCROLL_ARROW_REPEAT;
    ui_invalidate_window(w);
}

static int
type_row(const char *type)
{
    int i;

    for (i = 0; i < TYPE_COUNT; i++) {
        if (strcmp(type, connection_types[i].value) == 0) return i;
    }
    return -1;
}

static const char *
type_label(void *ctx, int index)
{
    (void)ctx;
    return connection_types[index].label;
}

static int
draft_uses_tls(void)
{
    return strcmp(g_draft.type, CONNECTION_TYPE_FTPS) == 0;
}

static int
is_remote(const char *path)
{
    return connection_path_id(path) != 0;
}

FtpSession *
app_connection_session(unsigned long id)
{
    int i;

    for (i = 0; i < APP_MAX_FOLDER_WINDOWS; i++) {
        if (g_live[i].id == id) return g_live[i].ftp;
    }
    return NULL;
}

typedef struct {
    char initial[UI_PATH_N];
    char command[32];
    const char *title, *detail;
    unsigned long refreshed;
} FtpListProgress;

static int
show_list_progress(FtpListProgress *progress)
{
    const char *lines[2];

    lines[0] = progress->title;
    lines[1] = progress->detail;
    progress->refreshed = plat_msec();
    return ui_progress_show(progress, lines, 2, 0, 0, 1, 1);
}

static int
poll_list_progress(void *ctx)
{
    FtpListProgress *progress;

    progress = ctx;
    if (plat_msec() - progress->refreshed >= 100) {
        show_list_progress(progress);
    }
    return ui_progress_cancelled();
}

static void
show_list_command(void *ctx, const char *verb)
{
    FtpListProgress *progress;

    progress = ctx;
    if (strcmp(verb, "AUTH") == 0) {
        progress->title = "Securing FTP connection...";
    } else if (strcmp(verb, "USER") == 0 || strcmp(verb, "PASS") == 0
               || strcmp(verb, "ACCT") == 0) {
        progress->title = "Signing in to FTP server...";
    } else if (strcmp(verb, "CWD") == 0 || strcmp(verb, "CDUP") == 0) {
        progress->title = "Opening FTP folder...";
    } else if (strcmp(verb, "LIST") == 0) {
        progress->title = "Reading FTP folder...";
    }
    snprintf(progress->command, sizeof(progress->command), "FTP command: %s", verb);
    progress->detail = progress->command;
    show_list_progress(progress);
}

int
app_connection_list(const char *logical, FolderListing *listing)
{
    FtpSession *session;
    FtpListProgress progress;
    FsHooks hooks;
    const ConnectionProfile *profile;
    const char *remote;
    unsigned long id;
    int err;

    id = connection_path_id(logical);
    session = app_connection_session(id);
    if (session == NULL) return FTP_ERR_CLOSED;
    remote = connection_path_remote(logical);
    progress.title = "Reading FTP folder...";
    progress.detail = remote;
    if (id == g_connecting_id) {
        profile = connection_profile_find(id);
        if (profile) {
            snprintf(progress.initial, sizeof(progress.initial), "Connecting to %s...",
                     profile->name);
            progress.title = progress.initial;
        }
        g_connecting_id = 0;
    }
    if (show_list_progress(&progress)) {
        memset(&hooks, 0, sizeof(hooks));
        hooks.ctx = &progress;
        hooks.pump = poll_list_progress;
        if (poll_list_progress(&progress)) {
            err = FS_ERR_CANCEL;
        } else {
            err = ftp_list(session, remote, listing, &hooks, show_list_command);
        }
        ui_progress_end();
    } else {
        err = ftp_list(session, remote, listing, NULL, NULL);
    }
    return !err && listing->truncated ? FS_ERR_TOOMANY : err;
}

int
app_connections_active_count(void)
{
    int i, n;

    n = 0;
    for (i = 0; i < APP_MAX_FOLDER_WINDOWS; i++) {
        if (g_live[i].ftp != NULL) {
            n++;
        }
    }
    return n;
}

const ConnectionProfile *
app_connection_at(int index)
{
    int i;

    for (i = 0; i < APP_MAX_FOLDER_WINDOWS; i++) {
        if (g_live[i].ftp != NULL && index-- == 0) {
            return connection_profile_find(g_live[i].id);
        }
    }
    return NULL;
}

static unsigned long
window_id(const UiWindow *w)
{
    const FolderView *view;

    if (!w->in_use || w->kind != UI_WK_FOLDER || w->model == NULL) return 0;
    view = w->model;
    return connection_path_id(view->path);
}

static void
disconnect_slot(int slot)
{
    ftp_close(g_live[slot].ftp);
    g_live[slot].ftp = NULL;
    g_live[slot].id = 0;
}

void
app_connections_close(void)
{
    int i;

    for (i = 0; i < APP_MAX_FOLDER_WINDOWS; i++) {
        disconnect_slot(i);
    }
}

static void
clear_password(char *password, size_t len)
{
    volatile char *p;

    p = password;
    while (len-- != 0) {
        *p++ = '\0';
    }
}

static int
connect_profile(const ConnectionProfile *profile, const char *path, int x, int y)
{
    char password[UI_FIELD_N], start[FS_PATH_N];
    ConnectionProfile login;
    FolderListing listing;
    int i, slot, err, idx, restoring_subfolder;

    slot = -1;
    for (i = 0; i < APP_MAX_FOLDER_WINDOWS; i++) {
        if (g_live[i].ftp == NULL) {
            slot = i;
            break;
        }
    }
    if (slot < 0
        || fs_volume_count() + app_connections_active_count() >= UI_MAX_DESK_ICONS - 1
        || ui_count_kind(UI_WK_FOLDER) >= APP_MAX_FOLDER_WINDOWS) {
        ui_error("There is no room for another connection.");
        return -1;
    }
    err = ftp_network_probe();
    if (err) {
        ui_error(ftp_error(err));
        return -1;
    }
    i = type_row(profile->type);
    if (i < 0) {
        ui_error(ftp_error(FTP_ERR_TYPE));
        return -1;
    }
    login = *profile;
    restoring_subfolder = strcmp(connection_path_remote(path), profile->folder) != 0;
    for (;;) {
        password[0] = '\0';
        if (profile->user[0]
            && !ui_authenticate(profile->name, type_label(NULL, i), login.user,
                                login.user, sizeof(login.user), password,
                                sizeof(password), NULL, NULL)) {
            return -1;
        }
        ui_cursor_begin_wait();
        err = ftp_open(&login, password, &g_live[slot].ftp);
        clear_password(password, sizeof(password));
        ui_cursor_end_wait();
        if (err) {
            ui_error(ftp_error(err));
            return -1;
        }
        g_live[slot].id = profile->id;
        g_connecting_id = profile->id;
        /* Login happens on the first listing. Validate the starting folder
         * separately when restoring a window deeper in the tree. */
        if (restoring_subfolder) {
            memset(&listing, 0, sizeof(listing));
            err = connection_path_make(start, sizeof(start), profile->id,
                                       profile->folder);
            if (!err) {
                err = app_connection_list(start, &listing);
            }
            fs_listing_clear(&listing);
            g_connecting_id = 0;
            if (!err || err == FS_ERR_TOOMANY) {
                idx = app_open_folder(path, x, y);
                break;
            }
        } else {
            idx = app_open_folder_checked(path, x, y, &err);
            g_connecting_id = 0;
            if (idx >= 0) break;
        }
        disconnect_slot(slot);
        if (err != FTP_ERR_LOGIN) {
            if (err && err != FS_ERR_CANCEL) {
                ui_error(ftp_error(err));
            }
            return -1;
        }
        if (ui_confirm(ftp_error(err), "Cancel", "Retry") != 2) return -1;
    }
    desktop_rebuild();
    ui_mark_dirty();
    return idx;
}

int
app_connection_open(unsigned long id, int raise_existing)
{
    const ConnectionProfile *p;
    char logical[FS_PATH_N];
    UiState *ui;
    int i, top;

    p = connection_profile_find(id);
    if (p == NULL) return -1;
    if (connection_path_make(logical, sizeof(logical), id, p->folder) != 0) return -1;
    if (app_connection_session(id) == NULL) return connect_profile(p, logical, -1, -1);

    if (!raise_existing) return app_open_folder(logical, -1, -1);
    top = -1;
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (window_id(&ui->windows[i]) == id
            && (top < 0 || ui->windows[i].z > ui->windows[top].z)) {
            top = i;
        }
    }
    if (top >= 0) {
        ui_zoom_cancel();
        ui_window_raise(top);
        return top;
    }
    return app_open_folder(logical, -1, -1);
}

static int
restore_connection(const char *logical, int ask, int x, int y)
{
    unsigned long id;
    char message[UI_MSG_N];
    const ConnectionProfile *profile;

    id = connection_path_id(logical);
    profile = connection_profile_find(id);
    if (profile == NULL) return -1;
    if (app_connection_session(id) != NULL) return app_open_folder(logical, x, y);
    if (!ask) return -1;
    snprintf(message, sizeof(message), "Reconnect to %s?", profile->name);
    if (ui_confirm(message, "Skip", "Reconnect") != 2) return -1;
    return connect_profile(profile, logical, x, y);
}

void
app_connections_init(void)
{
    ftp_network_probe();
    g_load_error = connection_profiles_load();
    fs_folder_provider(is_remote, app_connection_list);
    session_remote_handler(connection_path_id, restore_connection);
}

unsigned long
app_connection_eject_target(void)
{
    UiState *ui;
    const UiWindow *w;
    unsigned long id;
    int i, front, count;

    ui = ui_get();
    front = ui_window_front();
    if (front >= 0) {
        w = &ui->windows[front];
        id = w->kind == UI_WK_DIALOG && w->context_tag == HELP_CONNECTIONS
                 ? g_selected
                 : window_id(w);
    } else {
        id = 0;
        count = 0;
        for (i = 0; i < ui->ndesk; i++) {
            if (ui->desk[i].selected) {
                count++;
                id = app_desktop_item(i)->connection;
            }
        }
        if (count != 1) return 0;
    }
    return id && app_connection_session(id) ? id : 0;
}

void
app_connection_eject(unsigned long id)
{
    const ConnectionProfile *profile;
    UiState *ui;
    char message[UI_MSG_N];
    int i;

    profile = connection_profile_find(id);
    if (profile == NULL || app_connection_session(id) == NULL) return;
    snprintf(message, sizeof(message), "Disconnect from %s?", profile->name);
    if (ui_confirm(message, "Cancel", "Disconnect") != 2) return;
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (window_id(&ui->windows[i]) == id) {
            ui_close_window(i);
        }
    }
    for (i = 0; i < APP_MAX_FOLDER_WINDOWS; i++) {
        if (g_live[i].id == id) {
            disconnect_slot(i);
            break;
        }
    }
    desktop_rebuild();
    ui_mark_dirty();
}

static char *
field_text(int i, int *capacity)
{
    char *out;

    switch (i) {
    case 0:
        out = g_draft.name;
        *capacity = sizeof(g_draft.name);
        break;
    case 1:
        out = g_draft.host;
        *capacity = sizeof(g_draft.host);
        break;
    case 2:
        out = g_port;
        *capacity = sizeof(g_port);
        break;
    case 3:
        out = g_draft.folder;
        *capacity = sizeof(g_draft.folder);
        break;
    default:
        out = g_draft.user;
        *capacity = sizeof(g_draft.user);
        break;
    }
    return out;
}

static int
selected_row(void)
{
    int i;

    for (i = 0; i < connection_profile_count(); i++) {
        if (connection_profile_at(i)->id == g_selected) return i;
    }
    return -1;
}

static void
select_row(int row)
{
    const ConnectionProfile *profile;

    profile = connection_profile_at(row);
    g_selected = profile ? profile->id : 0;
    if (!profile) return;
    if (row < g_top) {
        g_top = row;
    }
    if (row >= g_top + ROWS) {
        g_top = row - ROWS + 1;
    }
}

static void
begin_edit(const ConnectionProfile *profile)
{
    int i, capacity;
    char *text;
    char value[UI_FIELD_N];

    memset(&g_draft, 0, sizeof(g_draft));
    g_draft.port = 21;
    strcpy(g_draft.folder, "/");
    strcpy(g_draft.type, CONNECTION_TYPE_FTPS);
    if (profile) {
        g_draft = *profile;
    }
    snprintf(g_port, sizeof(g_port), "%u", g_draft.port);
    memset(g_fields, 0, sizeof(g_fields));
    for (i = 0; i < FIELD_N; i++) {
        text = field_text(i, &capacity);
        strcpy(value, text);
        ui_field_set(text, &g_fields[i], value, 0, capacity);
    }
    g_focus = TYPE_FOCUS;
}

static int
save_edit(void)
{
    const ConnectionProfile *old;
    unsigned long port;
    size_t folder_len;
    char *end;
    int err;

    port = strtoul(g_port, &end, 10);
    if (!g_port[0] || g_port[strspn(g_port, "0123456789")] || *end || port < 1
        || port > 65535) {
        ui_error("Enter a port from 1 to 65535.");
        return 0;
    }
    g_draft.port = (unsigned)port;
    folder_len = strlen(g_draft.folder);
    while (folder_len > 1 && g_draft.folder[folder_len - 1] == '/') {
        g_draft.folder[--folder_len] = '\0';
    }
    old = connection_profile_find(g_draft.id);
    if (old && app_connection_session(old->id)
        && (strcmp(old->type, g_draft.type) || strcmp(old->host, g_draft.host)
            || strcmp(old->folder, g_draft.folder) || strcmp(old->user, g_draft.user)
            || old->port != g_draft.port
            || strcmp(old->certificate, g_draft.certificate)
            || old->skip_certificate != g_draft.skip_certificate)) {
        ui_error("Eject this connection before changing its server settings.");
        return 0;
    }
    err = connection_profile_save(&g_draft);
    if (err) {
        ui_error(err == EINVAL ? "Enter a name, a host, and an absolute folder path."
                               : ftp_error(err));
        return 0;
    }
    if (!g_draft.id) {
        select_row(connection_profile_count() - 1);
    }
    desktop_rebuild();
    return 1;
}

static int
manager_button_on(int index)
{
    if (index == MANAGER_NEW) {
        return !g_load_error && connection_profile_count() < CONNECTION_PROFILE_MAX;
    }
    return selected_row() >= 0;
}

static int
editor_button_on(int index)
{
    if (index == EDIT_PEM_CHOOSE) return draft_uses_tls();
    if (index == EDIT_PEM_CLEAR) return draft_uses_tls() && g_draft.certificate[0];
    return 1;
}

static void
editor_button_rect(int index, int cx, int cy, int cw, int ch, int *x, int *y,
                   int *width)
{
    if (index >= EDIT_PEM_CHOOSE) {
        *x = cx + cw - 13 - PEM_CLEAR_W;
        *width = PEM_CLEAR_W;
        if (index == EDIT_PEM_CHOOSE) {
            *x -= PEM_GAP + PEM_DOTS_W;
            *width = PEM_DOTS_W;
        }
        *y = cy + PEM_Y;
    } else {
        *x = cx + 10 + 103 * (index + 2);
        *y = cy + ch - 32;
        *width = BUTTON_W;
    }
}

static int
track_button(UiWindow *w, const GrEvent *ev, int hit, ConnectionButtons *press)
{
    UiState *ui;
    int down;

    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        press->down = hit;
        press->over = hit >= 0;
        if (hit >= 0) {
            ui = ui_get();
            ui->tracking = UI_TRACK_BTN;
            ui->track_win = (int)(w - ui->windows);
        }
    } else if (ev->type == GREV_MMOVE && press->down >= 0) {
        press->over = press->down == hit;
    } else if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        down = press->down;
        press->down = -1;
        press->over = 0;
        if (hit == down) return hit;
    }
    return -1;
}

static void
edit_pem(int button)
{
    char path[FS_PATH_N];

    if (button == EDIT_PEM_CLEAR) {
        g_draft.certificate[0] = '\0';
        g_focus = PEM_CHOOSE_FOCUS;
    } else if (fileui_pick_file(path, sizeof(path))) {
        if (strpbrk(path, "\r\n") || fs_zip_is_inside(path)) {
            ui_error("Choose a local PEM file outside an archive.");
        } else {
            strcpy(g_draft.certificate, path);
        }
    }
}

static void
manager_action(UiWindow *w, int button)
{
    const ConnectionProfile *profile;
    char message[UI_MSG_N];
    int err, row;

    if (!manager_button_on(button)) return;
    profile = connection_profile_find(g_selected);
    if (button == MANAGER_NEW || button == MANAGER_EDIT) {
        editor_show(w, button == MANAGER_NEW ? NULL : profile);
    } else if (button == MANAGER_DELETE) {
        if (app_connection_session(profile->id)) {
            ui_error("Eject this connection before deleting it.");
            return;
        }
        snprintf(message, sizeof(message), "Delete the connection %s?", profile->name);
        if (ui_confirm(message, "Cancel", "Delete") == 2) {
            row = selected_row();
            err = connection_profile_delete(profile->id);
            if (err) {
                ui_error(ftp_error(err));
            } else if (!connection_profile_at(row)) {
                select_row(row - 1);
            } else {
                select_row(row);
            }
        }
    } else if (app_connection_session(profile->id)) {
        app_connection_eject(profile->id);
    } else if (app_connection_open(profile->id, 1) >= 0) {
        ui_mark_dirty();
    }
}

static void
type_dismiss(UiWindow *w)
{
    ui_popup_invalidate(w);
    w->pop_open = 0;
    w->pop_w = w->pop_h = 0;
    g_type_hilite = -1;
    g_type_armed = g_type_opening_click = 0;
    ui_invalidate_window(w);
}

typedef struct {
    UiWindow *window;
    int row;
} TypeChoice;

static void
type_blink(int inverted, void *ctx)
{
    TypeChoice *choice;

    choice = ctx;
    g_type_hilite = inverted ? choice->row : -1;
    ui_popup_invalidate(choice->window);
}

static void
type_choose(UiWindow *w, int row)
{
    TypeChoice choice;

    choice.window = w;
    choice.row = row;
    ui_choice_blink(type_blink, &choice);
    strcpy(g_draft.type, connection_types[row].value);
    if (!draft_uses_tls()) {
        g_draft.skip_certificate = 0;
    }
    type_dismiss(w);
}

static void
type_arm(UiWindow *w)
{
    UiState *ui;

    ui = ui_get();
    g_type_armed = 1;
    ui->tracking = UI_TRACK_BTN;
    ui->track_win = (int)(w - ui->windows);
}

static void
type_popup_draw(UiWindow *w)
{
    ui_draw_choice_list(w->pop_x, w->pop_y, w->pop_w, TYPE_ROW_H, TYPE_COUNT, 0,
                        TYPE_COUNT, type_row(g_draft.type), g_type_hilite, type_label,
                        NULL);
}

static void
type_open(UiWindow *w, int mouse)
{
    UiBox box;
    int cx, cy, cw, ch;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    box.x = cx + TYPE_X;
    box.y = cy + TYPE_Y;
    box.w = cw - 118;
    ui_choice_popup_layout(&box, UI_SCREEN_W, UI_SCREEN_H, TYPE_ROW_H, TYPE_COUNT);
    w->pop_x = box.x;
    w->pop_y = box.y;
    w->pop_w = box.w;
    w->pop_h = box.h;
    w->draw_popup = type_popup_draw;
    ui_popup_invalidate(w);
    g_focus = TYPE_FOCUS;
    w->pop_open = 1;
    g_type_armed = 0;
    g_type_opening_click = mouse;
    g_type_hilite = mouse ? -1 : type_row(g_draft.type);
    if (mouse) {
        type_arm(w);
    }
    ui_invalidate_window(w);
}

static int
type_key(UiWindow *w, GrEvent *ev)
{
    long key;
    int row;

    key = ev->p1;
    if (!w->pop_open) {
        if (ev->kbstat & (GRKBS_CTRL | GRKBS_ALT)
            || (key != ' ' && key != GrKey_Up && key != GrKey_Down)) {
            return 0;
        }
        type_open(w, 0);
        if (key == ' ') return 1;
    }
    g_type_armed = g_type_opening_click = 0;
    row = g_type_hilite;
    if (key == GrKey_Escape || key == 27) {
        type_dismiss(w);
    } else if (key == GrKey_Return || key == '\r' || key == '\n') {
        if (row >= 0) {
            type_choose(w, row);
        }
    } else if (ui_choice_navigate(key, TYPE_COUNT, &g_type_hilite)) {
        ui_popup_invalidate(w);
    }
    return 1;
}

static void
type_mouse(UiWindow *w, GrEvent *ev, int x, int y, int width)
{
    int row, on_button;

    row = ui_choice_row_at(w->pop_x, w->pop_y, w->pop_w, TYPE_ROW_H, TYPE_COUNT, 0,
                           TYPE_COUNT, (int)ev->p2, (int)ev->p3);
    on_button = ui_in_rect((int)ev->p2, (int)ev->p3, x, y, width, UI_BTN_H);
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        if (row < 0) {
            type_dismiss(w);
        } else {
            g_type_hilite = row;
            g_type_opening_click = 0;
            type_arm(w);
            ui_popup_invalidate(w);
        }
    } else if (ev->type == GREV_MMOVE) {
        if (g_type_opening_click && (row == 0 || on_button)) {
            row = -1;
        }
        if (row != g_type_hilite) {
            g_type_hilite = row;
            ui_popup_invalidate(w);
        }
    } else if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED
               && g_type_armed) {
        g_type_armed = 0;
        row = ui_choice_release(row, g_type_opening_click, on_button);
        g_type_opening_click = 0;
        if (row >= 0) {
            type_choose(w, row);
        } else if (row != UI_CHOICE_KEEP) {
            type_dismiss(w);
        }
    }
}

static int
editor_focus_button(void)
{
    if (g_focus == CANCEL_FOCUS) return EDIT_CANCEL;
    if (g_focus == PEM_CHOOSE_FOCUS) return EDIT_PEM_CHOOSE;
    if (g_focus == PEM_CLEAR_FOCUS) return EDIT_PEM_CLEAR;
    return EDIT_SAVE;
}

static void
editor_step_focus(int step)
{
    int order[CANCEL_FOCUS + 2], n, i;

    n = 0;
    for (i = TYPE_FOCUS; i < FIELD_N; i++) {
        order[n++] = i;
    }
    if (draft_uses_tls()) {
        order[n++] = CERT_FOCUS;
        order[n++] = PEM_CHOOSE_FOCUS;
        if (editor_button_on(EDIT_PEM_CLEAR)) {
            order[n++] = PEM_CLEAR_FOCUS;
        }
    }
    order[n++] = SAVE_FOCUS;
    order[n++] = CANCEL_FOCUS;
    g_focus = ui_focus_next(order, n, g_focus, step);
}

static void
editor_draw(UiWindow *w)
{
    char shown[FS_PATH_N], *value;
    int cx, cy, cw, ch, i, x, y, width, selected, capacity, front, count, is_default;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    front = ui_window_front() == (int)(w - ui_get()->windows);
    ui_text(cx + 12, cy + 12, "Type", GrBlack(), GrWhite());
    selected = type_row(g_draft.type);
    ui_draw_popup(cx + TYPE_X, cy + TYPE_Y, cw - 118, UI_BTN_H,
                  selected >= 0 ? type_label(NULL, selected) : "", w->pop_open,
                  front && g_focus == TYPE_FOCUS);
    for (i = 0; i < FIELD_N; i++) {
        y = cy + FIELD_TOP + i * FIELD_STEP;
        ui_text(cx + 12, y + 3, labels[i], GrBlack(), GrWhite());
        value = field_text(i, &capacity);
        g_fields[i].focused = g_focus == i && front;
        ui_field_draw(cx + TYPE_X, y, cw - 118, FIELD_H, value, &g_fields[i]);
    }
    count = EDIT_PEM_CHOOSE;
    if (draft_uses_tls()) {
        count = EDIT_BUTTONS;
        y = cy + CERT_Y;
        ui_draw_checkbox(cx + TYPE_X, y, UI_CHECKBOX_SIZE, g_draft.skip_certificate,
                         g_editor_buttons.down == EDIT_BUTTONS
                             && g_editor_buttons.over);
        ui_text(cx + TYPE_X + UI_CHECKBOX_SIZE + 8, y + 2, CERT_LABEL, GrBlack(),
                GrWhite());
        if (front && g_focus == CERT_FOCUS) {
            ui_draw_focus_outline(cx + TYPE_X, y,
                                  UI_CHECKBOX_SIZE + 8 + ui_text_width(CERT_LABEL),
                                  UI_CHECKBOX_SIZE, 3);
        }
        editor_button_rect(EDIT_PEM_CHOOSE, cx, cy, cw, ch, &x, &y, &width);
        width = x - PEM_GAP - (cx + TYPE_X);
        ui_text(cx + 12, y + (BUTTON_H - 14) / 2, "PEM file", GrBlack(), GrWhite());
        value = g_draft.certificate[0] ? g_draft.certificate : "Default trust store";
        fs_fit_path(shown, sizeof(shown), value, (width - 10) / 8);
        ui_field_draw(cx + TYPE_X, y, width, BUTTON_H, shown, NULL);
    }
    for (i = 0; i < count; i++) {
        editor_button_rect(i, cx, cy, cw, ch, &x, &y, &width);
        is_default = front && i == editor_focus_button();
        if (editor_button_on(i)) {
            ui_draw_button(x, y, width, BUTTON_H, edit_buttons[i],
                           g_editor_buttons.down == i && g_editor_buttons.over,
                           is_default);
        } else {
            ui_draw_button_disabled(x, y, width, BUTTON_H, edit_buttons[i]);
        }
    }
}

static void
manager_draw(UiWindow *w)
{
    const ConnectionProfile *profile;
    const char *label;
    int cx, cy, cw, ch, i, x, y, selected;
    int lx, ly, lw, lh, bar_x, bar_y, bar_h, pressed, top;
    int status_r, status_l, name_r;
    GrColor fg, bg;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    manager_list_box(w, &lx, &ly, &lw, &lh);
    manager_bar_rect(w, &bar_x, &bar_y, &bar_h);
    status_r = bar_x - 1;
    status_l = status_r - 82;
    name_r = status_l - 8;
    GrBox(lx, ly, lx + lw - 1, ly + lh - 1, GrBlack());
    for (i = 0; i < ROWS; i++) {
        profile = connection_profile_at(g_top + i);
        if (profile == NULL) break;
        y = ly + 1 + i * ROW_H;
        selected = profile->id == g_selected;
        fg = selected ? GrWhite() : GrBlack();
        bg = selected ? GrBlack() : GrWhite();
        if (selected) {
            ui_fill_black(lx + 1, y, status_r, y + ROW_H - 1);
        }
        ui_clip_push(lx + 5, y, name_r, y + ROW_H - 1);
        ui_text_font(&GrFont_PC6x8, lx + 5, y + 4, profile->name, fg, bg);
        ui_clip_pop();
        if (app_connection_session(profile->id)) {
            ui_clip_push(status_l, y, status_r, y + ROW_H - 1);
            ui_text_font(&GrFont_PC6x8, status_l, y + 4, "Connected", fg, bg);
            ui_clip_pop();
        }
    }
    if (connection_profile_count() == 0) {
        ui_clip_push(lx + 5, ly + 1, status_r, ly + ROW_H);
        ui_text(lx + 5, ly + 2, "No saved connections", GrBlack(), GrWhite());
        ui_clip_pop();
    }
    pressed = 0;
    if (g_bar_over && g_bar_part == BAR_UP) {
        pressed = 1;
    } else if (g_bar_over && g_bar_part == BAR_DOWN) {
        pressed = 2;
    }
    top = g_bar_hold ? g_bar_hold_top : g_top;
    ui_draw_vscroll(bar_x, bar_y, bar_h, top, ROWS, connection_profile_count(),
                    pressed);
    for (i = 0; i < MANAGER_BUTTONS; i++) {
        x = cx + 10 + 103 * i;
        y = cy + ch - 32;
        if (manager_button_on(i)) {
            label = i == MANAGER_CONNECT && app_connection_session(g_selected)
                        ? "Disconnect"
                        : buttons[i];
            ui_draw_button(
                x, y, BUTTON_W, BUTTON_H, label,
                g_manager_buttons.down == i && g_manager_buttons.over,
                i == (g_manager_focus >= 0 ? g_manager_focus : MANAGER_CONNECT)
                    && ui_window_front() == (int)(w - ui_get()->windows));
        } else {
            ui_draw_button_disabled(x, y, BUTTON_W, BUTTON_H, buttons[i]);
        }
    }
}

static const UiTextField *
editor_edit_field(const UiWindow *w)
{
    return !w->pop_open && g_focus >= 0 && g_focus < FIELD_N ? &g_fields[g_focus]
                                                             : NULL;
}

static int
editor_capture(UiWindow *w, GrEvent *ev)
{
    int capacity;
    char *text;

    if (g_focus == TYPE_FOCUS) return type_key(w, ev);
    if (g_focus < 0 || g_focus >= FIELD_N) return 0;
    text = field_text(g_focus, &capacity);
    if (!ui_field_event(text, &g_fields[g_focus], ev)) return 0;
    ui_invalidate_window(w);
    return 1;
}

static void
editor_action(UiWindow *w, int button)
{
    if (!editor_button_on(button)) return;
    if (button >= EDIT_PEM_CHOOSE) {
        edit_pem(button);
        return;
    }
    if (button == EDIT_SAVE && !save_edit()) return;
    ui_close_window((int)(w - ui_get()->windows));
}

static int
editor_field_at(int cx, int cy, int cw, int mx, int my)
{
    int i;

    for (i = 0; i < FIELD_N; i++) {
        if (ui_in_rect(mx, my, cx + TYPE_X, cy + FIELD_TOP + i * FIELD_STEP, cw - 118,
                       FIELD_H)) {
            return i;
        }
    }
    return -1;
}

static int
editor_ibeam(UiWindow *w, int mx, int my)
{
    int cx, cy, cw, ch;

    if (w->pop_open) return 0;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    return editor_field_at(cx, cy, cw, mx, my) >= 0;
}

static int
editor_event(UiWindow *w, GrEvent *ev)
{
    int cx, cy, cw, ch, mx, my, x, y, width, i, hit, cap, step, tls;
    int enter, button;
    char *text;

    tls = draft_uses_tls();
    if (ev->type == GREV_KEY) {
        enter = ev->p1 == GrKey_Return || ev->p1 == '\r';
        step = ui_tab_direction(ev);
        if (step != 0) {
            editor_step_focus(step);
        } else if (enter || (ev->p1 == ' ' && g_focus >= PEM_CHOOSE_FOCUS)) {
            editor_action(w, editor_focus_button());
        } else if (tls && g_focus == CERT_FOCUS && ev->p1 == ' ') {
            g_draft.skip_certificate = !g_draft.skip_certificate;
        } else if (ev->p1 == GrKey_Escape) {
            editor_action(w, EDIT_CANCEL);
        } else {
            return 0;
        }
        if (w->in_use) {
            ui_invalidate_window(w);
        }
        return 1;
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (w->pop_open) {
        type_mouse(w, ev, cx + TYPE_X, cy + TYPE_Y, cw - 118);
        return 1;
    }
    if (ev->type == GREV_MMOVE && ui_get()->tracking == UI_TRACK_CARET
        && ui_get()->track_win == (int)(w - ui_get()->windows) && g_focus >= 0
        && g_focus < FIELD_N) {
        text = field_text(g_focus, &cap);
        ui_field_drag(text, &g_fields[g_focus], mx, ui_field_text_x(cx + TYPE_X));
        return 1;
    }
    hit = -1;
    for (i = 0; i < EDIT_BUTTONS; i++) {
        editor_button_rect(i, cx, cy, cw, ch, &x, &y, &width);
        if (editor_button_on(i) && ui_in_rect(mx, my, x, y, width, BUTTON_H)) {
            hit = i;
        }
    }
    if (tls
        && ui_in_rect(mx, my, cx + TYPE_X, cy + CERT_Y,
                      UI_CHECKBOX_SIZE + 8 + ui_text_width(CERT_LABEL), 16)) {
        hit = EDIT_BUTTONS;
    }
    button = track_button(w, ev, hit, &g_editor_buttons);
    if (button == EDIT_BUTTONS) {
        g_draft.skip_certificate = !g_draft.skip_certificate;
    } else if (button >= 0) {
        editor_action(w, button);
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        if (hit == EDIT_BUTTONS) {
            g_focus = CERT_FOCUS;
        } else if (hit >= EDIT_PEM_CHOOSE) {
            g_focus = PEM_CHOOSE_FOCUS + hit - EDIT_PEM_CHOOSE;
        } else if (hit == EDIT_SAVE) {
            g_focus = SAVE_FOCUS;
        } else if (hit == EDIT_CANCEL) {
            g_focus = CANCEL_FOCUS;
        }
        if (hit < 0
            && ui_in_rect(mx, my, cx + TYPE_X, cy + TYPE_Y, cw - 118, UI_BTN_H)) {
            type_open(w, 1);
            return 1;
        }
        i = editor_field_at(cx, cy, cw, mx, my);
        if (i >= 0) {
            g_focus = i;
            text = field_text(i, &cap);
            ui_field_press(text, &g_fields[i], mx, my, ui_field_text_x(cx + TYPE_X),
                           (long)ev->time, (ev->kbstat & GRKBS_SHIFT) != 0);
            ui_get()->tracking = UI_TRACK_CARET;
            ui_get()->track_win = (int)(w - ui_get()->windows);
        }
    }
    if (w->in_use) {
        ui_invalidate_window(w);
    }
    return 1;
}

static void
editor_show(UiWindow *manager, const ConnectionProfile *profile)
{
    UiWindow *w;
    UiState *ui;
    int idx, x, y;

    ui = ui_get();
    x = plat_clamp_int(manager->x + EDITOR_OFFSET, 0,
                       UI_SCREEN_W - MANAGER_W - UI_SHADOW);
    y = plat_clamp_int(manager->y + EDITOR_OFFSET, UI_MENUBAR_H,
                       UI_SCREEN_H - EDITOR_H - UI_SHADOW);
    idx =
        app_window_create(UI_WK_DIALOG, profile ? "Edit Connection" : "New Connection",
                          x, y, MANAGER_W, EDITOR_H);
    if (idx < 0) return;
    begin_edit(profile);
    g_editor_buttons.down = -1;
    g_editor_buttons.over = 0;
    w = &ui->windows[idx];
    w->modal_owner = manager;
    w->context_tag = HELP_CONNECTIONS;
    w->draw_content = editor_draw;
    w->capture_key = editor_capture;
    w->edit_field = editor_edit_field;
    w->event_content = editor_event;
    w->ibeam_at = editor_ibeam;
    w->pop_dismiss = type_dismiss;
    ui_invalidate_window(w);
}

/* Scrollbar and row hits. Footer buttons stay in manager_event. */
static int
manager_list_event(UiWindow *w, GrEvent *ev)
{
    int mx, my, lx, ly, lw, lh, bar_x;

    if (ev->type != GREV_MOUSE && ev->type != GREV_MMOVE) {
        return 0;
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    if (g_bar_part != 0) {
        if (ev->type == GREV_MMOVE) {
            manager_bar_move(w, mx, my);
        } else if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
            manager_bar_release();
        }
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED
        && manager_bar_press(w, mx, my)) {
        ui_invalidate_window(w);
        return 1;
    }
    manager_list_box(w, &lx, &ly, &lw, &lh);
    bar_x = lx + lw - UI_SCROLL_W;
    if (!ui_in_rect(mx, my, lx + 1, ly + 1, bar_x - (lx + 1), ROWS * ROW_H)) {
        return 0;
    }
    if (ev->type != GREV_MOUSE) {
        return 0;
    }
    if (ev->p1 == GRMOUSE_LB_PRESSED) {
        g_manager_buttons.down = -1;
        g_manager_buttons.over = 0;
        g_manager_focus = -1;
        select_row(g_top + (my - (ly + 1)) / ROW_H);
        ui_invalidate_window(w);
        return 1;
    }
    if (ev->p1 == GRMOUSE_LB_RELEASED) {
        ui_invalidate_window(w);
        return 1;
    }
    return 0;
}

static int
manager_event(UiWindow *w, GrEvent *ev)
{
    int cx, cy, cw, ch, mx, my, i, hit, row, button, step;
    int order[MANAGER_BUTTONS + 1], count;

    if (ev->type == GREV_KEY) {
        step = ui_tab_direction(ev);
        if (step != 0) {
            count = 0;
            if (connection_profile_count() > 0) {
                order[count++] = -1;
            }
            for (i = 0; i < MANAGER_BUTTONS; i++) {
                if (manager_button_on(i)) {
                    order[count++] = i;
                }
            }
            g_manager_focus = ui_focus_next(order, count, g_manager_focus, step);
        } else if (ev->p1 == GrKey_Return || ev->p1 == '\r'
                   || (ev->p1 == ' ' && g_manager_focus >= 0)) {
            manager_action(w, g_manager_focus >= 0 ? g_manager_focus : MANAGER_CONNECT);
        } else if (g_manager_focus >= 0) {
            return 0;
        } else if (ev->p1 == GrKey_Up) {
            select_row(selected_row() > 0 ? selected_row() - 1 : 0);
        } else if (ev->p1 == GrKey_Down) {
            row = selected_row() + 1;
            if (row < connection_profile_count()) {
                select_row(row);
            }
        } else if (ev->p1 == GrKey_Home) {
            select_row(0);
        } else if (ev->p1 == GrKey_End) {
            select_row(connection_profile_count() - 1);
        } else {
            return 0;
        }
    } else {
        if (manager_list_event(w, ev)) {
            return 1;
        }
        mx = (int)ev->p2;
        my = (int)ev->p3;
        ui_window_content_rect(w, &cx, &cy, &cw, &ch);
        hit = -1;
        for (i = 0; i < MANAGER_BUTTONS; i++) {
            if (manager_button_on(i)
                && ui_in_rect(mx, my, cx + 10 + 103 * i, cy + ch - 32, BUTTON_W,
                              BUTTON_H)) {
                hit = i;
            }
        }
        button = track_button(w, ev, hit, &g_manager_buttons);
        if (button >= 0) {
            manager_action(w, button);
        }
        if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED && hit >= 0) {
            g_manager_focus = hit;
        }
    }
    ui_invalidate_window(w);
    return 1;
}

static int
manager_wheel(UiWindow *w, int mx, int my, int dx, int dy)
{
    int x, y, bw, bh, top;

    (void)dx;
    manager_list_box(w, &x, &y, &bw, &bh);
    if (dy != 0 && ui_in_rect(mx, my, x, y, bw, bh)) {
        top = ui_wheel_rows(g_top, connection_profile_count(), ROWS, dy, 1);
        if (top != g_top) {
            g_top = top;
            ui_invalidate_window(w);
        }
    }
    return 1;
}

void
app_connections_show(void)
{
    UiWindow *w;
    UiState *ui;
    int i;

    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (ui->windows[i].in_use && ui->windows[i].draw_content == manager_draw) {
            ui_window_raise(i);
            return;
        }
    }
    i = app_window_create(UI_WK_DIALOG, "Manage Connections",
                          (UI_SCREEN_W - MANAGER_W) / 2, (UI_SCREEN_H - MANAGER_H) / 2,
                          MANAGER_W, MANAGER_H);
    if (i < 0) return;
    g_manager_buttons.down = -1;
    g_manager_buttons.over = 0;
    g_bar_part = 0;
    g_bar_over = 0;
    g_bar_hold = 0;
    g_bar_next = 0;
    g_bar_draw = NULL;
    g_top = 0;
    select_row(0);
    g_manager_focus = connection_profile_count() > 0 ? -1 : MANAGER_NEW;
    w = &ui->windows[i];
    w->has_grow = w->has_zoom = 0;
    w->context_tag = HELP_CONNECTIONS;
    w->draw_content = manager_draw;
    w->event_content = manager_event;
    w->on_wheel = manager_wheel;
    ui_invalidate_window(w);
    if (g_load_error) {
        ui_error("Cannot read CONNECT.INI.");
    }
}
