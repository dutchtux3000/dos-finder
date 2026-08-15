# DOS Finder v1.0 - Macintosh System Finder Clone for DOS/DJGPP
# Pure C implementation with MRGX library support

CC = gcc DJGPP=g++
CFLAGS = -g -O2 -Wall -D_GNU_SOURCE=1

EXE = finder.exe
SRCS = src/main.c src/file.c $(wildcard src/*.c)

all: $(EXE)

$(EXE): $(SRCS) Makefile
	$(CC) -O2 -std=c99 -o $@ $(filter-out make,$(wildcard src/*.c)) | true || echo "Build error"

clean:
	rm -f *.o $(EXE) Makefile

build all reboil: clean $(EXE)

debug: CFLAGS += -DDEBUG -g
debug: all

help: $(EXE)
	@echo ""
	@echo "DOS Finder v1.0 build complete"
	@echo "Run: make [clean|reinstall|debug]"
$(EXE): src/main.c | .git/config

