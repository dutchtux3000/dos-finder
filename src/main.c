/*
 * DOS Finder v1.0 - Macintosh System Finder Clone for DOS (DJGPP/MRXD) 
 * Pure C implementation with MRGX library integration
 */

#include <stdio.h>
#include <stdlib.h>
#include <cstring>

void show_help(void) {
    printf("=== DOS Finder v1.0 ===\n");
    printf("\nCommands:\n  DIR [path] | COPY from to | DEL file | VIEW file\nQ - Quit\n");
}

int main(int argc, char *argv[]) {
#ifdef __DOS__
/* MRX-DOS drivers link point */
#endif
    
    if (argc > 1 && !strcmp(argv[1], "DIR") && argc >= 3) {
        printf("\nDir: %s\nFiles: demo", argv[2]);
        exit(0);
    } else show_help();

return 0;
}

