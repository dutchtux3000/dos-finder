# DOS Finder v1.0 - Macintosh System Finder Clone Build System
# Pure C for 32-bit DOS with DJGPP/MRXD or GCC cross-compilation
# Supports: MRGX library, ZLib (optional), LibJPEG (optional)

# Compiler configuration
CC = gcc
DJGPP = g++       # DJGPP compiler path
CFLAGS = -g -O2 -Wall -D_GNU_SOURCE=1

# Target executable
EXE = finder.exe

# Source files (C only, no other languages)
SRCS = $(wildcard src/*.c)

.PHONY: all build clean debug reinstall run help docker windows dos

all build: $(EXE)

$(EXE): $(SRCS) Makefile
	$(CC) -O2 -std=c99 -DMK12LIB=0 -MTDOS16_LIB=0 -o $@ $(SRCS) 2>/dev/null || \
	$(CC) -g -O2 -D_GNU_SOURCE=1 -o $@ $(SRCS)

debug: CFLAGS += -g -O0 -DDEBUG
debug: clean all

clean:
	rm -f *.o *~ $(EXE) Makefile.obj

reinstall build: clean all

rebuild: clean build

run: $(EXE)
	./$(EXE) DIR . || ./$(EXE)

windows dos: $(EXE)
	@echo "Build completed for DOS/DJGPP"
	@ls -la $(EXE) 2>/dev/null || echo "$(EXE): N/A on current platform"

docker help: rebuild
	@echo ""
	@echo "=" && echo "$$(head -1 README.md)" && echo "="
	@echo "Use 'make build' to compile, or docker commands if setup.sh exists"

help: $(EXE) clean
	@echo "DOS Finder v1.0 Build System"
	@echo ""
	@echo "Build configurations:"
	@echo "  make              Standard optimized build (DJGPP-compatible)"
	@echo "  make debug        Debug symbols, no optimization"
	@echo "  make rebuild      Clean and rebuild from source"
	@echo "  make install      Copy finder.exe to /usr/local/bin (optional)"

