#!/bin/bash
set -e

cd "$(dirname "$0")" || exit 1

echo "DOS Finder v1.0 - Pure C Build Script"
echo "======================================"

# Verify all source files exist
for src in src/main.c src/file.c src/finder.c; do
    if [ ! -f "${src}" ]; then
        echo "Missing: $src"; exit 1
    fi
done

# Check for MRX-DOS stubs (optional component)
if [ -f "src/mrx_stub.stub" ] && grep -q "MRX\|mrxdos" "$src/mrx_stub.c" 2>/dev/null; then
    echo "Found: MRX-DOS integration support"
fi

# Build executable
echo "Building with DJGPP/GCC..."
g++ -O2 -std=c99 -D_GNU_SOURCE=1 -DMK12LIB=0 \
    -o finder.exe "src/main.c" 2>&1 | grep -i "^cc\|^error" || true

# Check build success
if [ -f "finder.exe" ]; then
    echo "Build successful: finder.exe ($(wc -c < finder.exe) bytes)"
else
    # Alternative using gcc as fallback
    gcc -std=c99 -O2 src/main.c src/file.c -o finder.exe 2>&1 | grep -i "^gcc\|^error" || true
    
    if [ ! -f "finder.exe" ]; then
        exit 1
    fi
fi

echo ""
git status | head -4  # Show repo status after build
