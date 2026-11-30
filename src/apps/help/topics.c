#include <string.h>
#include "apps/help/topics.h"

#ifdef FINDER_INSTALL
#include "help_install.h"
#else
#include "help_desktop.h"
#include "help_folder.h"
#include "help_editor.h"
#include "help_picture.h"
#include "help_sound.h"
#include "help_cd.h"
#include "help_search.h"
#include "help_calc.h"
#include "help_settings.h"
#include "help_about.h"
#include "help_license.h"
#include "help_info.h"
#include "help_open.h"
#include "help_save.h"
#include "help_pickdir.h"
#include "help_help.h"
#include "help_mixer.h"
#include "help_firstuse.h"
#include "help_trash.h"
#include "help_redraw.h"
#include "help_perf.h"
#include "help_mem.h"
#include "help_connections.h"
#endif

static const char *const labels[] = {
    "Desktop",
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
    "Installation"
};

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
        HELP_FIRST_USE,
        HELP_DESKTOP, HELP_TRASH, HELP_CONNECTIONS, HELP_FOLDER, HELP_OPEN, HELP_PICKDIR,
        HELP_SEARCH, HELP_INFO,
        HELP_EDITOR, HELP_SAVE,
        HELP_PICTURE, HELP_SOUND, HELP_CD, HELP_MIXER,
        HELP_CALC, HELP_SETTINGS,
        HELP_HELP, HELP_ABOUT, HELP_LICENSE, HELP_REDRAW, HELP_PERF,
        HELP_MEM
    };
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

const char *
help_topic_text(int topic)
{
#ifdef FINDER_INSTALL
    (void)topic;
    return g_help_install;
#else
    static const char *const texts[] = {
        g_help_desktop,
        g_help_folder,
        g_help_editor,
        g_help_picture,
        g_help_sound,
        g_help_cd,
        g_help_search,
        g_help_calc,
        g_help_settings,
        g_help_about,
        g_help_license,
        g_help_info,
        g_help_open,
        g_help_save,
        g_help_pickdir,
        g_help_help,
        g_help_mixer,
        g_help_firstuse,
        g_help_trash,
        g_help_redraw,
        g_help_perf,
        g_help_mem,
        g_help_connections,
    };
    return texts[topic >= 0 && topic < HELP_INSTALL ? topic : HELP_HELP];
#endif
}

int
help_topic_link(const char *target, int length)
{
#ifdef FINDER_INSTALL
    return length == 10 && memcmp(target, "install.md", 10) == 0 ? HELP_INSTALL : -1;
#else
    static const char *const names[] = {
        "desktop.md", "folder.md", "editor.md", "picture.md", "sound.md",
        "cd.md", "search.md", "calc.md", "settings.md", "about.md",
        "license.md", "info.md", "open.md", "save.md", "pickdir.md",
        "help.md", "mixer.md", "firstuse.md", "trash.md",
        "redraw.md", "perf.md", "mem.md", "connections.md"
    };
    int i;
    for (i = 0; i < HELP_INSTALL; i++) {
        if ((int)strlen(names[i]) == length && memcmp(names[i], target, (size_t)length) == 0) return i;
    }
    return -1;
#endif
}
