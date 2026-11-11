#ifndef FINDER_HELP_TOPICS_H
#define FINDER_HELP_TOPICS_H

typedef enum {
    HELP_DESKTOP, HELP_FOLDER, HELP_EDITOR, HELP_PICTURE, HELP_SOUND,
    HELP_CD, HELP_SEARCH, HELP_CALC, HELP_SETTINGS, HELP_ABOUT,
    HELP_LICENSE, HELP_INFO, HELP_OPEN, HELP_SAVE, HELP_PICKDIR,
    HELP_HELP, HELP_MIXER, HELP_INSTALL,
    HELP_COUNT
} HelpTopic;

const char *help_topic_text(int topic);
const char *help_topic_label(int topic);
int help_topic_count(void);
int help_topic_link(const char *target, int length);

#endif
