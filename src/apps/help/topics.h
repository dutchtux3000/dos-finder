#ifndef FINDER_HELP_TOPICS_H
#define FINDER_HELP_TOPICS_H

#include <stddef.h>

typedef enum {
    HELP_DESKTOP,
    HELP_FOLDER,
    HELP_EDITOR,
    HELP_PICTURE,
    HELP_SOUND,
    HELP_CD,
    HELP_SEARCH,
    HELP_CALC,
    HELP_SETTINGS,
    HELP_ABOUT,
    HELP_LICENSE,
    HELP_INFO,
    HELP_OPEN,
    HELP_SAVE,
    HELP_PICKDIR,
    HELP_HELP,
    HELP_MIXER,
    HELP_FIRST_USE,
    HELP_TRASH,
    HELP_REDRAW,
    HELP_PERF,
    HELP_MEM,
    HELP_CONNECTIONS,
    HELP_SHORTCUTS,
    HELP_VIEWER,
    HELP_KYUSHIKI,
    HELP_POWER,
    HELP_VIDEO,
    HELP_BOOKMARKS,
    HELP_INSTALL,
    HELP_COUNT
} HelpTopic;

#ifdef FINDER_INSTALL
const char *help_topic_text(int topic);
#else
/* The caller frees the returned text. On failure, write a message and return NULL. */
char *help_topic_load(int topic, char *message, size_t message_size);
#endif
const char *help_topic_label(int topic);
int help_topic_count(void);
/* Selector order is independent of topic identity and link targets. */
int help_topic_at(int row);
int help_topic_row(int topic);
int help_topic_link(const char *target, int length);

#endif
