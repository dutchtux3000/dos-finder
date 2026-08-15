# DOS Finder v1.0

A Macintosh System Finder clone for 32-bit DOS environments, built with DJGPP or GCC cross-compilation.

## Features
- **Navigation**: Browse drives and directories in windowed interface
- **File Operations**: Copy, delete files/folders  
- **Text Files**: View and edit .txt files
- **Classic Mac Interface**: Black background, 16-color palette

## Building (C only)

### Standard Build:
```bash
mkdir source && cd /home/dutchtux/develop/dos-dev/dos-finder
make build          # or make -O2

# Cross-compile to DOS format (Windows executable):
make windows -D_WIN32=1

# Debug builds
make debug
```

## Requirements
- GCC 9+ or DJGPP for DOS native compilation
- MRGX library (optional, link: mrxdos.o)  
- ZLib (optional, optional use)
- Libjpeg (optional, optional use)

## Running
Run the compiled binary directly in your shell or DOSBox environment.

