#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "apps/viewer/viewer.h"
#include "apps/help/topics.h"
#include "apps/picture/menu.h"
#include "apps/picture/picture.h"
#include "apps/picture/provider.h"
#include "host/app_module.h"
#include "host/assoc.h"
#include "host/document.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "shell/app.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "shell/session.h"
#include "shell/types.h"
#include "shell/window.h"
#include "dos_folder_menu.h"

static FILE *report;
static int checks, failures, downloads;
static int viewer_transfer_calls, viewer_transfer_cancel;
static unsigned long viewer_transfer_size;
static char viewer_spill[FS_PATH_N];

int __real_app_connection_document_path(const char *, unsigned long, uint32_t *);
int __wrap_app_connection_document_path(const char *, unsigned long, uint32_t *);

static int
check(int ok, const char *label)
{
    checks++;
    if (!ok) {
        failures++;
    }
    fprintf(report, "%s %s\n", ok ? "OK" : "FAIL", label);
    fflush(report);
    return ok;
}

static void
dismiss_alert(void)
{
    ui_get()->dialog_open = 0;
}

static void
wait_for_slideshow_pointer(long started, const char *label)
{
    GrEvent ev;
    long until, elapsed;

    until = started + 7000;
    do {
        ui_wait_event(&ev, until);
    } while (ev.type != GREV_NULL);
    elapsed = ui_now_ms() - started;
    check(elapsed >= 4750 && elapsed < 7000 && !GrMouseCursorIsDisplayed(), label);
}

static UiCursorKind
slideshow_modal_cursor(int mx, int my)
{
    (void)mx;
    (void)my;
    return UI_CUR_IBEAM;
}

static void
test_slideshow_cursor(void)
{
    UiState *ui;
    GrEvent ev;
    long started;

    ui = ui_get();
    menus_handle_command(CMD_PIC_SLIDESHOW_10);
    /* The idle timer is already running while the first frame paints. */
    started = ui_now_ms();
    ui_frame();
    check(GrMouseCursorIsDisplayed(), "slideshow starts with a visible pointer");
    wait_for_slideshow_pointer(started,
                               "the idle pointer hides after about five seconds");
    ui_mark_dirty();
    ui_frame();
    check(!GrMouseCursorIsDisplayed(), "a slideshow redraw keeps the pointer hidden");
    ui_cursor_begin_wait();
    check(GrMouseCursorIsDisplayed(), "the busy cursor shows over an idle slideshow");
    ui_cursor_end_wait();
    check(!GrMouseCursorIsDisplayed(), "ending the wait hides the idle pointer again");
    ui->modal.cursor = slideshow_modal_cursor;
    ui->modal.open = 1;
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    check(GrMouseCursorIsDisplayed(), "an I-beam shows while the pointer is idle");
    ui->modal.open = 0;
    ui->modal.cursor = NULL;
    ui_cursor_update(ui->mouse_x, ui->mouse_y);
    check(!GrMouseCursorIsDisplayed(), "the arrow hides again after the modal closes");
    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_MMOVE;
    ev.p2 = ui->mouse_x + 1;
    ev.p3 = ui->mouse_y;
    ui_dispatch(&ev);
    started = ui_now_ms();
    check(GrMouseCursorIsDisplayed(), "pointer movement restores the arrow");
    wait_for_slideshow_pointer(started, "mouse movement starts a fresh idle timeout");
    menus_handle_command(CMD_PIC_SLIDESHOW_STOP);
    check(ui->fullscreen != NULL && GrMouseCursorIsDisplayed(),
          "stopping restores the pointer and leaves the picture fullscreen");
}

static void
check_modal_title(void)
{
    menus_apply_front();
    check(ui_get()->dialog_open
              && strcmp(ui_get()->menu_context, "Picture Viewer") == 0,
          "confirmation overlay keeps the Picture Viewer title");
    dismiss_alert();
}

static void
test_viewer_bundle(void)
{
    unsigned long long baseline = plat_block_direct_bytes();
    int slot;

    check(app_catalog_cached(VIEWER_APP_ID, NULL, 0)
              && !app_module_loaded(VIEWER_APP_ID),
          "catalog discovers Viewer without loading its image");
    if (!check(rename("C:/APPS/VIEWER.APP/MAIN.APP", "C:/APPS/VIEWER.APP/MAIN.BAK")
                   == 0,
               "remove the Viewer image outside Finder"))
        return;
    check(app_catalog_cached(VIEWER_APP_ID, NULL, 0)
              && finder_open_app_sized("@1:/REMOTE.PNG", VIEWER_APP_ID, 123, 0) < 0
              && viewer_transfer_calls == 0,
          "a stale catalog entry cannot start a download for a missing Viewer");
    app_catalog_changed("C:/APPS/VIEWER.APP/MAIN.APP");
    app_catalog_ensure();
    check(!app_catalog_cached(VIEWER_APP_ID, NULL, 0) && !assoc_viewer_available()
              && viewer_open("C:/LOCAL.PNG") < 0 && !app_module_loaded(VIEWER_APP_ID),
          "missing Viewer is unavailable through the catalog, Open With and F3");
    check(fs_rename("C:/APPS/VIEWER.APP/MAIN.BAK", "MAIN.APP") == 0,
          "restore the Viewer image");
    app_catalog_ensure();
    check(app_catalog_cached(VIEWER_APP_ID, NULL, 0) && assoc_viewer_available(),
          "Viewer returns after the bundle is repaired");
    GrEventParEnqueue(GREV_KEY, GrKey_Escape, GRKEY_KEYCODE, 0, 0);
    app_launch_id(VIEWER_APP_ID);
    check(app_module_loaded(VIEWER_APP_ID) && plat_block_direct_bytes() > baseline,
          "Applications launches the Viewer image and opens its picker");
    app_module_collect();
    check(!app_module_loaded(VIEWER_APP_ID) && plat_block_direct_bytes() == baseline,
          "cancelling the picker releases the Viewer image");

    if (!check(rename("C:/APPS/VIEWER.APP", "C:/APPS/ALTVIEW.APP") == 0,
               "give the native Viewer bundle a different ID")) {
        return;
    }
    app_catalog_changed("C:/APPS/ALTVIEW.APP");
    slot = finder_open_app("C:/LOCAL.PNG", "ALTVIEW.APP", 0);
    check(slot >= 0 && app_module_front_is("ALTVIEW.APP"),
          "the native import profile and standard entry work under another ID");
    if (slot >= 0) ui_close_window(slot);
    app_module_collect();
    check(plat_block_direct_bytes() == baseline,
          "closing the renamed bundle releases its image");
    check(rename("C:/APPS/ALTVIEW.APP", "C:/APPS/VIEWER.APP") == 0,
          "restore the Viewer bundle ID");
    app_catalog_changed("C:/APPS/VIEWER.APP");
    app_catalog_ensure();
}

static int
view_file_enabled(void)
{
    UiMenu *menu;
    int i;

    menus_apply_front();
    menu = &ui_get()->menus[1];
    for (i = 0; i < menu->nitems; i++) {
        if (menu->items[i].command == CMD_VIEWER) return !menu->items[i].disabled;
    }
    return -1;
}

static void
choose_viewer(void)
{
    ui_get()->handlers.idle_tick = dismiss_alert;
    GrEventParEnqueue(GREV_KEY, GrKey_End, 0, 0, 0);
    GrEventParEnqueue(GREV_KEY, GrKey_Return, 0, 0, 0);
}

static void
check_viewer_choice(int folder, const char *name)
{
    int slot;

    if (!check(select_folder_file(folder, name) && app_open_with_enabled(), name)) {
        return;
    }
    menus_apply_front();
    ui_get()->handlers.idle_tick = choose_viewer;
    menus_handle_command(CMD_OPEN_WITH);
    ui_get()->handlers.idle_tick = dismiss_alert;
    slot = ui_window_front();
    check(slot >= 0 && ui_get()->windows[slot].context_tag == HELP_VIEWER,
          "Open With opens the selected file in Viewer");
    if (slot >= 0 && slot != folder
        && ui_get()->windows[slot].context_tag == HELP_VIEWER) {
        ui_close_window(slot);
    }
}

static void
check_open_with_frame(void)
{
    UiState *ui;
    GrContext saved;
    int x, y, inset, height, list_y, button_y, button_center, right, bottom;

    ui = ui_get();
    ui->handlers.idle_tick = dismiss_alert;
    inset = UI_DIALOG_FRAME + 12;
    height = 2 * inset + ui_text_height() + 8 + (8 * 16 + 2) + 8 + (16 + 8) + UI_BTN_H;
    x = (UI_SCREEN_W - UI_DIALOG_W) / 2;
    y = (UI_SCREEN_H - height) / 2;
    right = x + UI_DIALOG_W - 1;
    bottom = y + height - 1;
    list_y = y + inset + ui_text_height() + 8;
    button_y = bottom + 1 - inset - UI_BTN_H;
    button_center = right + 1 - inset - 32;

    GrSaveContext(&saved);
    GrSetContext(ui->back);
    check(ui->modal.open && GrPixel(x, list_y) == GrBlack()
              && GrPixel(x + 1, list_y) == GrWhite()
              && GrPixel(x + 2, list_y) == GrWhite()
              && GrPixel(x + 3, list_y) == GrBlack()
              && GrPixel(x + 4, list_y) == GrBlack()
              && GrPixel(right + UI_SHADOW, list_y) == ui_shadow_color(),
          "Open With draws both frame lines and the shadow");
    check(GrPixel(x + UI_DIALOG_FRAME, list_y) == GrWhite()
              && GrPixel(x + inset - 1, list_y) == GrWhite()
              && GrPixel(x + inset, list_y) == GrBlack()
              && GrPixel(button_center, button_y - UI_DEFAULT_RING) == GrBlack()
              && GrPixel(button_center, bottom - UI_DIALOG_FRAME) == GrWhite(),
          "Open With leaves padding inside the frame and around the default ring");
    check(GrPixel(right - inset, list_y + 10) == GrBlack()
              && GrPixel(right - inset + 1, list_y + 10) == GrWhite()
              && GrPixel(right - inset + 2, list_y + 10) == GrWhite()
              && GrPixel(x + inset + 10, list_y + 8 * 16 + 2) == GrWhite(),
          "Open With draws an inline list border without a shadow");
    GrSetContext(&saved);
    GrEventParEnqueue(GREV_MOUSE, GRMOUSE_LB_PRESSED, button_center, button_y + 5, 0);
    GrEventParEnqueue(GREV_MOUSE, GRMOUSE_LB_RELEASED, button_center, button_y + 5, 0);
}

static long
wake_now(long until)
{
    (void)until;
    return GrMsecTime();
}

static int
fetch_image(const char *folder, const char *remote, unsigned long size,
            const char *logical, FILE *file, FsHooks *hooks)
{
    FILE *source;
    unsigned char bytes[256];
    size_t n;
    int result;

    (void)folder;
    (void)size;
    (void)logical;
    (void)hooks;
    if (strcmp(remote, "/REMOTE.PNG") != 0) return ENOENT;
    downloads++;
    source = fopen("LOCAL.PNG", "rb");
    if (!source) return EIO;
    while ((n = fread(bytes, 1, sizeof(bytes), source)) != 0) {
        if (fwrite(bytes, 1, n, file) != n) break;
    }
    result = ferror(source) || ferror(file) ? EIO : 0;
    fclose(source);
    return result;
}

int
__wrap_app_connection_document_path(const char *location, unsigned long size,
                                    uint32_t *out)
{
    int err;

    if (strcmp(location, "@1:/REMOTE.PNG") != 0) {
        return __real_app_connection_document_path(location, size, out);
    }
    viewer_transfer_calls++;
    viewer_transfer_size = size;
    *out = 0;
    if (viewer_transfer_cancel) return FS_ERR_CANCEL;
    finder_document_set_fetch(fetch_image);
    *out = finder_document_open_remote(location, "@1:/", "/REMOTE.PNG", "REMOTE.PNG",
                                       size, 0);
    if (!*out) return ENOMEM;
    err = finder_document_prepare(*out, NULL);
    if (!err && finder_document_read_path(*out, viewer_spill, sizeof(viewer_spill))) {
        err = EIO;
    }
    if (err) {
        finder_document_release(*out);
        *out = 0;
    }
    return err;
}

static void
test_remote_viewer(void)
{
    unsigned long long baseline = plat_block_direct_bytes();
    int slot;

    viewer_transfer_cancel = 1;
    check(finder_open_app_sized("@1:/REMOTE.PNG", VIEWER_APP_ID, 123, 0) < 0
              && viewer_transfer_size == 123 && !app_module_loaded(VIEWER_APP_ID)
              && plat_block_direct_bytes() == baseline,
          "cancelling the sized remote open leaves Viewer unloaded");
    viewer_transfer_cancel = 0;
    slot = finder_open_app("@1:/REMOTE.PNG", VIEWER_APP_ID, 0);
    check(slot >= 0 && app_module_front_is(VIEWER_APP_ID)
              && strcmp(ui_get()->windows[slot].title, "Viewer - REMOTE.PNG") == 0
              && viewer_transfer_calls == 2 && viewer_transfer_size == 0
              && fs_exists(viewer_spill),
          "Open With passes the prepared remote snapshot to Viewer");
    if (slot >= 0 && app_module_front_is(VIEWER_APP_ID)) ui_close_window(slot);
    app_module_collect();
    check(!app_module_loaded(VIEWER_APP_ID) && !fs_exists(viewer_spill)
              && plat_block_direct_bytes() == baseline,
          "closing a remote Viewer releases its image and downloaded snapshot");
}

static int
window_matches(int slot, const char *source, int zoom)
{
    char path[FS_PATH_N];
    int scale;

    return slot >= 0 && slot < UI_MAX_WINDOWS
           && picture_window_state(&ui_get()->windows[slot], path, sizeof(path), &scale)
           && plat_pathcasecmp(path, source) == 0 && scale == zoom;
}

static int
navigation_menu_rows(const UiMenu *menu)
{
    const UiMenuItem *item;
    int i, rows;

    rows = 0;
    for (i = 0; i < menu->nitems; i++) {
        item = &menu->items[i];
        if (item->command == CMD_PIC_NEXT || item->command == CMD_PIC_PREV) {
            rows++;
        }
    }
    return rows;
}

static void
dispatch_key(int key, int modifiers)
{
    GrEvent ev;

    memset(&ev, 0, sizeof(ev));
    ev.type = GREV_KEY;
    ev.p1 = key;
    ev.p2 = GRKEY_KEYCODE;
    ev.kbstat = modifiers;
    ui_dispatch(&ev);
}

static void
test_picture_navigation(int slot)
{
    UiState *ui = ui_get();
    const UiMenu *file = &ui->menus[1];
    const UiMenuItem *item;
    int i, next, prev;

    next = 0;
    prev = 0;
    for (i = 0; i < file->nitems; i++) {
        item = &file->items[i];
        if (item->command == CMD_PIC_NEXT) {
            next = item->shortcut == 'N' && !item->shortcut_letter && !item->disabled;
        } else if (item->command == CMD_PIC_PREV) {
            prev = item->shortcut == 'P' && !item->shortcut_letter && !item->disabled;
        }
    }
    check(strcmp(file->title, "File") == 0 && next && prev
              && navigation_menu_rows(&ui->menus[2]) == 0,
          "File shows Next image (N) and Previous image (P)");
    check(menus_shortcut_command('n') == CMD_PIC_NEXT
              && menus_shortcut_command('N') == CMD_PIC_NEXT
              && menus_shortcut_command('p') == CMD_PIC_PREV
              && menus_shortcut_command('P') == CMD_PIC_PREV,
          "both cases of N and P map to the matching commands");
    dispatch_key('n', 0);
    check(window_matches(slot, "C:/OTHER.PNG", PIC_ZOOM_FULL),
          "n opens the next image in the same window");
    dispatch_key('p', 0);
    check(window_matches(slot, "C:/LOCAL.PNG", PIC_ZOOM_FULL),
          "p returns to the previous image in the same window");
    check(menus_shortcut_command(GrKey_Control_Left) == CMD_NONE
              && menus_shortcut_command(GrKey_Control_Right) == CMD_NONE,
          "Ctrl+Left and Ctrl+Right no longer navigate pictures");
    dispatch_key(GrKey_F4, 0);
    menus_apply_front();
    check(ui->fullscreen == &ui->windows[slot]
              && strcmp(ui->menus[2].items[0].label, "Exit fullscreen") == 0,
          "fullscreen updates the first Image menu row");
    dispatch_key('P', GRKBS_SHIFT);
    check(ui->fullscreen == &ui->windows[slot]
              && window_matches(slot, "C:/OTHER.PNG", PIC_ZOOM_FULL),
          "uppercase P wraps to the previous image in fullscreen");
    dispatch_key('N', GRKBS_SHIFT);
    check(ui->fullscreen == &ui->windows[slot]
              && window_matches(slot, "C:/LOCAL.PNG", PIC_ZOOM_FULL),
          "uppercase N wraps to the next image in fullscreen");
    dispatch_key(GrKey_Escape, 0);
    menus_apply_front();
    check(!ui->fullscreen && strcmp(ui->menus[2].items[0].label, "Fullscreen") == 0,
          "leaving fullscreen restores the first Image menu row");
}

static void
test_missing_picture_bundle(void)
{
    AssocDecision decision;
    char alternate[] = "C:/ARTVIEW.APP";
    char *source = alternate;
    char saved[APP_ID_N];
    int slot, folder;

    if (!check(fs_copy(&source, 1, "C:/APPS", 0, NULL) == 0,
               "install alternate PNG handler")) {
        return;
    }
    app_catalog_ensure();
    assoc_decide_live("LOCAL.PNG", &decision);
    check(decision.kind == ASSOC_OPEN && strcmp(decision.app, "PICTURE.APP") == 0,
          "Picture Viewer wins over an installed alternative while available");

    if (!check(fs_rename("C:/APPS/PICTURE.APP/MAIN.APP", "MAIN.BAK") == 0,
               "remove Picture Viewer image from the catalog")) {
        return;
    }
    app_catalog_ensure();
    assoc_decide_live("LOCAL.PNG", &decision);
    if (check(decision.kind == ASSOC_OPEN && strcmp(decision.app, "ARTVIEW.APP") == 0
                  && strcmp(decision.icon, "sketch") == 0,
              "only the installed PNG handler claims the file and icon")) {
        slot = finder_open_item("C:/LOCAL.PNG", 0);
        check(slot >= 0 && app_module_front_is("ARTVIEW.APP"),
              "normal file open launches the alternate PNG handler");
        if (slot >= 0) {
            ui_close_window(slot);
        }
        app_module_collect();

        check(assoc_store("PNG", "PICTURE.APP") == 0,
              "seed saved Picture Viewer default");
        assoc_decide_live("LOCAL.PNG", &decision);
        check(decision.kind == ASSOC_MISSING, "missing saved default is reported");
        folder = app_open_folder("C:/", -1, -1);
        if (check(select_folder_file(folder, "LOCAL.PNG") && app_open_with_enabled(),
                  "Open With is enabled for the selected PNG")) {
            menus_apply_front();
            folder_menu_stats = 0;
            ui_get()->handlers.idle_tick = check_open_with_frame;
            menus_handle_command(CMD_OPEN_WITH);
            ui_get()->handlers.idle_tick = dismiss_alert;
            slot = ui_window_front();
            check(folder_menu_stats > 0, "invoking Open With checks the live file");
            check(slot >= 0 && app_module_front_is("ARTVIEW.APP"),
                  "Open With offers the installed alternative for the missing default");
            assoc_saved("PNG", saved, sizeof(saved));
            check(strcmp(saved, "PICTURE.APP") == 0,
                  "one-time open keeps the saved default");
            if (slot >= 0 && slot != folder) {
                ui_close_window(slot);
            }
        }
        if (folder >= 0) {
            ui_close_window(folder);
        }
        app_module_collect();
    }
    check(fs_rename("C:/APPS/PICTURE.APP/MAIN.BAK", "MAIN.APP") == 0,
          "restore Picture Viewer image");
    app_catalog_ensure();
    assoc_decide_live("LOCAL.PNG", &decision);
    check(decision.kind == ASSOC_OPEN && strcmp(decision.app, "PICTURE.APP") == 0,
          "reinstalling Picture Viewer makes it eligible again");
}

int
main(int argc, char **argv)
{
    FinderPrefs prefs;
    UiState *ui;
    PicInfo info;
    char spill[FS_PATH_N];
    uint32_t doc;
    unsigned long long baseline, loaded;
    int local, zip, remote, folder;

    (void)argc;
    report = fopen("PICAPP.OUT", "w");
    if (!report) return 1;
    plat_set_exe(argv[0]);
    plat_log_open("PICAPP.LOG");
    if (plat_init() != 0 || !finder_try_mode_bpp(640, 480, 8)) return 1;
    prefs_load();
    finder_init_input();
    finder_restore_gfx();
    if (!ui_init()) return 1;
    app_init();
    menus_init();
    prefs_get(&prefs);
    prefs.menutitle = 1;
    prefs_set(&prefs);
    ui = ui_get();
    ui->handlers.idle_tick = dismiss_alert;
    ui->handlers.idle_wake = wake_now;
    test_viewer_bundle();
    menus_apply_front();
    check(strcmp(ui->menu_context, "DOS-Finder") == 0, "desktop uses Finder title");
    baseline = plat_block_direct_bytes();
    check(app_catalog_cached("PICTURE.APP", NULL, 0),
          "installed Picture Viewer is in the startup catalog");
    picture_get_info("C:/LOCAL.PNG", &info);
    check(info.width > 0 && plat_block_direct_bytes() == baseline,
          "Get Info reads picture metadata without an app or decoder load");
    local = finder_open_app("C:/LOCAL.PNG", "PICTURE.APP", 0);
    check(window_matches(local, "C:/LOCAL.PNG", PIC_ZOOM_FULL),
          "normal open returns the Picture Viewer window");
    menus_apply_front();
    check(strcmp(ui_get()->menu_context, "Picture Viewer") == 0,
          "Picture Viewer uses its manifest menu title");
    loaded = plat_block_direct_bytes();
    check(loaded > baseline, "first open loads the app and decoder");
    fprintf(report, "Picture Viewer and decoder DPMI bytes: %llu\n", loaded - baseline);
    check(finder_open_app("C:/LOCAL.PNG", "PICTURE.APP", 0) == local
              && plat_block_direct_bytes() == loaded,
          "duplicate open raises the original window");
    if (local >= 0) {
        test_picture_navigation(local);
        ui->handlers.idle_tick = check_modal_title;
        ui_confirm("Keep this picture open?", "Cancel", "OK");
        ui->handlers.idle_tick = dismiss_alert;
        folder = app_open_folder("C:/", -1, -1);
        menus_apply_front();
        check(strcmp(ui->menu_context, "DOS-Finder") == 0,
              "folder focus restores Finder title");
        check(select_folder_file(folder, "LOCAL.PNG")
                  && folder_menu_responsive(report, folder)
                  && ui_get()->windows[local].in_use,
              "folder File menu responds with Picture Viewer open behind it");
        if (folder >= 0) {
            FolderView *view = ui->windows[folder].model;
            int slot;

            check(view_file_enabled() == 1, "View file enables for a selected file");
            menus_handle_command(menus_shortcut_command(GrKey_F3));
            slot = ui_window_front();
            if (check(slot >= 0 && ui->windows[slot].context_tag == HELP_VIEWER,
                      "F3 opens the selected file in Viewer")) {
                menus_apply_front();
                check(strcmp(ui_get()->menu_context, "Viewer") == 0,
                      "Viewer uses its manifest menu title");
                ui_close_window(slot);
                app_module_collect();
            }
            menus_apply_front();
            menus_handle_command(CMD_SELECT_ALL);
            check(folder_state_sel_count(view) > 1 && view_file_enabled() == 0,
                  "View file stays disabled for multiple selections");
            folder_state_clear_sel(view);
            check(view_file_enabled() == 0, "clearing selection disables View file");
            check(select_folder_file(folder, "APPS") && view_file_enabled() == 0,
                  "View file stays disabled for a folder");
            check(select_folder_file(folder, "PICS.ZIP") && view_file_enabled() == 1,
                  "View file re-enables for an archive");
        }
        check_viewer_choice(folder, "LOCAL.PNG");
        check_viewer_choice(folder, "PICS.ZIP");
        if (folder >= 0) {
            ui_close_window(folder);
        }
        folder = app_open_folder("C:/PICS.ZIP", -1, -1);
        check(select_folder_file(folder, "NESTED.ZIP") && app_open_with_enabled(),
              "Open With is enabled for a member named .ZIP");
        if (folder >= 0) {
            ui_close_window(folder);
        }
        ui_window_raise(local);
        picture_set_zoom(PIC_ZOOM_DOUBLE);
        menus_apply_front();
        check(strcmp(ui->menu_context, "Picture Viewer") == 0,
              "returning to Picture Viewer restores its title");
        check(strcmp(ui->menus[2].title, "Image") == 0,
              "Picture Viewer uses the Image menu");
        menus_handle_command(CMD_PIC_FULLSCREEN);
        check(ui->fullscreen == &ui->windows[local],
              "fullscreen enters through the Image menu");
        menus_handle_command(CMD_PIC_FULLSCREEN);
        check(ui->fullscreen == NULL, "fullscreen toggles back to the picture window");
    }
    zip = finder_open_app("C:/PICS.ZIP/LOCAL.PNG", "PICTURE.APP", 0);
    check(zip != local && window_matches(zip, "C:/PICS.ZIP/LOCAL.PNG", PIC_ZOOM_FULL),
          "ZIP member opens in a second window with its original identity");
    finder_document_set_fetch(fetch_image);
    doc = finder_document_open_remote("@1:/REMOTE.PNG", "@1:/", "/REMOTE.PNG",
                                      "REMOTE.PNG", 1, 0);
    remote = app_open_bundle_document("PICTURE.APP", doc);
    check(window_matches(remote, "@1:/REMOTE.PNG", PIC_ZOOM_FULL) && downloads == 1,
          "remote document opens from one downloaded snapshot");
    spill[0] = '\0';
    check(finder_document_read_path(doc, spill, sizeof(spill)) == 0 && fs_exists(spill),
          "remote document has a local snapshot");
    finder_document_release(doc);
    check(app_set_video(800, 600, 8) == FINDER_TRUE
              && window_matches(local, "C:/LOCAL.PNG", PIC_ZOOM_DOUBLE)
              && window_matches(zip, "C:/PICS.ZIP/LOCAL.PNG", PIC_ZOOM_FULL)
              && window_matches(remote, "@1:/REMOTE.PNG", PIC_ZOOM_FULL)
              && downloads == 1,
          "display rebind preserves viewer windows, zoom and downloaded bytes");
    check(app_set_video(123, 123, 8) == FINDER_FALSE
              && window_matches(local, "C:/LOCAL.PNG", PIC_ZOOM_DOUBLE),
          "failed mode request restores the previous picture display");
    if (remote >= 0 && remote != local && remote != zip) {
        ui_close_window(remote);
    }
    check(spill[0] != '\0' && !fs_exists(spill),
          "closing remote picture releases the snapshot");
    if (zip >= 0 && zip != local) {
        ui_close_window(zip);
    }
    app_module_collect();
    check(plat_block_direct_bytes() > baseline,
          "the remaining window keeps the app and decoder loaded");
    if (local >= 0) {
        ui_close_window(local);
    }
    app_module_collect();
    check(plat_block_direct_bytes() == baseline,
          "final close releases app and decoder DPMI pages");
    folder = app_open_folder("C:/", -1, -1);
    menus_apply_front();
    check(folder >= 0 && folder == local && strcmp(ui->menu_context, "DOS-Finder") == 0,
          "a folder reusing the Picture Viewer slot has the Finder title");
    if (folder >= 0) {
        ui_close_window(folder);
    }
    check(app_set_video(640, 480, 8) == FINDER_TRUE, "restore 640x480 for Open With");
    {
        const unsigned long target_k = 184ul * 1024;
        PlatMemStats stats;
        void *reserve = NULL;

        /* Leave the reported virtual budget of the original DOS case.
         * The block header fits inside the final page. */
        plat_mem_stats(&stats);
        if (stats.have_virtual_available && stats.virtual_available_k > target_k) {
            reserve = plat_block_alloc_pages(
                (stats.virtual_available_k - target_k) * 1024ul - 128ul);
            plat_mem_stats(&stats);
        }
        fprintf(report, "JPEG guest RAM %lu KiB, available virtual %lu KiB\n",
                stats.physical_k, stats.virtual_available_k);
        check(stats.physical_k == 65536 && stats.have_virtual_available
                  && stats.virtual_available_k <= target_k,
              "JPEG opens within the 64 MiB RAM and 184 MiB virtual budget");
        local = picture_open_path("C:/JPEG/LARGE.JPG");
        plat_block_free(reserve);
    }
    check(window_matches(local, "C:/JPEG/LARGE.JPG", PIC_ZOOM_FIT),
          "5464 x 8192 progressive JPEG opens fitted");
    if (local >= 0) {
        unsigned long started;
        int hidden, cx, cy, cw, ch;
        UiWindow *window = &ui->windows[local];
        unsigned long long before = plat_block_direct_bytes(), after;

        picture_get_info("C:/JPEG/LARGE.JPG", &info);
        check(info.width == 5464 && info.height == 8192,
              "preview keeps original dimensions");
        hidden = rename("C:/JPEG/LARGE.JPG", "C:/JPEG/LARGE.BAK") == 0;
        check(hidden, "close the source before reusing progressive coefficients");
        started = plat_msec();
        picture_set_zoom(PIC_ZOOM_HALF);
        ui_clip_reset();
        window->draw_content(window);
        after = plat_block_direct_bytes();
        fprintf(report, "Large JPEG half-size with draw %lu ms, extra %ld bytes\n",
                plat_msec() - started, (long)(after - before));
        check(after > before && after - before < 2ul * 1024 * 1024,
              "half-size holds the viewport within two extra MiB");
        started = plat_msec();
        window->scroll_y = 32;
        window->draw_content(window);
        fprintf(report, "Large JPEG scroll 32 rows with draw %lu ms\n",
                plat_msec() - started);
        started = plat_msec();
        window->scroll_y = 0;
        window->draw_content(window);
        fprintf(report, "Large JPEG scroll back with draw %lu ms\n",
                plat_msec() - started);
        check(window_matches(local, "C:/JPEG/LARGE.JPG", PIC_ZOOM_HALF)
                  && ui->windows[local].content_w == 2732
                  && ui->windows[local].content_h == 4096,
              "half-size uses disk-backed coefficients without reopening the JPEG");
        check(plat_block_direct_bytes() == after, "scrolling reuses the viewport");
        picture_set_zoom(PIC_ZOOM_FULL);
        ui_window_content_rect(window, &cx, &cy, &cw, &ch);
        window->scroll_x = window->content_w - cw;
        window->scroll_y = window->content_h - ch;
        window->draw_content(window);
        menus_handle_command(CMD_PIC_ROT_CW);
        window->draw_content(window);
        check(window->content_w == 8192 && window->content_h == 5464,
              "full size rotates while the source is unavailable");
        menus_handle_command(CMD_PIC_FULLSCREEN);
        window->draw_content(window);
        menus_handle_command(CMD_PIC_FULLSCREEN);
        window->draw_content(window);
        check(!ui->fullscreen && plat_block_direct_bytes() > before,
              "fullscreen returns to cached full-size detail");
        if (hidden) {
            check(rename("C:/JPEG/LARGE.BAK", "C:/JPEG/LARGE.JPG") == 0,
                  "restore large JPEG fixture");
        }
        ui_close_window(local);
    }
    app_module_collect();
    check(plat_block_direct_bytes() == baseline, "large JPEG releases pages");
    local = picture_open_path("C:/JPEG/BASE.JPG");
    check(window_matches(local, "C:/JPEG/BASE.JPG", PIC_ZOOM_FIT),
          "large baseline JPEG opens fitted");
    if (local >= 0) {
        UiWindow *window = &ui->windows[local];
        unsigned long long before = plat_block_direct_bytes(), after;
        unsigned long started;
        int cx, cy, cw, ch;
        int hidden = rename("C:/JPEG/BASE.JPG", "C:/JPEG/BASE.BAK") == 0;

        /* The padded 4:2:0 coefficients take 18.2 MiB. The 64 MiB guest
         * can keep them all resident once the large preview is closed. */
        check(before >= baseline + 18ul * 1024 * 1024,
              "baseline coefficients use RAM beyond the former 16 MiB limit");
        check(hidden, "baseline source closes after preview");
        started = plat_msec();
        picture_set_zoom(PIC_ZOOM_FULL);
        ui_clip_reset();
        window->draw_content(window);
        after = plat_block_direct_bytes();
        fprintf(report, "Baseline full-size with draw %lu ms, extra %ld bytes\n",
                plat_msec() - started, (long)(after - before));
        check(window_matches(local, "C:/JPEG/BASE.JPG", PIC_ZOOM_FULL)
                  && window->content_w == 3073 && window->content_h == 2049
                  && after > before && after - before < 2ul * 1024 * 1024,
              "baseline zoom uses a viewport without reopening the source");
        ui_window_content_rect(window, &cx, &cy, &cw, &ch);
        window->scroll_x = window->content_w - cw;
        window->scroll_y = window->content_h - ch;
        window->draw_content(window);
        window->scroll_x -= 7;
        window->scroll_y -= 13;
        window->draw_content(window);
        check(plat_block_direct_bytes() == after,
              "baseline edge and diagonal scroll reuse the viewport");
        if (hidden) {
            check(rename("C:/JPEG/BASE.BAK", "C:/JPEG/BASE.JPG") == 0,
                  "restore baseline JPEG fixture");
        }
        ui_close_window(local);
    }
    app_module_collect();
    check(plat_block_direct_bytes() == baseline, "baseline JPEG releases pages");
    local = picture_open_path("C:/JPEG/GRAY.JPG");
    check(window_matches(local, "C:/JPEG/GRAY.JPG", PIC_ZOOM_FIT),
          "odd grayscale JPEG opens fitted");
    if (local >= 0) {
        unsigned long started;
        unsigned long long retained = plat_block_direct_bytes();

        /* A second reduced document evicts only the first coefficient set. */
        zip = picture_open_path("C:/JPEG/PREVIEW.ZIP/GRAY.JPG");
        check(zip >= 0 && plat_block_direct_bytes() < retained + 1024ul * 1024,
              "only one grayscale coefficient set stays resident");
        if (zip >= 0) {
            ui_close_window(zip);
        }
        ui_window_raise(local);
        picture_set_zoom(PIC_ZOOM_HALF);
        check(ui->windows[local].content_w == 800
                  && ui->windows[local].content_h == 450,
              "half zoom uses original dimensions");
        started = plat_msec();
        picture_set_zoom(PIC_ZOOM_FULL);
        ui->windows[local].draw_content(&ui->windows[local]);
        fprintf(report, "Gray JPEG full-size after eviction %lu ms\n",
                plat_msec() - started);
        check(ui->windows[local].content_w == 1601
                  && ui->windows[local].content_h == 901,
              "full zoom upgrades the raster");
        check(session_save_enabled(1) == 0 && session_save_windows() == 0,
              "save the upgraded JPEG view");
        ui_close_window(local);
        app_module_collect();
        session_load();
        session_restore();
        local = ui_window_front();
        check(window_matches(local, "C:/JPEG/GRAY.JPG", PIC_ZOOM_FULL)
                  && ui->windows[local].content_w == 1601,
              "restore the original JPEG zoom");
        if (local >= 0) {
            ui_close_window(local);
        }
    }
    app_module_collect();
    check(plat_block_direct_bytes() == baseline, "zoomed JPEG releases pages");
    local = picture_open_path("C:/JPEG/PREVIEW.ZIP/GRAY.JPG");
    check(window_matches(local, "C:/JPEG/PREVIEW.ZIP/GRAY.JPG", PIC_ZOOM_FIT),
          "ZIP preview starts fitted");
    if (local >= 0) {
        unsigned long started = plat_msec();

        picture_set_zoom(PIC_ZOOM_FULL);
        ui->windows[local].draw_content(&ui->windows[local]);
        fprintf(report, "Gray JPEG cached full-size %lu ms\n", plat_msec() - started);
        check(window_matches(local, "C:/JPEG/PREVIEW.ZIP/GRAY.JPG", PIC_ZOOM_FULL)
                  && ui->windows[local].content_w == 1601,
              "upgrade reads the retained spill and keeps the archive identity");
        ui_close_window(local);
    }
    app_module_collect();
    check(plat_block_direct_bytes() == baseline, "ZIP JPEG releases pages");
    test_missing_picture_bundle();
    test_remote_viewer();
    local = picture_open_path("C:/LOCAL.PNG");
    check(window_matches(local, "C:/LOCAL.PNG", PIC_ZOOM_FULL),
          "viewer can reopen after unloading and freeing palette cells");
    if (local >= 0) {
        picture_set_zoom(PIC_ZOOM_DOUBLE);
        check(session_save_enabled(1) == 0 && session_save_windows() == 0,
              "save the Picture Viewer app's session state");
        ui_close_window(local);
        app_module_collect();
        session_load();
        session_restore();
        local = ui_window_front();
        check(window_matches(local, "C:/LOCAL.PNG", PIC_ZOOM_DOUBLE),
              "restore Picture Viewer with its saved zoom");
    }
    zip = viewer_open("C:/LOCAL.PNG");
    check(zip >= 0 && app_module_loaded(VIEWER_APP_ID),
          "Viewer remains open beside Picture Viewer until host shutdown");
    if (local >= 0) {
        ui_window_raise(local);
        menus_apply_front();
        app_module_prepare_frame();
        check(!app_module_inhibits_saver(), "a still picture allows the screensaver");
        test_slideshow_cursor();
        menus_handle_command(CMD_PIC_SLIDESHOW_5);
        check(app_module_inhibits_saver(), "slideshow inhibits the screensaver");
        menus_handle_command(CMD_PIC_SLIDESHOW_STOP);
        check(!app_module_inhibits_saver(), "stopping releases screensaver inhibition");
        menus_handle_command(CMD_PIC_SLIDESHOW_5);
        check(app_module_inhibits_saver(), "restarted slideshow inhibits again");
    }
    app_module_shutdown();
    check(!app_module_inhibits_saver() && !app_module_picture()
              && !app_module_loaded(VIEWER_APP_ID)
              && plat_block_direct_bytes() == baseline,
          "host shutdown closes Viewer and Picture Viewer and releases inhibition");
    ui_shutdown();
    GrEventUnInit();
    GrSetMode(GR_default_text);
    plat_shutdown();
    plat_log_close();
    fprintf(report, "%d checks, %d failures\nRESULT %s\n", checks, failures,
            failures ? "FAIL" : "OK");
    fclose(report);
    return failures != 0;
}
