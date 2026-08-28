/* Pure C File Manager Module */
#include <stdio.h>
#include <stdlib.h>
#ifndef _WIN32
#  include <stdstring.h>  /* Only for read/write on Unix, not DOS */
#endif

void show_directory() {
    puts("Directory: demo");
}

int remove_file(char *file) {
    if (file[0] == '\0') return -1;
    remove(file);
    return 0;
} 

