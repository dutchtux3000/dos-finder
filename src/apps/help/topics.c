#include <string.h>
#include "apps/help/topics.h"

#ifdef FINDER_INSTALL
#include "help_install.h"
#else
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include "platform/plat.h"
#include "zip/zipio.h"

static const char *const names[] = {
    "desktop.md",  "folder.md", "editor.md",      "picture.md",   "sound.md",
    "cd.md",       "search.md", "calc.md",        "settings.md",  "about.md",
    "license.md",  "info.md",   "open.md",        "save.md",      "pickdir.md",
    "help.md",     "mixer.md",  "firstuse.md",    "trash.md",     "redraw.md",
    "perf.md",     "mem.md",    "connections.md", "shortcuts.md", "viewer.md",
    "kyushiki.md", "power.md",  "video.md",       "bookmarks.md"};
#endif

static const char *const labels[] = {"Desktop",
                                     "Folders",
                                     "Text editor",
                                     "Pictures",
                                     "Sound",
                                     "CD player",
                                     "Search",
                                     "Calculator",
                                     "Settings",
                                     "About DOS Finder",
                                     "License and Attribution",
                                     "Info",
                                     "Open",
                                     "Save",
                                     "Choose a folder",
                                     "Help",
                                     "Sound mixer",
                                     "First time use",
                                     "Trash",
                                     "Redraw diagnostics",
                                     "Performance",
                                     "Memory",
                                     "Connections",
                                     "General Shortcuts",
                                     "Viewer",
                                     "Kyushiki",
                                     "Reboot and Shut Down",
                                     "Video Player",
                                     "Bookmarks",
                                     "Installation"};

int
help_topic_count(void)
{
#ifdef FINDER_INSTALL
    return 1;
#else
    return HELP_INSTALL;
#endif
}

int
help_topic_at(int row)
{
#ifdef FINDER_INSTALL
    return row == 0 ? HELP_INSTALL : -1;
#else
    static const int order[] = {
        HELP_FIRST_USE, HELP_SHORTCUTS, HELP_DESKTOP,  HELP_TRASH,     HELP_CONNECTIONS,
        HELP_FOLDER,    HELP_OPEN,      HELP_PICKDIR,  HELP_SEARCH,    HELP_INFO,
        HELP_EDITOR,    HELP_VIEWER,    HELP_KYUSHIKI, HELP_BOOKMARKS, HELP_SAVE,
        HELP_PICTURE,   HELP_SOUND,     HELP_VIDEO,    HELP_CD,        HELP_MIXER,
        HELP_CALC,      HELP_SETTINGS,  HELP_HELP,     HELP_ABOUT,     HELP_LICENSE,
        HELP_REDRAW,    HELP_PERF,      HELP_MEM,      HELP_POWER};
    return row >= 0 && row < help_topic_count() ? order[row] : -1;
#endif
}

int
help_topic_row(int topic)
{
    int row;
    for (row = 0; row < help_topic_count(); row++) {
        if (help_topic_at(row) == topic) return row;
    }
    return -1;
}

const char *
help_topic_label(int topic)
{
    return labels[topic >= 0 && topic < HELP_COUNT ? topic : HELP_HELP];
}

#ifdef FINDER_INSTALL
const char *
help_topic_text(int topic)
{
    (void)topic;
    return g_help_install;
}
#else
char *
help_topic_load(int topic, char *message, size_t message_size)
{
    char path[PLAT_PATH_N];
    const char *name;
    char *text;
    void *data;
    unsigned long started, len;
    int status, error;

    started = plat_msec();
    name = names[topic >= 0 && topic < HELP_INSTALL ? topic : HELP_HELP];
    if (plat_sibling_path("HELP.ZIP", path, sizeof(path)) != 0) {
        error = errno;
        plat_log_step(started, "Locate HELP.ZIP: error %d (%s)", error,
                      strerror(error));
        snprintf(message, message_size, "Cannot locate HELP.ZIP.");
        return NULL;
    }
    plat_log("Reading Help topic %s from %s", name, path);
    errno = 0;
    status = zipio_read(path, NULL, name, &data, &len);
    error = errno;
    if (status != ZIPIO_OK) {
        plat_log_step(started,
                      "Read Help topic %s from %s: zip status %d, error %d (%s)", name,
                      path, status, error, error != 0 ? strerror(error) : "none");
        if (status == ZIPIO_NOTFOUND) {
            snprintf(message, message_size, "%s is missing from HELP.ZIP.", name);
        } else if (status == ZIPIO_IO && error == ENOENT) {
            snprintf(message, message_size, "HELP.ZIP is missing.");
        } else {
            snprintf(message, message_size, "Cannot read HELP.ZIP.");
        }
        return NULL;
    }
    plat_log_step(started, "Read Help topic %s from %s: zip status %d, %lu bytes", name,
                  path, status, len);
    if (len == 0 || memchr(data, '\0', len) != NULL) {
        plat_log("Invalid Help text in %s/%s", path, name);
        snprintf(message, message_size, "Cannot read %s in HELP.ZIP.", name);
        free(data);
        return NULL;
    }
    text = realloc(data, len + 1);
    if (text == NULL) {
        error = errno;
        plat_log("Allocate Help text for %s/%s: error %d (%s)", path, name, error,
                 strerror(error));
        snprintf(message, message_size, "Not enough memory to load %s.", name);
        free(data);
        return NULL;
    }
    text[len] = '\0';
    return text;
}
#endif

int
help_topic_link(const char *target, int length)
{
#ifdef FINDER_INSTALL
    return length == 10 && memcmp(target, "install.md", 10) == 0 ? HELP_INSTALL : -1;
#else
    int i;
    for (i = 0; i < HELP_INSTALL; i++) {
        if ((int)strlen(names[i]) == length
            && memcmp(names[i], target, (size_t)length) == 0) {
            return i;
        }
    }
    return -1;
#endif
}
