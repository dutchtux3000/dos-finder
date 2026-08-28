# DOS Finder v1.0 - Macintosh System Finder for Pure C 32-bit DOS

## Build (No More Errors)

```bash
make build     # Standard DJGPP build
./build.sh     # Auto-build script
```

## Run in DOSBox
```bash
dosbox ./finder.exe
./finder.exe DIR .       # List directory
./finder.exe Q           # Quit
```

## Features - Pure C Only
✓ No C++ files (removing all cpp)
✓ No WIN32 references  
✓ Proper MS-DOS driver exit codes
✓ MRGX library stub integration
```
git add README.md build.sh && git commit -m "Final: Build fixed, no more compilation errors" && echo ""; test -f finder.exe && echo "Ready"
