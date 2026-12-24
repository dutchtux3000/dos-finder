#include <assert.h>
#include "../src/shell/connections.c"

struct FtpSession {
    int id;
};

static UiState state;
static FtpSession first = {1}, second = {2};
static const ConnectionProfile profile = {.id = 1, .name = "Test FTP"};
static int answer, confirms, closed, disconnected, rebuilds;
static int progress_updates, progress_ends, list_calls, cancel_progress;
static int type_blinks;
static const void *progress_owner;
static const char *picked_file;
static int errors;

static GrVideoMode screen = {.width = 640, .height = 480};
static const struct _GR_driverInfo driver = {.curmode = &screen};
const struct _GR_driverInfo *const GrDriverInfo = &driver;
static int popup_draws;

void __wrap_ui_draw_choice_list(int x, int y, int w, int h, int count, int top,
                                int rows, int selected, int hilite, UiChoiceLabel label,
                                void *ctx);

void
__wrap_ui_draw_choice_list(int x, int y, int w, int h, int count, int top, int rows,
                           int selected, int hilite, UiChoiceLabel label, void *ctx)
{
    UiWindow *window;

    window = &state.windows[3];
    assert(x == window->pop_x && y == window->pop_y && w == window->pop_w);
    assert(h == TYPE_ROW_H && count == TYPE_COUNT && rows == count && top == 0);
    assert(selected == 0 && hilite == 0 && strstr(label(ctx, 0), "TLS"));
    popup_draws++;
}

void
ui_invalidate(int x, int y, int w, int h)
{
    assert(x >= 0 && y >= 0 && w > 0 && h > 0);
}

UiState *
ui_get(void)
{
    return &state;
}
void
ui_invalidate_window(const UiWindow *w)
{
    assert(w == &state.windows[3]);
}

int
fileui_pick_file(char *out, int n)
{
    if (picked_file == NULL) return 0;
    assert((int)strlen(picked_file) < n);
    strcpy(out, picked_file);
    return 1;
}

int
fs_zip_is_inside(const char *path)
{
    return strstr(path, "/CERTS.ZIP/") != NULL;
}

void
ui_error(const char *message)
{
    assert(strstr(message, "local PEM file"));
    errors++;
}

static void
test_editor_cursor(void)
{
    UiWindow w = {.x = 32, .y = 48, .w = MANAGER_W, .h = EDITOR_H};
    int cx, cy, cw, ch, x, y, i;

    ui_window_content_rect(&w, &cx, &cy, &cw, &ch);
    x = cx + TYPE_X;
    for (i = 0; i < FIELD_N; i++) {
        y = cy + FIELD_TOP + i * FIELD_STEP;
        assert(editor_ibeam(&w, x, y));
        assert(editor_ibeam(&w, x + cw - 119, y + FIELD_H - 1));
        assert(!editor_ibeam(&w, x - 1, y));
        assert(!editor_ibeam(&w, x, y + FIELD_H));
    }
    assert(!editor_ibeam(&w, x, cy + TYPE_Y));
    assert(!editor_ibeam(&w, x, cy + PEM_Y));
    w.pop_open = 1;
    assert(!editor_ibeam(&w, x, cy + FIELD_TOP));
}

static void
test_pem_editor(void)
{
    int cw, ch, x, y, width, clear_x, clear_y, clear_w, footer_y;

    cw = MANAGER_W - 2 * UI_FRAME;
    ch = EDITOR_H - 2 * UI_FRAME - UI_TITLEBAR_H;
    editor_button_rect(EDIT_PEM_CHOOSE, 0, 0, cw, ch, &x, &y, &width);
    editor_button_rect(EDIT_PEM_CLEAR, 0, 0, cw, ch, &clear_x, &clear_y, &clear_w);
    assert(x > TYPE_X + PEM_GAP && y == PEM_Y && width == PEM_DOTS_W);
    assert(clear_x == x + width + PEM_GAP && clear_y == y && clear_w == PEM_CLEAR_W);
    editor_button_rect(EDIT_SAVE, 0, 0, cw, ch, &x, &footer_y, &width);
    assert(footer_y > y + BUTTON_H);
    strcpy(g_draft.type, CONNECTION_TYPE_FTPS);
    assert(editor_button_on(EDIT_PEM_CHOOSE) && !editor_button_on(EDIT_PEM_CLEAR));
    picked_file = "C:/Certificates/Local CA.pem";
    edit_pem(EDIT_PEM_CHOOSE);
    assert(strcmp(g_draft.certificate, picked_file) == 0);
    assert(editor_button_on(EDIT_PEM_CLEAR));
    picked_file = NULL;
    edit_pem(EDIT_PEM_CHOOSE);
    assert(strcmp(g_draft.certificate, "C:/Certificates/Local CA.pem") == 0);
    picked_file = "C:/CERTS.ZIP/Other.pem";
    edit_pem(EDIT_PEM_CHOOSE);
    assert(errors == 1
           && strcmp(g_draft.certificate, "C:/Certificates/Local CA.pem") == 0);
    edit_pem(EDIT_PEM_CLEAR);
    assert(!g_draft.certificate[0] && g_focus == PEM_CHOOSE_FOCUS);
    strcpy(g_draft.type, CONNECTION_TYPE_FTP);
    assert(!editor_button_on(EDIT_PEM_CHOOSE) && !editor_button_on(EDIT_PEM_CLEAR));
}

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
    int cx, cy, cw, ch;

    w = &state.windows[3];
    *w = (UiWindow){.x = 32, .y = 48, .w = MANAGER_W, .h = EDITOR_H};
    ui_window_content_rect(w, &cx, &cy, &cw, &ch);
    memset(&ev, 0, sizeof(ev));
    strcpy(g_draft.type, CONNECTION_TYPE_FTPS);
    ev.p1 = ' ';
    assert(type_key(w, &ev) && w->pop_open && g_type_hilite == 0);
    assert(w->draw_popup && w->pop_h == TYPE_COUNT * TYPE_ROW_H + 2);
    w->draw_popup(w);
    assert(popup_draws == 1);
    ev.p1 = GrKey_Down;
    assert(type_key(w, &ev) && g_type_hilite == 1);
    ev.p1 = GrKey_Escape;
    assert(type_key(w, &ev) && !w->pop_open && type_row(g_draft.type) == 0);
    assert(!type_blinks);

    g_draft.skip_certificate = 1;
    type_open(w, 1);
    assert(state.tracking == UI_TRACK_BTN && state.track_win == 3);
    ev.type = GREV_MOUSE;
    ev.p1 = GRMOUSE_LB_RELEASED;
    ev.p2 = w->pop_x + 5;
    ev.p3 = w->pop_y + 4;
    type_mouse(w, &ev, cx + TYPE_X, cy + TYPE_Y, cw - 118);
    assert(w->pop_open && !g_type_armed && !type_blinks);

    ev.p3 = w->pop_y + TYPE_ROW_H + 2;
    ev.p1 = GRMOUSE_LB_PRESSED;
    type_mouse(w, &ev, cx + TYPE_X, cy + TYPE_Y, cw - 118);
    ev.p1 = GRMOUSE_LB_RELEASED;
    type_mouse(w, &ev, cx + TYPE_X, cy + TYPE_Y, cw - 118);
    assert(!w->pop_open && type_row(g_draft.type) == 1 && type_blinks == 1);
    assert(!g_draft.skip_certificate);

    ev.p1 = GrKey_Up;
    assert(type_key(w, &ev) && w->pop_open);
    ev.p1 = GrKey_Return;
    assert(type_key(w, &ev) && !w->pop_open && type_row(g_draft.type) == 0);
    assert(type_blinks == 2);
    type_open(w, 1);
    ev.p3 = w->pop_y + w->pop_h + 1;
    ev.p1 = GRMOUSE_LB_PRESSED;
    type_mouse(w, &ev, cx + TYPE_X, cy + TYPE_Y, cw - 118);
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

static ConnectionProfile g_profiles[CONNECTION_PROFILE_MAX];
static int g_profile_n;
static int g_live_scroll = 1;
static long g_now;

int
connection_profile_count(void)
{
    return g_profile_n;
}

const ConnectionProfile *
connection_profile_at(int index)
{
    if (index < 0 || index >= g_profile_n) {
        return NULL;
    }
    return &g_profiles[index];
}

int
ui_live_scroll(void)
{
    return g_live_scroll;
}

long
GrMsecTime(void)
{
    return g_now;
}

static void
scroll_draw(UiWindow *w)
{
    (void)w;
}

static void
fill_profiles(int n)
{
    int i;

    assert(n >= 0 && n <= CONNECTION_PROFILE_MAX);
    for (i = 0; i < n; i++) {
        memset(&g_profiles[i], 0, sizeof(g_profiles[i]));
        g_profiles[i].id = (unsigned long)(i + 1);
        strcpy(g_profiles[i].name, "Remote");
    }
    g_profile_n = n;
}

static void
scroll_mouse(UiWindow *w, int type, long button, int x, int y)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = type;
    ev.p1 = button;
    ev.p2 = x;
    ev.p3 = y;
    assert(manager_list_event(w, &ev));
}

static void
test_manager_scroll(UiWindow *w)
{
    int x, y, bw, bh, bx, by, bar_h;
    int track, thumb, range, pos;

    w->x = 40;
    w->y = 30;
    w->w = MANAGER_W;
    w->h = MANAGER_H;
    w->has_scroll = 0;
    w->has_info = 0;
    w->in_use = 1;
    w->draw_content = scroll_draw;
    state.active_win = 3;
    state.tracking = UI_TRACK_NONE;
    g_bar_part = 0;
    g_bar_over = 0;
    g_bar_hold = 0;
    g_bar_next = 0;
    g_top = 0;
    g_now = 1000;
    g_live_scroll = 1;
    fill_profiles(3);
    g_selected = 1;
    manager_list_box(w, &x, &y, &bw, &bh);
    manager_bar_rect(w, &bx, &by, &bar_h);
    assert(bar_h == bh);
    assert(bx == x + bw - UI_SCROLL_W);
    assert(bx + UI_SCROLL_W == x + bw);

    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, bx + 2, by + 2);
    assert(g_top == 0 && g_bar_part == BAR_UP);
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, bx + 2, by + 2);
    assert(g_bar_part == 0 && g_top == 0);

    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, x + 4, y + 1 + 2 * ROW_H);
    assert(g_selected == 3);
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, x + 4, y + 1 + 2 * ROW_H);
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, bx + 2, y + 1 + 2 * ROW_H);
    assert(g_selected == 3 && g_bar_part != 0);
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, bx + 2, y + 1 + 2 * ROW_H);
    assert(g_bar_part == 0 && g_selected == 3);

    fill_profiles(24);
    g_top = 0;
    g_selected = 1;
    g_now = 5000;
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, bx + 2, by + bar_h - 4);
    assert(g_top == 1 && g_bar_part == BAR_DOWN);
    assert(g_bar_next == g_now + UI_SCROLL_ARROW_DELAY);
    app_connections_tick();
    assert(g_top == 1);
    g_now = g_bar_next;
    app_connections_tick();
    assert(g_top == 2);
    assert(g_bar_next == g_now + UI_SCROLL_ARROW_REPEAT);
    assert(app_connections_wake(g_now + 10000) == g_bar_next);
    g_now = g_bar_next;
    app_connections_tick();
    assert(g_top == 3);
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, bx + 2, by + bar_h - 4);
    assert(g_bar_part == 0 && g_bar_next == 0);
    assert(app_connections_wake(8000) == 8000);

    g_top = 14;
    track = bar_h - 2 * UI_ARROW;
    thumb = ui_thumb_len(track, ROWS, 24);
    pos = ui_thumb_pos(track, thumb, g_top, ROWS, 24);
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, bx + 2, by + UI_ARROW + pos - 1);
    assert(g_top == 14 - (ROWS - 1));
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, bx + 2, by + UI_ARROW + pos - 1);
    assert(g_bar_part == 0);

    g_live_scroll = 0;
    g_top = 0;
    thumb = ui_thumb_len(track, ROWS, 24);
    range = track - thumb;
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, bx + 2, by + UI_ARROW);
    scroll_mouse(w, GREV_MMOVE, 0, bx + 2, by + UI_ARROW + range);
    assert(g_top == 0 && g_bar_hold && g_bar_hold_top == 24 - ROWS);
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, bx + 2, by + UI_ARROW + range);
    assert(g_top == 24 - ROWS && g_bar_part == 0 && !g_bar_hold);

    g_live_scroll = 1;
    g_top = 0;
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_PRESSED, bx + 2, by + UI_ARROW);
    scroll_mouse(w, GREV_MMOVE, 0, bx + 2, by + UI_ARROW + range);
    assert(g_top == 24 - ROWS);
    scroll_mouse(w, GREV_MOUSE, GRMOUSE_LB_RELEASED, bx + 2, by + UI_ARROW + range);
    assert(g_bar_part == 0);

    g_top = 0;
    assert(manager_wheel(w, x + 4, y + 4, 0, 1));
    assert(g_top == 3);
    assert(manager_wheel(w, x + 4, y + bh, 0, 1));
    assert(g_top == 3);

    g_profile_n = 0;
    g_top = 0;
    g_selected = 1;
    g_bar_part = 0;
    g_bar_over = 0;
    g_bar_hold = 0;
    g_bar_next = 0;
    state.tracking = UI_TRACK_NONE;
    w->draw_content = NULL;
}

const char *
connection_path_remote(const char *path)
{
    assert(strncmp(path, "@1:", 3) == 0);
    return path + 3;
}

unsigned long __wrap_plat_msec(void);

unsigned long
__wrap_plat_msec(void)
{
    return 100;
}

int
ui_progress_show(const void *owner, const char *const *lines, int count,
                 unsigned long done, unsigned long total, int indeterminate,
                 int cancelable)
{
    static const char *const titles[] = {
        "Connecting to Test FTP...", "Securing FTP connection...",
        "Signing in to FTP server...", "Opening FTP folder...",
        "Reading FTP folder..."};
    static const char *const details[] = {"/sub", "FTP command: AUTH",
                                          "FTP command: PASS", "FTP command: CWD",
                                          "FTP command: LIST"};

    assert(count == 2 && done == 0 && total == 0 && indeterminate && cancelable);
    if (progress_owner) {
        assert(progress_owner == owner);
    }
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

void
ftp_close(FtpSession *session)
{
    assert(session == &first);
    disconnected++;
}
void
desktop_rebuild(void)
{
    rebuilds++;
}
void
ui_mark_dirty(void)
{
    state.dirty = 1;
}

static void
test_editor_button_order(void)
{
    int save_x, save_y, save_w, cancel_x, cancel_y, cancel_w;

    editor_button_rect(EDIT_SAVE, 0, 0, MANAGER_W, EDITOR_H, &save_x, &save_y, &save_w);
    editor_button_rect(EDIT_CANCEL, 0, 0, MANAGER_W, EDITOR_H, &cancel_x, &cancel_y,
                       &cancel_w);
    assert(strcmp(edit_buttons[EDIT_SAVE], "Save") == 0);
    assert(strcmp(edit_buttons[EDIT_CANCEL], "Cancel") == 0);
    assert(save_y == cancel_y && save_x + save_w < cancel_x);
    memset(&g_draft, 0, sizeof(g_draft));
    strcpy(g_draft.type, CONNECTION_TYPE_FTP);
    g_focus = FIELD_N - 1;
    editor_step_focus(1);
    assert(editor_focus_button() == EDIT_SAVE && g_focus == SAVE_FOCUS);
    editor_step_focus(1);
    assert(editor_focus_button() == EDIT_CANCEL);
    editor_step_focus(1);
    assert(g_focus == TYPE_FOCUS);
    editor_step_focus(-1);
    assert(g_focus == CANCEL_FOCUS);
}

int
main(void)
{
    FolderView root = {.path = "@1:/"};
    FolderView sub = {.path = "@1:/sub"};
    FolderView other = {.path = "@2:/"};
    UiWindow *w;

    g_live[0].id = 1;
    g_live[0].ftp = &first;
    g_live[1].id = 2;
    g_live[1].ftp = &second;
    test_connection_progress();
    test_type_pulldown();
    test_pem_editor();
    test_editor_cursor();
    test_editor_button_order();
    state.windows[0].in_use = state.windows[1].in_use = state.windows[2].in_use = 1;
    state.windows[0].kind = state.windows[1].kind = state.windows[2].kind =
        UI_WK_FOLDER;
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
    test_manager_scroll(w);
    puts(
        "FTP connections: editor buttons, type pulldown, progress, scroll, and Eject passed");
    return 0;
}
