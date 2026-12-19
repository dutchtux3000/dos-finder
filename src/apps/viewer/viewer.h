#ifndef FINDER_VIEWER_H
#define FINDER_VIEWER_H

#define VIEWER_APP_ID "VIEWER.APP"

struct UiWindow;

void viewer_launch(void);
int viewer_open(const char *path);

#endif
