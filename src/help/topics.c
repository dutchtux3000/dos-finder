#include <string.h>
#include "help/topics.h"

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
        "help.md", "mixer.md"
    };
    int i;
    for (i = 0; i < HELP_INSTALL; i++) {
        if ((int)strlen(names[i]) == length && memcmp(names[i], target, (size_t)length) == 0) return i;
    }
    return -1;
#endif
}
