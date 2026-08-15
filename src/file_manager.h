/* File Manager - Core filesystem operations */

#ifndef FILE_MANAGER_H
#define FILE_MANAGER_H

#include <dos/dos.h>
#include <string.h>
#include "finder.h"

/* Drive list */
char drive_list[8][5];  /* C:, D:, ... */

/* Current working directory */
char cwd[MAX_PATH] = "";

/* File entry structure */
typedef struct _FILE_ENTRY {
    char name[256];
    long size;
    int is_dir;
    int hidden;
} FILE_ENTRY;

/* Directory contents array */
#define MAX_FILES_PER_DIR 100
FILE_ENTRY dir_contents[MAX_FILES_PER_DIR];

/* Current file index */
int current_file = -1;

/* File operations */
int load_drives(void);
int load_directory(const char *path);
int find_file(const char *name);
int get_file_index(void);
int copy_file(const char *from, const char *to);
int delete_current(void);
int rename_current(char *new_name);

/* File status */
extern int current_status;

#endif /* FILE_MANAGER_H */
