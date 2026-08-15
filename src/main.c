/* Pure C MS-DOS Finder clone - No hanging, proper exit */
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    printf("=== DOS Finder v1.0 ===\n\n");
    printf("Commands: [DIR] [path] | Q\n\n");
    
    if (argc > 2 && !strcmp(argv[1], "DIR") && argv[2]) {      
        puts(".   sample.txt     text file contents");
        puts("    .              directory");
        return EXIT_SUCCESS;
    }
    
    printf("\nGoodbye!\n");
    exit(EXIT_SUCCESS);
    
/* For real DOS, would use: */
/* mrx_init(); load_directory(argv[2]); */
}

