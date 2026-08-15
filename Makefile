# DOS Finder - Macintosh System Finder Clone for DOS/DJGPP/Linux

# Compiler settings
CC = gcc
CFLAGS = -std=c99 -O2 -Wall -D_GNU_SOURCE=1

# Executable name
EXE = finder.exe

# Required source files
SRCS = main.c

# Build rules
.PHONY: all build debug clean rebuild help

all build: $(EXE)

$(EXE): $(SRCS) Makefile
	$(CC) $(CFLAGS) -o $@ $<

debug: CFLAGS := -std=c99 -g -O0 -Wall -DDEBUG
debug: clean all

clean:
	rm -f *.o $(EXE)

rebuild: clean all

help: build
	@echo "DOS Finder v1.0"
	@echo ""
	@echo "Build complete!"
	@echo "Commands:"
	@echo "  make              Build optimized executable"
	@echo "  make debug        Debug build with symbols"
	@echo "  make clean        Remove compiled files"
	@echo "  make rebuild      Clean and rebuild"
	@echo "  make help         Show this help message"

-include .gitignore
