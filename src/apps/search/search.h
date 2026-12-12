#ifndef FINDER_SEARCH_H
#define FINDER_SEARCH_H

void app_search(void);
/* 1 when the Search window is the front window. */
int app_search_front_is(void);
/* Open the selected search hit. Alerts when nothing is selected. */
void app_search_open_selection(void);
/* 1 when Search is front and a result row is selected. */
int app_search_can_locate(void);
/* 1 when Search is front and one result is selected. Copies that hit. */
int app_search_selected(char *path, int path_n, unsigned *attr, char *name, int name_n);
/* Open the folder that holds the selected hit and select that name. */
void app_search_locate(void);
/* Info for the selected search hit. Alerts when nothing is selected.
 * An audio-CD track beeps. */
void app_search_get_info(void);

#endif
