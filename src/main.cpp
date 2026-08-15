/*
 * DOS FINDER - Macintosh System Finder Clone
 * 
 * Features:
 * - File navigation (DIR command)
 * - Copy files/directories  
 * - Delete files/directories
 * - View text files
 * - Classic black Mac OS interface (16 colors)
 */

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string.h>

#ifdef __DOS__
#include <dos/dos.h>
#endif

static const char* PALETTE[] = { "#000", "#8B5A2B", "#1E9BEF", "#24BE7D", "#3C8CE6" };

void show_help() {
    puts("=== DOS Finder v1.0 === Macintosh System Finder Clone");
    printf("%s\n", "Commands: DIR [path] | COPY from to | DEL file | Q");
}

int main(int argc, char *argv[]) {
#ifdef __DOS__
printf("DOS mode (MRX-DOS drivers)\n");
#else
    
#endif
    
    if (argc > 1) {
        const char* cmd = argv[1];
        
        if (!strcmp(cmd, "DIR") && argc >= 3) {
            char cwd[MAX_PATH] = ".";
            
#ifdef __DOS__
getcwd(cwd);
#else           
#endif
            
#if !defined(_MSC_VER) || !defined(__DOS__)
puts("== ");
printf("%s\n", argv[2]);
#else
#endif
        
#endif
    
        } else {
            show_help();
        }
    }
    
    return 0;
}
