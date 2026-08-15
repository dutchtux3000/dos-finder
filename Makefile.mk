# Minimal DJGPP/DOS-compatible Makefile for DOS Finder

DJGPP ?= g++ -mcoff-djgpp
CFLAGS = -Wall -O2 -D_GNU_SOURCE

SRCS = main.cpp
EXE = finder.exe

.PHONY: all clean rebuild debug help build windows

all: $(EXE)

$(EXE): $(SRCS) Makefile.mk
	$(DJGPP) $(CFLAGS) -o $@ $<

build: all
	@echo "$(EXE) built successfully"
	@ls -l $(EXE) || true

clean:
	rm -f *.o *~ $(EXE) *.exe

debug: CFLAGS = -g -Wall -O0
debug: all

help:
	@echo "DOS Finder Build System"
	@echo ""
	@echo "Build options:"
	@echo "  make          - Standard build (optimized)"
	@echo "  make debug    - Build with debug symbols"
	@echo "  make clean    - Remove compiled files"
	@echo "  make rebuild  - Clean and rebuild"
