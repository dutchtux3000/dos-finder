#include <assert.h>
#include "../src/app/connections.c"

struct FtpSession {
    int id;
};

static UiState state;
static FtpSession first = {1}, second = {2};
static const ConnectionProfile profile = { .id = 1, .name = "Test FTP" };
static int answer, confirms, closed, disconnected, rebuilds;
static int progress_updates, progress_ends, list_calls, cancel_progress;
static int type_blinks;
static const void *progress_owner;

UiState *ui_get(void) { return &state; }
int ui_window_front(void) { return state.active_win; }
void ui_invalidate_window(const UiWindow *w) { assert(w == &state.windows[3]); }

void
ui_choice_blink(void (*paint)(int inverted, void *ctx), void *ctx)
{
    paint(0, ctx);
    paint(1, ctx);
    type_blinks++;
}

static void
test_type_pulldown(void)
{
    UiWindow *w;
    GrEvent ev;

    w = &state.windows[3];
    memset(&ev, 0, sizeof(ev));
    strcpy(g_draft.type, CONNECTION_TYPE_FTPS);
    ev.p1 = ' ';
    assert(type_key(w, &ev) && w->pop_open && g_type_hilite == 0);
    ev.p1 = GrKey_Down;
    assert(type_key(w, &ev) && g_type_hilite == 1);
    ev.p1 = GrKey_Escape;
    assert(type_key(w, &ev) && !w->pop_open && type_row(g_draft.type) == 0);
    assert(!type_blinks);

    type_open(w, 1);
    assert(state.tracking == UI_TRACK_BTN && state.track_win == 3);
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_RELEASED;
    ev.p2 = 105;
    ev.p3 = 104;
    type_mouse(w, &ev, 100, 100, 120);
    assert(w->pop_open && !g_type_armed && !type_blinks);

    ev.p3 = 100 + TYPE_ROW_H + 2;
    ev.p1 = GRMOUSE_LB_PRESSED;
    type_mouse(w, &ev, 100, 100, 120);
    ev.p1 = GRMOUSE_LB_RELEASED;
    type_mouse(w, &ev, 100, 100, 120);
    assert(!w->pop_open && type_row(g_draft.type) == 1 && type_blinks == 1);

    ev.p1 = GrKey_Up;
    assert(type_key(w, &ev) && w->pop_open);
    ev.p1 = GrKey_Return;
    assert(type_key(w, &ev) && !w->pop_open && type_row(g_draft.type) == 0);
    assert(type_blinks == 2);
    type_open(w, 1);
    ev.p3 = 100 + TYPE_COUNT * TYPE_ROW_H + 3;
    ev.p1 = GRMOUSE_LB_PRESSED;
    type_mouse(w, &ev, 100, 100, 120);
    assert(!w->pop_open && type_blinks == 2);
    state.tracking = UI_TRACK_NONE;
}

unsigned long
connection_path_id(const char *path)
{
    if (strncmp(path, "@1:/", 4) == 0) return 1;
    if (strncmp(path, "@2:/", 4) == 0) return 2;
    return 0;
}

const ConnectionProfile *
connection_profile_find(unsigned long id)
{
    return id == 1 ? &profile : NULL;
}

const char *
connection_path_remote(const char *path)
{
    assert(strncmp(path, "@1:", 3) == 0);
    return path + 3;
}

unsigned long
plat_msec(void)
{
    return 100;
}

int
ui_progress_show(const void *owner, const char *const *lines, int count,
                 unsigned long done, unsigned long total, int indeterminate, int cancelable)
{
    static const char *const titles[] = {
        "Connecting to Test FTP...", "Securing FTP connection...",
        "Signing in to FTP server...", "Opening FTP folder...", "Reading FTP folder..."
    };
    static const char *const details[] = {
        "/sub", "FTP command: AUTH", "FTP command: PASS", "FTP command: CWD", "FTP command: LIST"
    };

    assert(count == 2 && done == 0 && total == 0 && indeterminate && cancelable);
    if (progress_owner) assert(progress_owner == owner);
    progress_owner = owner;
    assert(progress_updates < 5);
    assert(strcmp(lines[0], titles[progress_updates]) == 0);
    assert(strcmp(lines[1], details[progress_updates]) == 0);
    progress_updates++;
    return 1;
}

int
ui_progress_cancelled(void)
{
    assert(progress_owner);
    return cancel_progress;
}

void
ui_progress_end(void)
{
    assert(progress_owner);
    progress_owner = NULL;
    progress_ends++;
}

int
ftp_list(FtpSession *session, const char *path, FolderListing *out, FsHooks *hooks,
         FtpCommandHook command)
{
    (void)out;
    assert(session == &first && strcmp(path, "/sub") == 0);
    assert(hooks && hooks->ctx == progress_owner && hooks->pump && command);
    list_calls++;
    command(hooks->ctx, "AUTH");
    command(hooks->ctx, "PASS");
    command(hooks->ctx, "CWD");
    command(hooks->ctx, "LIST");
    cancel_progress = 1;
    assert(hooks->pump(hooks->ctx));
    return FS_ERR_CANCEL;
}

static void
test_connection_progress(void)
{
    FolderListing listing;

    memset(&listing, 0, sizeof(listing));
    g_connecting_id = 1;
    assert(app_connection_list("@1:/sub", &listing) == FS_ERR_CANCEL);
    assert(progress_updates == 5 && progress_ends == 1 && list_calls == 1);
    assert(!progress_owner && !g_connecting_id);

    g_connecting_id = 1;
    progress_updates = 0;
    assert(app_connection_list("@1:/sub", &listing) == FS_ERR_CANCEL);
    assert(progress_updates == 1 && progress_ends == 2 && list_calls == 1);
}

int
ui_confirm(const char *message, const char *cancel, const char *proceed)
{
    assert(strcmp(message, "Disconnect from Test FTP?") == 0);
    assert(strcmp(cancel, "Cancel") == 0 && strcmp(proceed, "Disconnect") == 0);
    confirms++;
    return answer;
}

int
ui_close_window(int idx)
{
    assert(idx == 0 || idx == 1);
    assert(state.windows[idx].in_use);
    state.windows[idx].in_use = 0;
    closed++;
    return 1;
}

void ftp_close(FtpSession *session) { assert(session == &first); disconnected++; }
void desktop_rebuild(void) { rebuilds++; }
void ui_mark_dirty(void) { state.dirty = 1; }

int
main(void)
{
    FolderView root = { .path = "@1:/" };
    FolderView sub = { .path = "@1:/sub" };
    FolderView other = { .path = "@2:/" };
    UiWindow *w;

    g_live[0].id = 1; g_live[0].ftp = &first;
    g_live[1].id = 2; g_live[1].ftp = &second;
    test_connection_progress();
    test_type_pulldown();
    state.windows[0].in_use = state.windows[1].in_use = state.windows[2].in_use = 1;
    state.windows[0].kind = state.windows[1].kind = state.windows[2].kind = UI_WK_FOLDER;
    state.windows[0].model = &root;
    state.windows[1].model = &sub;
    state.windows[2].model = &other;

    state.active_win = 1;
    assert(app_connection_eject_target() == 1);
    state.active_win = -1;
    state.ndesk = 2;
    state.desk[0].selected = 1;
    app_desktop_item(0)->connection = 1;
    assert(app_connection_eject_target() == 1);
    state.desk[1].selected = 1;
    assert(app_connection_eject_target() == 0);
    state.desk[1].selected = 0;

    w = &state.windows[3];
    w->in_use = 1;
    w->kind = UI_WK_DIALOG;
    state.active_win = 3;
    g_selected = 1;
    assert(app_connection_eject_target() == 0);
    w->context_tag = HELP_CONNECTIONS;
    assert(app_connection_eject_target() == 1);
    g_selected = 3;
    assert(app_connection_eject_target() == 0);
    g_selected = 1;

    answer = 1;
    app_connection_eject(app_connection_eject_target());
    assert(confirms == 1 && !closed && !disconnected && !rebuilds);
    assert(app_connection_eject_target() == 1);
    answer = 2;
    app_connection_eject(app_connection_eject_target());
    assert(confirms == 2 && closed == 2 && disconnected == 1 && rebuilds == 1);
    assert(state.windows[2].in_use && app_connection_session(2) == &second);
    assert(app_connection_eject_target() == 0 && state.dirty);
    puts("FTP connections: type pulldown, progress, and Eject passed");
    return 0;
}
