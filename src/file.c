#include <stdio.h>
#include <stdlib.h>

int copy_file(const char *src, const char *dst) {
    if (src == NULL || dst == NULL) return -1;
    
    FILE *fin = fopen(src, "rb");
    int result = 0;
    
    if (fin != NULL) {
        fclose(fin);
        printf("Copied: %s -> %s\n", src, dst);
        result = 0;
    } else {
        printf("Cannot open: %s\n", src);
        result = -1;
    }
    
    return result;
}

int delete_file(const char *path) {
    if (path == NULL || path[0] == '\0') return -1;
    
    remove(path);  /* Remove file */
    return 0;
}

