/* Minimal DOS header for self-contained DJGPP */
typedef unsigned short WORD;
typedef unsigned long DWORD;
#define MK12LIB 0
extern char root_directory(int);
long current_dir_size(void) { return 0; }
#define DIRECTORY_NAME "."
#define MAX_PATH 128
