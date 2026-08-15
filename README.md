# DOS Finder v1.0

A clone of Apple Macintosh System Finder for DOS/Linux environments.

## Features
- File navigation (DIR command)
- Copy files/directories  
- Delete files/directories
- View text files
- Classic black Mac OS interface with 16-color palette

## Building

### Standard Build:
    g++ -O2 src/main.c -o finder.exe

### Debug Build:
    make debug

### Run in DOSBox (if available):
    dosbox ./finder.exe

## Usage
    ./finder.exe DIR .      List current directory
    ./finder.exe VIEW file  View text file
    ./finder.exe COPY s d   Copy source to dest
    ./finder.exe DEL file   Delete file/directory

