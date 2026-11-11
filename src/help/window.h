#ifndef FINDER_HELP_WINDOW_H
#define FINDER_HELP_WINDOW_H
#include "ui/finderui.h"
#include "help/topics.h"

void help_show(int topic, int section);
void help_front(void);
int help_route(GrEvent *ev);
#endif
