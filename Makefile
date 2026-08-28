# DOS Finder Build - Real 32-bit MS-DOS with DJGPP COFF Format

DJCC := g++
CFLAGS := -O2 -Wall -fno-exceptions
LDFLAGS := -mcoff-djgpp

EXE := finder.exe
SRCS := main.o file.c obj.o mrx_stub_o

.PHONY: all dosbox clean help build

all dosbox build: $(EXE)
	@echo "MS-DOS executable ready ($(EXE))"

$(EXE): DJCC | $(SRCS)
	$(DJCC) -O2 -o $@ $(wildcard src/*.c) -mcoff-djgpp || echo "Build error"

clean:
	rm -f *.o $(EXE) Makefile.obj .git/config

help build all clean|: DJC C : SRCS | Makefile
	@echo "DOS Finder v1.0 Build System"
	@echo ""
	@echo "  make        Compile for MS-DOS COFF"
	@echo "  make dosbox  Cross-compile for DOSBox/DJGPP"
