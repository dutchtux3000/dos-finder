#include "ui/finderui.h"
#include <mgrxkeys.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app/app.h"
#include "app/connections.h"
#include "app/desktop_model.h"
#include "app/session.h"
#include "app/window.h"
#include "help/topics.h"
#include "platform/plat.h"

#define MANAGER_W 432
#define MANAGER_H 243
#define ROW_H 16
#define ROWS 10
#define FIELD_N 5
#define TYPE_FOCUS FIELD_N
#define TYPE_X 105
#define TYPE_Y 8
#define TYPE_ROW_H 15
#define FIELD_TOP 40

static const struct {
    const char *value, *label;
} connection_types[] = {
    { CONNECTION_TYPE_FTPS, "FTP (explicit TLS)" },
    { CONNECTION_TYPE_FTP, "FTP (no TLS)" }
};

#define TYPE_COUNT ((int)(sizeof(connection_types) / sizeof(connection_types[0])))

typedef struct {
    unsigned long id;
    FtpSession *ftp;
} LiveConnection;

static LiveConnection g_live[APP_MAX_FOLDER_WINDOWS];
static unsigned long g_selected;
static unsigned long g_connecting_id;
static int g_top, g_editing, g_focus, g_down, g_over;
static int g_type_hilite, g_type_armed, g_type_opening_click;
static int g_load_error;
static ConnectionProfile g_draft;
static char g_port[6];
static UiTextField g_fields[FIELD_N];

static const char *const labels[] = {"Name", "Host", "Port", "Folder", "Username"};
static const char *const buttons[] = {"New", "Edit", "Delete", "Connect"};
static const char *const edit_buttons[] = {"Cancel", "Save"};

static int
type_row(const char *type)
{
    int i;

    for (i = 0; i < TYPE_COUNT; i++)
        if (strcmp(type, connection_types[i].value) == 0)
            return i;
    return -1;
}

static const char *
type_label(void *ctx, int index)
{
    (void)ctx;
    return connection_types[index].label;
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
        if (g_live[i].id == id)
            return g_live[i].ftp;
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
    if (plat_msec() - progress->refreshed >= 100)
        show_list_progress(progress);
    return ui_progress_cancelled();
}

static void
show_list_command(void *ctx, const char *verb)
{
    FtpListProgress *progress;

    progress = ctx;
    if (strcmp(verb, "AUTH") == 0)
        progress->title = "Securing FTP connection...";
    else if (strcmp(verb, "USER") == 0 || strcmp(verb, "PASS") == 0
             || strcmp(verb, "ACCT") == 0)
        progress->title = "Signing in to FTP server...";
    else if (strcmp(verb, "CWD") == 0 || strcmp(verb, "CDUP") == 0)
        progress->title = "Opening FTP folder...";
    else if (strcmp(verb, "LIST") == 0)
        progress->title = "Reading FTP folder...";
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
    if (session == NULL)
        return FTP_ERR_CLOSED;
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
        if (poll_list_progress(&progress)) err = FS_ERR_CANCEL;
        else err = ftp_list(session, remote, listing, &hooks, show_list_command);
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
        if (g_live[i].ftp != NULL)
            n++;
    }
    return n;
}

const ConnectionProfile *
app_connection_at(int index)
{
    int i;

    for (i = 0; i < APP_MAX_FOLDER_WINDOWS; i++) {
        if (g_live[i].ftp != NULL && index-- == 0)
            return connection_profile_find(g_live[i].id);
    }
    return NULL;
}

static unsigned long
window_id(const UiWindow *w)
{
    const FolderView *view;

    if (!w->in_use || w->kind != UI_WK_FOLDER || w->model == NULL)
        return 0;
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

    for (i = 0; i < APP_MAX_FOLDER_WINDOWS; i++)
        disconnect_slot(i);
}

static void
clear_password(char *password, size_t len)
{
    volatile char *p;

    p = password;
    while (len-- != 0)
        *p++ = '\0';
}

static int
connect_profile(const ConnectionProfile *profile, const char *path, int x, int y)
{
    char message[UI_MSG_N], password[UI_FIELD_N], start[FS_PATH_N];
    UiTextField options;
    FolderListing listing;
    int i, slot, err, idx, restoring_subfolder;

    slot = -1;
    for (i = 0; i < APP_MAX_FOLDER_WINDOWS; i++) {
        if (g_live[i].ftp == NULL) {
            slot = i;
            break;
        }
    }
    if (slot < 0 || fs_volume_count() + app_connections_active_count() >= UI_MAX_DESK_ICONS - 1
        || ui_count_kind(UI_WK_FOLDER) >= APP_MAX_FOLDER_WINDOWS) {
        ui_error("There is no room for another connection.");
        return -1;
    }
    err = ftp_network_probe();
    if (err) {
        ui_error(ftp_error(err));
        return -1;
    }
    if (type_row(profile->type) < 0) {
        ui_error(ftp_error(FTP_ERR_TYPE));
        return -1;
    }
    password[0] = '\0';
    if (profile->user[0]) {
        memset(&options, 0, sizeof(options));
        options.maxlen = sizeof(password) - 1;
        options.masked = 1;
        snprintf(message, sizeof(message), "Password for %s:", profile->name);
        if (!ui_prompt_field(message, "Connect", "", password, sizeof(password),
                             &options, NULL, NULL))
            return -1;
    }
    ui_cursor_begin_wait();
    err = ftp_open(profile, password, &g_live[slot].ftp);
    clear_password(password, sizeof(password));
    ui_cursor_end_wait();
    if (err) {
        ui_error(ftp_error(err));
        return -1;
    }
    g_live[slot].id = profile->id;
    g_connecting_id = profile->id;
    restoring_subfolder = strcmp(connection_path_remote(path), profile->folder) != 0;
    if (restoring_subfolder) {
        memset(&listing, 0, sizeof(listing));
        err = connection_path_make(start, sizeof(start), profile->id, profile->folder);
        if (!err) err = app_connection_list(start, &listing);
        fs_listing_clear(&listing);
        if (err && err != FS_ERR_TOOMANY) {
            g_connecting_id = 0;
            disconnect_slot(slot);
            if (err != FS_ERR_CANCEL) ui_error(ftp_error(err));
            return -1;
        }
    }
    idx = app_open_folder(path, x, y);
    g_connecting_id = 0;
    if (idx < 0 && !restoring_subfolder) {
        disconnect_slot(slot);
        return -1;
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
    if (connection_path_make(logical, sizeof(logical), id, p->folder) != 0)
        return -1;
    if (app_connection_session(id) == NULL)
        return connect_profile(p, logical, -1, -1);

    if (!raise_existing) return app_open_folder(logical, -1, -1);
    top = -1;
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (window_id(&ui->windows[i]) == id
            && (top < 0 || ui->windows[i].z > ui->windows[top].z))
            top = i;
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
    if (profile == NULL)
        return -1;
    if (app_connection_session(id) != NULL)
        return app_open_folder(logical, x, y);
    if (!ask)
        return -1;
    snprintf(message, sizeof(message), "Reconnect to %s?", profile->name);
    if (ui_confirm(message, "Skip", "Reconnect") != 2)
        return -1;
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
            ? g_selected : window_id(w);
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
    if (profile == NULL || app_connection_session(id) == NULL)
        return;
    snprintf(message, sizeof(message), "Disconnect from %s?", profile->name);
    if (ui_confirm(message, "Cancel", "Disconnect") != 2)
        return;
    ui = ui_get();
    for (i = 0; i < UI_MAX_WINDOWS; i++) {
        if (window_id(&ui->windows[i]) == id)
            ui_close_window(i);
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
    case 0: out = g_draft.name; *capacity = sizeof(g_draft.name); break;
    case 1: out = g_draft.host; *capacity = sizeof(g_draft.host); break;
    case 2: out = g_port; *capacity = sizeof(g_port); break;
    case 3: out = g_draft.folder; *capacity = sizeof(g_draft.folder); break;
    default: out = g_draft.user; *capacity = sizeof(g_draft.user); break;
    }
    return out;
}

static int
selected_row(void)
{
    int i;

    for (i = 0; i < connection_profile_count(); i++) {
        if (connection_profile_at(i)->id == g_selected)
            return i;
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
    if (row < g_top) g_top = row;
    if (row >= g_top + ROWS) g_top = row - ROWS + 1;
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
    if (profile) g_draft = *profile;
    snprintf(g_port, sizeof(g_port), "%u", g_draft.port);
    memset(g_fields, 0, sizeof(g_fields));
    for (i = 0; i < FIELD_N; i++) {
        text = field_text(i, &capacity);
        strcpy(value, text);
        ui_field_set(text, &g_fields[i], value, 0, capacity);
    }
    g_editing = 1;
    g_focus = TYPE_FOCUS;
}

static void
save_edit(void)
{
    const ConnectionProfile *old;
    unsigned long port;
    size_t folder_len;
    char *end;
    int err;

    port = strtoul(g_port, &end, 10);
    if (!g_port[0] || g_port[strspn(g_port, "0123456789")] || *end
        || port < 1 || port > 65535) {
        ui_error("Enter a port from 1 to 65535.");
        return;
    }
    g_draft.port = (unsigned)port;
    folder_len = strlen(g_draft.folder);
    while (folder_len > 1 && g_draft.folder[folder_len - 1] == '/')
        g_draft.folder[--folder_len] = '\0';
    old = connection_profile_find(g_draft.id);
    if (old && app_connection_session(old->id)
        && (strcmp(old->type, g_draft.type) || strcmp(old->host, g_draft.host)
            || strcmp(old->folder, g_draft.folder)
            || strcmp(old->user, g_draft.user) || old->port != g_draft.port)) {
        ui_error("Eject this connection before changing its server settings.");
        return;
    }
    err = connection_profile_save(&g_draft);
    if (err) {
        ui_error(err == EINVAL ? "Enter a name, a host, and an absolute folder path."
                               : ftp_error(err));
        return;
    }
    if (!g_draft.id)
        select_row(connection_profile_count() - 1);
    desktop_rebuild();
    g_editing = 0;
}

static int
button_on(int index)
{
    if (g_editing) return 1;
    if (index == 0) return !g_load_error && connection_profile_count() < CONNECTION_PROFILE_MAX;
    return selected_row() >= 0;
}

static void
manager_action(int button)
{
    const ConnectionProfile *profile;
    char message[UI_MSG_N];
    int err, row;

    if (!button_on(button))
        return;
    if (g_editing) {
        if (!button) g_editing = 0;
        else save_edit();
        return;
    }
    profile = connection_profile_find(g_selected);
    if (button == 0 || button == 1) begin_edit(button == 0 ? NULL : profile);
    else if (button == 2) {
        if (app_connection_session(profile->id)) {
            ui_error("Eject this connection before deleting it.");
            return;
        }
        snprintf(message, sizeof(message), "Delete the connection %s?", profile->name);
        if (ui_confirm(message, "Cancel", "Delete") == 2) {
            row = selected_row();
            err = connection_profile_delete(profile->id);
            if (err) ui_error(ftp_error(err));
            else if (!connection_profile_at(row)) select_row(row - 1);
            else select_row(row);
        }
    } else if (app_connection_open(profile->id, 1) >= 0) {
        ui_mark_dirty();
    }
}

static void
type_dismiss(UiWindow *w)
{
    w->pop_open = 0;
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
    ui_invalidate_window(choice->window);
}

static void
type_choose(UiWindow *w, int row)
{
    TypeChoice choice;

    choice.window = w;
    choice.row = row;
    ui_choice_blink(type_blink, &choice);
    strcpy(g_draft.type, connection_types[row].value);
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
type_open(UiWindow *w, int mouse)
{
    g_focus = TYPE_FOCUS;
    w->pop_open = 1;
    g_type_armed = 0;
    g_type_opening_click = mouse;
    g_type_hilite = mouse ? -1 : type_row(g_draft.type);
    if (mouse) type_arm(w);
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
            || (key != ' ' && key != GrKey_Up && key != GrKey_Down))
            return 0;
        type_open(w, 0);
        if (key == ' ') return 1;
    }
    g_type_armed = g_type_opening_click = 0;
    row = g_type_hilite;
    if (key == GrKey_Escape || key == 27) {
        type_dismiss(w);
    } else if (key == GrKey_Return || key == '\r' || key == '\n') {
        if (row >= 0) type_choose(w, row);
    } else if (key == GrKey_Up || key == GrKey_Down
               || key == GrKey_Home || key == GrKey_End) {
        if (key == GrKey_Home || (key == GrKey_Down && row < 0)) row = 0;
        else if (key == GrKey_End || row < 0) row = TYPE_COUNT - 1;
        else if (key == GrKey_Up && row > 0) row--;
        else if (key == GrKey_Down && row + 1 < TYPE_COUNT) row++;
        g_type_hilite = row;
        ui_invalidate_window(w);
    }
    return 1;
}

static void
type_mouse(UiWindow *w, GrEvent *ev, int x, int y, int width)
{
    int row, on_button;

    row = ui_choice_row_at(x, y, width, TYPE_ROW_H, TYPE_COUNT, 0, TYPE_COUNT,
                           (int)ev->p2, (int)ev->p3);
    on_button = ui_in_rect((int)ev->p2, (int)ev->p3, x, y, width, UI_BTN_H);
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        if (row < 0) {
            type_dismiss(w);
        } else {
            g_type_hilite = row;
            g_type_opening_click = 0;
            type_arm(w);
            ui_invalidate_window(w);
        }
    } else if (ev->type == GREV_MMOVE) {
        if (g_type_opening_click && (row == 0 || on_button)) row = -1;
        if (row != g_type_hilite) {
            g_type_hilite = row;
            ui_invalidate_window(w);
        }
    } else if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED && g_type_armed) {
        g_type_armed = 0;
        if (g_type_opening_click && (row == 0 || on_button)) {
            g_type_opening_click = 0;
            return;
        }
        if (row >= 0) type_choose(w, row);
        else type_dismiss(w);
    }
}

static void
manager_draw(UiWindow *w)
{
    char text[41], status[20], *value;
    const ConnectionProfile *profile;
    int cx, cy, cw, ch, i, y, selected, capacity, front;
    GrColor fg, bg;

    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (g_editing) {
        ui_text(cx + 12, cy + 12, "Type", GrBlack(), GrWhite());
        selected = type_row(g_draft.type);
        front = ui_window_front() == (int)(w - ui_get()->windows);
        ui_draw_popup(cx + TYPE_X, cy + TYPE_Y, cw - 118, UI_BTN_H,
                      selected >= 0 ? type_label(NULL, selected) : "", w->pop_open,
                      front && g_focus == TYPE_FOCUS);
        for (i = 0; i < FIELD_N; i++) {
            y = cy + FIELD_TOP + i * 26;
            ui_text(cx + 12, y + 3, labels[i], GrBlack(), GrWhite());
            value = field_text(i, &capacity);
            g_fields[i].focused = g_focus == i && front;
            ui_field_draw(cx + 105, y, cw - 118, 20, value, &g_fields[i]);
        }
    } else {
        GrBox(cx + 8, cy + 8, cx + cw - 9, cy + 9 + ROWS * ROW_H, GrBlack());
        for (i = 0; i < ROWS; i++) {
            profile = connection_profile_at(g_top + i);
            if (profile == NULL) break;
            y = cy + 9 + i * ROW_H;
            selected = profile->id == g_selected;
            fg = selected ? GrWhite() : GrBlack();
            bg = selected ? GrBlack() : GrWhite();
            if (selected) ui_fill_black(cx + 9, y, cx + cw - 10, y + ROW_H - 1);
            snprintf(text, sizeof(text), "%.39s", profile->name);
            ui_text(cx + 13, y + 1, text, fg, bg);
            strcpy(status, app_connection_session(profile->id) ? "Connected" : "");
            ui_text(cx + cw - 93, y + 1, status, fg, bg);
        }
        if (connection_profile_count() == 0)
            ui_text(cx + 13, cy + 10, "No saved connections", GrBlack(), GrWhite());
    }
    for (i = 0; i < (g_editing ? 2 : 4); i++) {
        y = cx + 10 + 103 * (g_editing ? i + 2 : i);
        if (button_on(i))
            ui_draw_button(y, cy + ch - 32, 94, 22, g_editing ? edit_buttons[i] : buttons[i],
                           g_down == i && g_over, i == (g_editing ? 1 : 3));
        else
            ui_draw_button_disabled(y, cy + ch - 32, 94, 22, buttons[i]);
    }
    if (w->pop_open)
        ui_draw_choice_list(cx + TYPE_X, cy + TYPE_Y, cw - 118, TYPE_ROW_H,
                            TYPE_COUNT, 0, TYPE_COUNT, type_row(g_draft.type),
                            g_type_hilite, type_label, NULL);
}

static int
manager_capture(UiWindow *w, GrEvent *ev)
{
    int capacity, extend;
    long key;
    char *text;

    if (!g_editing) return 0;
    if (g_focus == TYPE_FOCUS) return type_key(w, ev);
    if (ev->kbstat & GRKBS_ALT)
        return 0;
    if ((ev->kbstat & GRKBS_CTRL) && ev->p1 != GrKey_Control_A
        && ev->p1 != GrKey_Control_C && ev->p1 != GrKey_Control_X
        && ev->p1 != GrKey_Control_V && ev->p1 != GrKey_Control_Backspace)
        return 0;
    extend = 0;
    key = ui_field_map_nav(ev->p1, &extend);
    text = field_text(g_focus, &capacity);
    if (!ui_field_key(text, &g_fields[g_focus], key, extend))
        return 0;
    ui_invalidate_window(w);
    return 1;
}

static int
manager_event(UiWindow *w, GrEvent *ev)
{
    int cx, cy, cw, ch, mx, my, i, hit, row, cap;
    char *text;

    if (ev->type == GREV_KEY) {
        if (ev->p1 == GrKey_Return || ev->p1 == '\r')
            manager_action(g_editing ? 1 : 3);
        else if (g_editing && (ev->p1 == GrKey_Tab || ev->p1 == GrKey_BackTab))
            g_focus = (g_focus + ((ev->kbstat & GRKBS_SHIFT) || ev->p1 == GrKey_BackTab
                                 ? FIELD_N : 1)) % (FIELD_N + 1);
        else if (g_editing && ev->p1 == GrKey_Escape)
            g_editing = 0;
        else if (!g_editing && ev->p1 == GrKey_Up)
            select_row(selected_row() > 0 ? selected_row() - 1 : 0);
        else if (!g_editing && ev->p1 == GrKey_Down) {
            row = selected_row() + 1;
            if (row < connection_profile_count()) select_row(row);
        } else if (!g_editing && ev->p1 == GrKey_Home) select_row(0);
        else if (!g_editing && ev->p1 == GrKey_End) select_row(connection_profile_count() - 1);
        else return 0;
        ui_invalidate_window(w);
        return 1;
    }
    mx = (int)ev->p2;
    my = (int)ev->p3;
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    if (w->pop_open) {
        type_mouse(w, ev, cx + TYPE_X, cy + TYPE_Y, cw - 118);
        return 1;
    }
    hit = -1;
    for (i = 0; i < (g_editing ? 2 : 4); i++) {
        if (button_on(i) && ui_in_rect(mx, my, cx + 10 + 103 * (g_editing ? i + 2 : i),
                                      cy + ch - 32, 94, 22))
            hit = i;
    }
    if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_PRESSED) {
        g_down = hit;
        g_over = hit >= 0;
        if (hit >= 0) {
            ui_get()->tracking = UI_TRACK_BTN;
            ui_get()->track_win = (int)(w - ui_get()->windows);
        } else if (!g_editing && ui_in_rect(mx, my, cx + 9, cy + 9, cw - 18, ROWS * ROW_H)) {
            row = g_top + (my - cy - 9) / ROW_H;
            select_row(row);
        } else if (g_editing) {
            if (ui_in_rect(mx, my, cx + TYPE_X, cy + TYPE_Y, cw - 118, UI_BTN_H)) {
                type_open(w, 1);
                return 1;
            }
            for (i = 0; i < FIELD_N; i++) {
                if (ui_in_rect(mx, my, cx + 105, cy + FIELD_TOP + i * 26, cw - 118, 20)) {
                    g_focus = i;
                    text = field_text(i, &cap);
                    ui_field_press(text, &g_fields[i], mx, my, ui_field_text_x(cx + 105),
                                   (long)ev->time, (ev->kbstat & GRKBS_SHIFT) != 0);
                    break;
                }
            }
        }
    } else if (ev->type == GREV_MMOVE && g_down >= 0) {
        g_over = g_down == hit;
    } else if (ev->type == GREV_MOUSE && ev->p1 == GRMOUSE_LB_RELEASED) {
        i = g_down;
        g_down = -1;
        g_over = 0;
        if (i >= 0 && i == hit) manager_action(i);
    } else return 0;
    ui_invalidate_window(w);
    return 1;
}

static int
manager_wheel(UiWindow *w, int mx, int my, int dx, int dy)
{
    int last;

    (void)mx; (void)my; (void)dx;
    if (g_editing) return 0;
    last = connection_profile_count() - ROWS;
    if (last < 0) last = 0;
    g_top += dy;
    if (g_top < 0) g_top = 0;
    if (g_top > last) g_top = last;
    ui_invalidate_window(w);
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
    g_editing = 0;
    g_down = -1;
    g_top = 0;
    select_row(0);
    w = &ui->windows[i];
    w->has_grow = w->has_zoom = 0;
    w->context_tag = HELP_CONNECTIONS;
    w->draw_content = manager_draw;
    w->capture_key = manager_capture;
    w->event_content = manager_event;
    w->pop_dismiss = type_dismiss;
    w->on_wheel = manager_wheel;
    ui_invalidate_window(w);
    if (g_load_error)
        ui_error("Cannot read CONNECT.INI.");
}
