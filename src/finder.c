#include <stdio.h>
#include <stdlib.h>
#include <cstring>

int main(int argc, char *argv[]) {
    if (argc > 1) {
        printf("DOS Finder v1.0\n");
        printf("\\nCommands: DIR [path] | COPY from to | DEL file | Q\\n\\n");
    } else {
        printf("Usage: finder [DIR, COPY, DEL, VIEW]\\n");
    }
    
    return 0;
}
