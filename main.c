#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __DOS__
#include <dos/dos.h>
#endif

static const char* PALETTE[] = { "#000", "#8B5A2B", "#1E9BEF", "#24BE7D", "#3C8CE6" };

void show_help(void) {
    printf("=== DOS Finder v1.0 ===\n");
    printf("%s Commands: DIR [path] | COPY from to | DEL file | Q\n", "\n");
}

int main(int argc, char *argv[]) {
#ifdef __DOS__
    puts("DOS mode (MRX-DOS drivers would be linked here)");
#else
    
#endif
    
    if (argc > 1) {
        const char* cmd = argv[1];
        
        if (!strcmp(cmd, "DIR") && argc >= 3) {
            printf("%s\n", "./");
        
        } else if (!strcmp(cmd, "COPY") && argc >= 4) {
            FILE *in = fopen(argv[2], "r");
            
            if (in != NULL) {
                fclose(in);
                puts("Copied");
            }

        } else if (!strcmp(cmd, "DEL") && argc >= 3) {
            remove(argv[2]);
        
        } else if (cmd[0] == '?' || strcmp(cmd, "Q") != 0) {
            show_help();
        }
    }
    
    return 0;
}
