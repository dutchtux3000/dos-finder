#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <mgrxkeys.h>
#include "apps/picture/picture.h"
#include "host/app_module.h"
#include "host/assoc.h"
#include "host/document.h"
#include "platform/plat.h"
#include "platform/plat_memory.h"
#include "shell/app.h"
#include "shell/menus.h"
#include "shell/prefs.h"
#include "shell/types.h"
#include "shell/window.h"
#include "dos_folder_menu.h"

static FILE *report;
static int checks, failures, downloads;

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

static int
window_matches(int slot, const char *source, int zoom)
{
    char path[FS_PATH_N];
    int scale;

    return slot >= 0 && slot < UI_MAX_WINDOWS
           && picture_window_state(&ui_get()->windows[slot], path, sizeof(path), &scale)
           && plat_pathcasecmp(path, source) == 0 && scale == zoom;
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
    ui = ui_get();
    ui->handlers.idle_tick = dismiss_alert;
    ui->handlers.idle_wake = wake_now;
    baseline = plat_block_direct_bytes();
    check(app_catalog_cached("PICTURE.APP", NULL, 0),
          "installed Picture Viewer is in the startup catalog");
    picture_get_info("C:/LOCAL.PNG", &info);
    check(info.width > 0 && plat_block_direct_bytes() == baseline,
          "Get Info reads picture metadata without an app or decoder load");
    local = finder_open_app("C:/LOCAL.PNG", "PICTURE.APP", 0);
    check(window_matches(local, "C:/LOCAL.PNG", PIC_ZOOM_FULL),
          "normal open returns the Picture Viewer window");
    loaded = plat_block_direct_bytes();
    check(loaded > baseline, "first open loads the app and decoder");
    fprintf(report, "Picture Viewer and decoder DPMI bytes: %llu\n", loaded - baseline);
    check(finder_open_app("C:/LOCAL.PNG", "PICTURE.APP", 0) == local
              && plat_block_direct_bytes() == loaded,
          "duplicate open raises the original window");
    if (local >= 0) {
        folder = app_open_folder("C:/", -1, -1);
        check(select_folder_file(folder, "LOCAL.PNG")
                  && folder_menu_responsive(report, folder)
                  && ui_get()->windows[local].in_use,
              "folder File menu responds with Picture Viewer open behind it");
        check(select_folder_file(folder, "PICS.ZIP") && !app_open_with_enabled(),
              "Open With is disabled for an archive in a local folder");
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
    check(app_set_video(640, 480, 8) == FINDER_TRUE, "restore 640x480 for Open With");
    test_missing_picture_bundle();
    local = picture_open_path("C:/LOCAL.PNG");
    check(window_matches(local, "C:/LOCAL.PNG", PIC_ZOOM_FULL),
          "viewer can reopen after unloading and freeing palette cells");
    app_module_shutdown();
    picture_shutdown();
    check(plat_block_direct_bytes() == baseline,
          "shutdown releases an open Picture Viewer");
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
