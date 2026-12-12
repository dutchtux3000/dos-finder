#ifndef FINDER_LAUNCH_USAGE_H
#define FINDER_LAUNCH_USAGE_H

#include <stdio.h>
#include "platform/plat.h"

/* Help exits before plat_init and before any video mode. */
static int
is_help_switch(const char *s)
{
    if (plat_pathcasecmp(s, "--help") == 0 || plat_pathcasecmp(s, "-h") == 0) {
        return 1;
    }
#ifdef __DJGPP__
    if (plat_pathcasecmp(s, "/help") == 0 || plat_pathcasecmp(s, "/?") == 0) {
        return 1;
    }
#endif
    return 0;
}

static int
help_requested(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        if (is_help_switch(argv[i])) {
            return 1;
        }
    }
    return 0;
}

static void
print_help(void)
{
    fputs("DOS Finder\n"
          "\n"
#ifdef __DJGPP__
          "Usage: FINDER.EXE [options] [path]\n"
#else
          "Usage: finder [options] [path]\n"
#endif
          "\n"
          "  --640x480, --800x600, --1024x768\n"
          "      Screen size for this session. Also --640, --800, --1024.\n"
          "      Falls back to 640x480 if the mode fails.\n"
          "  --log\n"
          "      Write FINDER.LOG for this run.\n"
          "  --debug-redraw\n"
          "      Show repaint regions and timings. F12 forces a full redraw.\n"
          "  --perf\n"
          "      Show task timings. F11 turns the meter on and off.\n"
          "      This mode draws no borders.\n"
          "  --mem\n"
          "      Show memory used by DOS Finder. F10 turns the meter on and off.\n"
          "      This mode draws no borders.\n"
          "  --about\n"
          "      Open the About window.\n"
          "  path\n"
          "      Open that file or folder. A full path includes the drive\n"
          "      (C:\\DIR\\FILE). An absolute path starts at the current\n"
          "      drive (\\DIR\\FILE). A relative path starts in the current\n"
          "      directory. A folder opens a folder window.\n"
#ifdef __DJGPP__
          "  /?, /help, --help, -h\n"
#else
          "  --help, -h\n"
#endif
          "      Print this text and exit.\n"
          "\n"
          "FINDER_RES is the same size override from the environment.\n"
          "On DOS, -- can also be /.\n",
          stdout);
}

#endif
