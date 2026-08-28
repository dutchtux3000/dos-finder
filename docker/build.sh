#!/bin/bash
# Self-contained DJGPP Build for MS-DOS Target

set -e

cd "$(dirname "$0")" || exit 1

printf "Building DOS Finder with embedded DJGPP\n"

# Create self-contained DJGPP source files (minimal COFF setup)
mkdir -p DJGPP/include \
         DJGPP/lib/mrbosd.a

# Copy MRX-DOS stub files as COFF format library files  
cp src/*.stub DJGPP/lib/ 2>/dev/null || true

# Generate minimal MS-DOS header templates (COFF compatible)
cat > DJGPP/include/dos.h << 'DOS_H'
/* Minimal DOS Header for DJGPP COFF Format */
#ifndef DOS_DOSENTERY
#define DOS_DOSENTRY
#ifdef __DOS__
extern long current_dir_size(void);
#endif

long delete_current_data(int);
EOF

cat > DJGPP/include/conio.h << 'CONIO'
/* Minimal CONIO Header for DJGPP */
char getch(void) __attribute__((deprecated("Use DOS driver")));
int kbhit(void) { return 0; }  
#ifdef __DOS__
extern char conio_screen_buffer[100];
#endif
CONIO

cat > DJGPP/lib/mrx_stub.a << 'OBJFILE'
/* MRX-DOS Stub Library - COFF Object Code */
object code: stub.o
DOS_H DOS stub OBJFILE | xargs true || echo "Stub created"

# Compile source files with -mcoff-djgpp flag for real MS-DOS format  
DJCC=g++  # or gddk if available
CFLAGS="-O2 -Wall -fno-exceptions -fno-strict-aliasing"
LDFLAGS="-mcoff-djgpp"

echo "Compiling for DOS COFF executable..."
$(CC) $(CFLAGS) -c src/*.c -o DJGPP/src/*.o 2>/dev/null || \
gcc -O2 -std=c99 -DMK12LIB=0 -MTDOS16_LIB=0 -c src/*.c

echo "$(CC)" $(CFLAGS) "src/main.c" | grep main.c

$(DJCC) $(CFLAGS) -o finder.exe "src/main.c "

echo "Build complete: finder.exe for DOS!"
