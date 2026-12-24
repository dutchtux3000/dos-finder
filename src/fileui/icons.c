#include "fileui/fileui.h"
#include "res/resources.h"
#ifndef FINDER_INSTALL
#include <string.h>
#include <strings.h>
#include "fs/fs.h"
#include "platform/plat.h"

static int (*g_assoc_icon)(const char *name, char *icon, int n);

void
fileui_set_assoc_icon(int (*fn)(const char *name, char *icon, int n))
{
    g_assoc_icon = fn;
}

static const UiIcon *
icon_by_name(const char *name)
{
    static const UiIcon *(*const known[])(void) = {
        icon_folder, icon_apps,   icon_program,    icon_app,    icon_document,
        icon_file,   icon_image,  icon_movie,      icon_sound,  icon_midi,
        icon_zip,    icon_disk,   icon_ftp,        icon_floppy, icon_cdrom,
        icon_track,  icon_trash,  icon_trash_full, icon_alert,  icon_info,
        icon_error,  icon_finder, icon_search};
    const UiIcon *icon;
    int i;

    if (name == NULL || name[0] == '\0') {
        return NULL;
    }
    for (i = 0; i < (int)(sizeof(known) / sizeof(known[0])); i++) {
        icon = known[i]();
        if (icon != NULL && strcasecmp(icon->name, name) == 0) {
            return icon;
        }
    }
    for (i = 0; i < 7; i++) {
        icon = icon_settings(i);
        if (icon != NULL && strcasecmp(icon->name, name) == 0) {
            return icon;
        }
    }
    return NULL;
}

static int
name_has_app_suffix(const char *name)
{
    const char *dot;

    if (name == NULL) {
        return 0;
    }
    dot = strrchr(name, '.');
    if (dot == NULL) {
        return 0;
    }
    return plat_pathcasecmp(dot, ".APP") == 0;
}

/* Same directory as app_catalog_root: the install directory plus APPS. */
static int
path_is_apps_folder(const char *path)
{
    char install[FS_PATH_N];
    char root[FS_PATH_N];

    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    if (plat_install_dir(install, (int)sizeof(install)) != 0) {
        return 0;
    }
    if (fs_join(root, (int)sizeof(root), install, "APPS") != 0) {
        return 0;
    }
    return plat_pathcasecmp(root, path) == 0;
}

const UiIcon *
icon_for_name(int is_dir, const char *name, const char *path)
{
    char named[16];
    char parent[FS_PATH_N];
    const UiIcon *icon;

    if (is_dir) {
        if (path_is_apps_folder(path)) {
            return icon_apps();
        }
        if (name_has_app_suffix(name) && fs_parent(path, parent, sizeof(parent)) == 0
            && path_is_apps_folder(parent)) {
            return icon_app();
        }
        return icon_folder();
    }
    if (fs_is_app_name(name)) {
        return icon_program();
    }
    if (fs_is_zip_name(name)) {
        return icon_zip();
    }
    named[0] = '\0';
    icon = NULL;
    if (g_assoc_icon != NULL && g_assoc_icon(name, named, (int)sizeof(named))) {
        icon = icon_by_name(named);
    }
    if (icon != NULL) {
        return icon;
    }
    if (fs_is_image_name(name)) {
        return icon_image();
    }
    if (fs_is_midi_name(name)) {
        return icon_midi();
    }
    if (fs_video_kind(name)) return icon_movie();
    if (fs_is_sound_name(name)) {
        return icon_sound();
    }
    if (fs_is_text_name(name)) {
        return icon_document();
    }
    return icon_file();
}
#endif
