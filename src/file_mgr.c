/* File Manager - Directory and file operations */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
# include <unistd.h>
#endif

#define MAX_FILES      100
static struct st_file {
    char name[64];
    long size;
} files[MAX_FILES];
