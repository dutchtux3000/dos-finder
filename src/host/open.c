#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "apps/editor/editor.h"
#include "host/app_module.h"
#include "host/assoc.h"
#include "host/document.h"
#include "apps/cd/cdplay.h"
#include "fs/fs.h"
#include "net/profile.h"
#include "shell/app.h"
#include "shell/connections.h"
#include "platform/plat.h"
#include "ui/finderui.h"

/* One document router. Folders, archives, app bundles, DOS programs, and
 * CD tracks stay on Finder's own routes. Other files follow the saved
 * association, then the factory app, then a single claimant. */

static int
open_associated(const char *logical)
{
    AssocDecision decision;
    char name[FS_NAME_N];
    int result;

    name[0] = '\0';
    if (fs_basename(logical, name, (int)sizeof(name)) != 0) {
        name[0] = '\0';
    }
    assoc_decide_live(name[0] != '\0' ? name : logical, &decision);
    plat_log("document choose %s kind %d app %s", logical, decision.kind,
             decision.app[0] ? decision.app : "(none)");
    if (decision.kind == ASSOC_OPEN) {
        return finder_open_app(logical, decision.app, 0);
    }
    if (decision.kind == ASSOC_MISSING) {
        return assoc_prompt_open(
            logical, "The application chosen for this file is not available.");
    }
    if (decision.kind == ASSOC_CHOOSE) {
        return assoc_prompt_open(logical, "Open with");
    }
    if (decision.kind == ASSOC_NONE || !assoc_text_available()) {
        ui_error("No application is available for this file.");
        return -1;
    }
    result = editor_open_file(logical);
    if (result < 0) {
        return assoc_prompt_open(logical, NULL);
    }
    return result;
}

static int
open_routed(const char *logical, unsigned attr, int text_only)
{
    char base[FS_NAME_N];
    const char *dot;
    int app, number;

    if (logical == NULL || logical[0] == '\0') {
        return -1;
    }
    app_catalog_ensure();
    app = app_launch_file(logical);
    if (app) {
        return app > 0 ? 0 : -1;
    }
    if ((attr & FS_ATTR_DIR) || fs_is_dir(logical) || fs_zip_is_file(logical)) {
        return app_open_folder(logical, -1, -1);
    }
    if (attr & FS_ATTR_TRACK) {
        number = 0;
        base[0] = '\0';
        if (fs_basename(logical, base, (int)sizeof(base)) == 0
            && sscanf(base, "Track %d", &number) == 1 && number > 0) {
            return cdplay_open_track(fs_volume_of(logical), number) >= 0 ? 0 : -1;
        }
        plat_beep();
        return -1;
    }
    if (text_only) {
        return editor_open_file(logical);
    }
    if (fs_is_app_name(logical)) {
        dot = strrchr(logical, '.');
        if (connection_path_id(logical) != 0) {
            if (dot != NULL && strcasecmp(dot, ".BAT") == 0) {
                return editor_open_file(logical);
            }
            ui_alert("Use File > Copy To before running this program.");
            return -1;
        }
        return app_run_program(logical);
    }
    return open_associated(logical);
}

int
finder_open_item(const char *logical, unsigned attr)
{
    unsigned long started;
    int result;

    started = plat_msec();
    result = open_routed(logical, attr, 0);
    if (result < 0) {
        ui_zoom_cancel();
    }
    plat_log_step(started, "document open %s: result %d",
                  logical != NULL ? logical : "(null)", result);
    return result;
}

int
editor_open_path(const char *logical)
{
    return finder_open_item(logical, 0);
}

int
editor_open_text(const char *logical)
{
    int result;

    result = open_routed(logical, 0, 1);
    if (result < 0) {
        ui_zoom_cancel();
    }
    return result;
}

int
finder_open_app(const char *logical, const char *app_id, int remember)
{
    return finder_open_app_sized(logical, app_id, 0, remember);
}

int
finder_open_app_sized(const char *logical, const char *app_id, unsigned long size,
                      int remember)
{
    FinderAppEntry entry;
    char ext[APP_EXT_N], name[FS_NAME_N];
    uint32_t doc;
    int installed, result, err;

    if (logical == NULL || logical[0] == '\0' || app_id == NULL || app_id[0] == '\0') {
        return -1;
    }
    app_catalog_ensure();
    /* Check the bundle on disk before starting a remote transfer. */
    installed = logical[0] != '@' && app_catalog_cached(app_id, NULL, 0);
    if (!installed && app_catalog_entry(app_id, &entry) == 0) {
        assoc_parse_commit();
        installed = 1;
    } else {
        assoc_parse_abort();
    }
    plat_log("document open %s with %s", logical, app_id);
    if (installed) {
        if (logical[0] == '@') {
            err = app_connection_document_path(logical, size, &doc);
            if (err) {
                ui_zoom_cancel();
                if (err != FS_ERR_CANCEL) ui_error(ftp_error(err));
                return -1;
            }
        } else {
            doc = finder_document_open(logical);
            if (doc == 0) {
                ui_error("There is not enough memory.");
                return -1;
            }
        }
        result = app_open_bundle_document(app_id, doc);
        finder_document_release(doc);
    } else {
        ui_error("No application is available for this file.");
        result = -1;
    }
    if (result < 0 || !remember) {
        return result;
    }
    name[0] = '\0';
    if (fs_basename(logical, name, (int)sizeof(name)) != 0) {
        return result;
    }
    assoc_ext_of(name, ext, (int)sizeof(ext));
    if (ext[0] == '\0' || !assoc_app_declares(app_id, ext)) {
        return result;
    }
    if (assoc_store(ext, app_id) == 0) {
        if (prefs_save() != 0) {
            ui_error("Cannot save Finder settings.");
        }
        app_refresh_folders();
        ui_mark_dirty();
    }
    return result;
}
