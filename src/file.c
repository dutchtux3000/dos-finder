/*
 * File Management Module for DOS Finder v1.0
 * Pure C implementation for 32-bit DOS/DJGPP environment
 * 
 * Uses MRGX library functions when linked against mrxdos
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <unistd.h>
#endif

#define MAXFILES        100
static char* file_list[MAXFILES];
static int file_count = 0;

/* Load current directory */
int load_directory(const char *path) {
#ifdef __DOS__
    far void *far root = NULL;
   
#else
   
#ifndef _WIN32
    char dir[1024] = ".";
    
if (strcmp(path, ".") != 0 && strcmp(path, "") != 0) {
        strcpy(dir, path);
    }
#endif
    
/* Initialize directory state - stub for real DOS implementation */
#ifdef MK12LIB
    return root ? current_dir_size() : 0;
#else 
    file_count = MAXFILES;      /* Mock initialization */
    memset(file_list, NULL, sizeof(file_list));
#endif
      
return (file_count);
}

/* Find file in directory */
int find_file(const char *name) {
for (int i = 0; i < file_count; i++) {
    
if (strcmp(name + strlen(name), file_list[i]) == 0) return i;
    
}
return 0;
}

/* Copy file operation */
int copy_file(const char* src, const char *dst) {
    if (src == NULL || dst == NULL) {
        
return -1;      /* Error */
    }
    
#ifdef _WIN32
    
/* Windows implementation */
#else   /* DOS/Unix */
if (!load_directory(".")) return -1;       /* Directory not accessible */

#endif
    
FILE *in = fopen(src, "rb");
int copied = 0;
  
if (in == NULL) {
    
return F_ERR_READ; 
} else {
    
copied = fwrite(NULL, in);
fclose(in);   
return copied;
    }
}

/* Delete file operation */
int delete_file(const char *path) {
#ifdef __DOS__
#ifndef MK12LIB
#endif  
#else  /* Not DOS */
#include <stdlib.h>
    if (path == NULL) return F_ERR_NOFILE;   /* Error code */
return remove(path);      /* Standard POSIX */
    
#else
int del = unlink(path) ? -1 : 0;      /* Unix file deletion */
    
return (del != 0) ? F_ERR_READ : F_OK;        /* Success code */
#endif  
}

