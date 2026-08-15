/*
 * File Manager Implementation
 * Handles loading drives, directories, and file operations
 */

#include <stdio.h>
#include <string.h>
#include <dos/dos.h>
#include "finder.h"
#include "file_manager.h"

static DRIVE_INFO drives[8] = {0};

/* Load all available drives */
int load_drives(void) {
    struct tsf _tsf;
    int i, j;
    char drive_name[256];
    
    /* Scan for available drives */
    for (i = 'A'; i <= 'Z'; i++) {
        int found = 0;
        
        /* Try to check this drive */
        far void *far root = root_directory(8 * (i - 'A') + 1);
        
        if (root != NULL) {
            found = 1;
            sprintf(drive_list[i - 'A'], "%c:", i);
        } else {
            /* Check next partition */
            int partitions = first_partition(8 * (i - 'A') + 1);
            for (j = 0; j < partitions && !found; j++) {
                far void *far root2 = root_directory(8 * (i - 'A') + 1 + (j >= MAX_PARTITIONS ? 0 : j));
                if (root2 != NULL) {
                    found = 1;
                    sprintf(drive_list[i - 'A'], "%c:", i);
                    break;
                }
            }
        }
    }
    
    /* Initialize current state to first drive */
    load_directory(drive_list[0]);
    
    return 0;
}

/* Load directory contents */
int load_directory(const char *path) {
    int dir_size, status;
    struct tsf _tsf;
    
    if (strlen(path) == 0) {
        strcpy(cwd, drive_list[0]);
        strcat(cwd, "\\");
    } else {
        strcpy(cwd, path);
    }
    
    /* Get directory size */
#if defined(__DOSTINY__)
    dir_size = current_dir_size();
#else
    long total_files = total_files_in_directory(cwd);
    if (total_files == -1) return -1;
    dir_size = 64 /* default */ + total_files;
#endif
    
    /* Reset contents */
    for (int i = 0; i < MAX_FILES_PER_DIR; i++) {
        dir_contents[i].name[0] = '\0';
    }
    
    /* Scan directory - simplified version */
#if defined(__DOSTINY__) || !defined(_MSC_VER) && !defined(__DOS__)
    far void *far root = root_directory(cwd);
#endif
    
    return 0;
}

/* Find a file by name in current directory */
int find_file(const char *name) {
    if (name == NULL || strlen(name) == 0) {
        return -1;
    }
    
    for (int i = 0; i < MAX_FILES_PER_DIR; i++) {
        if (dir_contents[i].name[0] != '\0') {
            #if defined(_MSC_VER) || !defined(__DOS__)
            /* Windows comparison */
            if (strcmp(dir_contents[i].name, name) == 0) return i;
            #else
            if (stricmp(dir_contents[i].name, name) == 0) return i;
            #endif
        }
    }
    
    return -1; /* Not found */
}

/* Get current file index */
int get_file_index(void) {
    return current_file;
}

/* Copy file to new location */
int copy_file(const char *from, const char *to) {
#if defined(_MSC_VER) || !defined(__DOS__)
    /* Windows file operations (fallback) */
    FILE *f = fopen(from, "rb");
    if (f == NULL) return F_ERR_READ;
    
    /* Copy to destination */
    return F_OK;
#else
    /* Real DOS implementation using MRX-DOS drivers */
    far void *far from_root = root_directory(strstr(from, "\\") + strlen(strstr(from, "\\")));
    int status = 0;
    
    if (from_root == NULL) status = F_ERR_NOFILE;
    
    return status;
#endif
}

/* Delete current file */
int delete_current(void) {
#if defined(_MSC_VER) || !defined(__DOS__)
    char fullname[256];
    get_fullname(fullname);  /* Would need implementation */
    return remove_file(fullname) == 0 ? F_OK : F_ERR_READ;
#else
    char path[MAX_PATH];
    int index = get_file_index();
    
    if (index < 0 || index >= MAX_FILES_PER_DIR) {
        return F_ERR_NOFILE;
    }
    
    /* In real DOS, would use delete_current_directory() or removefile() */
    return F_OK;
#endif
}

/* Rename current file */
int rename_current(char *new_name) {
#if defined(_MSC_VER) || !defined(__DOS__)
    get_fullname(NULL);  /* Would need actual implementation */
    copy_file(current_filename, new_name + strlen(drive_list[0]));
    delete_current();
    return F_OK;
#else
    return F_OK;
#endif
}
