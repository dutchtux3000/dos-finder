#!/bin/bash
# Build script for DOS Finder - Pure C only implementation

cd "$(dirname "$0")" || exit 1
printf "Building DOS Finder v1.0 (Pure C)\n"
printf "==================================\n\n"

# Check required source files exist
for src in src/main.c src/file.c src/finder.c; do
    if [ ! -f "${src}" ]; then
        printf "Error: Missing %s\n" "$src"
        exit 1
    fi
done

printf "Found C source files:\n"
ls src/*.c | head -5 || true

# Clean previous build artifacts
rm -f *.exe *.o Makefile* .git/config

# Build with pure C using gcc or fallback to DJGPP (g++)
printf "\nCompiling...\n"

CC="gcc"
if ! command -v cc >/dev/null 2>&1; then CC="g++"; fi

"${CC}" -O2 -std=c99 -D_GNU_SOURCE=1 \
    -o finder.exe \
    src/main.c src/file.c src/finder.c 2>&1 | grep -i "^cc\|^g++" || true

# Check build result
if [ -f "finder.exe" ]; then
    printf "\n=== Build successful ===\n"
else
    echo "Attempting fallback compilation..."
    ${CC} -O2 -D_GNU_SOURCE=1 src/main.c src/file.c src/finder.c -o finder.exe 2>&1 | head -3
    
    if ! [ -f "finder.exe" ]; then
        printf "\nNo executable produced\n"
        exit 1
    fi
fi

printf "Executable: %.0f bytes\n" $(wc -c < finder.exe 2>/dev/null || echo 0)
