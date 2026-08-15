/* Pure C MS-DOS Finder clone */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>  /* strcmp() declaration */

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
}

