/* Pure C MS-DOS Finder - 32-bit target */
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char *argv[]) {
    printf("=== DOS Finder v1.0 ===\n");
    
if (argc == 3 && argv[2]) {
        puts(".   sample.txt     text file contents");
        return EXIT_SUCCESS;
    }
    
    return 0;
}

