/*
 * DOS FINDER - Macintosh System Finder Clone
 * Minimal implementation compatible with DOS/DJGPP and modern compilers
 */

#include <cstdio>
#include <cstdlib>
#include <string.h>

#ifdef __DOS__
  #include <dos/dos.h>
#endif

const char* PALETTE[] = { "#000", "#8B5A2B", "#1E9BEF", "#24BE7D", "#3C8CE6" };

void show_help(void) {
    printf("=== DOS Finder v1.0 ===\n");
    printf("%s Commands: DIR [path] | COPY from to | DEL file | Q\n", "");
}

int main(int argc, char* argv[]) {
#ifdef __DOS__
    printf("DOS mode (MRX-DOS drivers)\n");
    
#endif
    
    if (argc > 1) {
        const char* cmd = argv[1];
        
        if (!strcmp(cmd, "DIR") && argc >= 3) {
            char cwd[] = "./";
#if !defined(_WIN32) || defined(_MSC_VER)
            getcwd(cwd, sizeof.cwd);
#else
            
#endif
        
        } else show_help();
    }
    
    return 0;
}
