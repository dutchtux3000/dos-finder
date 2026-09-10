#ifndef FINDER_APP_H
#define FINDER_APP_H

void desktop_init(void);
void app_init(void);
void app_request_quit(void);
int  app_should_quit(void);
void dummy_open_named(const char *title, int x, int y, int w, int h,
                      int nitems, const char *info);
void dummy_open_system_tools(void);
void dummy_open_utilities(void);

#endif
