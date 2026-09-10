# DOS Finder — dual-target (Linux X11 + DJGPP DOS).
# Application CFLAGS stay -std=gnu89. MGRX is built with its own -std=gnu11.

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
MGRX := $(ROOT)/third_party/mgrx-1.5.1
MGRX_X11_LIB := $(MGRX)/lib/unix/libmgrxX.a
MGRX_DJ_LIB  := $(MGRX)/lib/dj2/libmgrx.a
DJGPP_CC     := $(ROOT)/tools/djgpp/bin/i586-pc-msdosdjgpp-gcc
CWSDPMI      := $(ROOT)/bin/CWSDPMI.EXE

CC       ?= gcc
CFLAGS   := -std=gnu89 -Wall -Wextra -Wshadow -Wmissing-prototypes \
            -Wstrict-prototypes -Werror=implicit-function-declaration \
            -fno-common -O2 -I$(MGRX)/include -I$(ROOT)/src
HELLO_SRC := $(ROOT)/src/app/main.c

.PHONY: all bootstrap bootstrap-djgpp hello-linux hello-dos linux dos \
        run-linux run-dosbox test-fs clean distclean

all: hello-linux

bootstrap:
	$(ROOT)/scripts/bootstrap.sh

bootstrap-djgpp: bootstrap
	$(ROOT)/scripts/fetch-djgpp.sh
	$(ROOT)/scripts/fetch-cwsdpmi.sh
	$(ROOT)/scripts/build-mgrx-djgpp.sh

$(MGRX_X11_LIB):
	$(MAKE) bootstrap

$(MGRX_DJ_LIB) $(CWSDPMI):
	$(MAKE) bootstrap-djgpp

bin:
	mkdir -p $(ROOT)/bin

hello-linux: $(MGRX_X11_LIB) bin
	$(CC) $(CFLAGS) -D__XWIN__ -DFINDER_HELLO -o $(ROOT)/bin/finder-linux \
		$(HELLO_SRC) -L$(MGRX)/lib/unix -lmgrxX -lX11 -lm

hello-dos: $(MGRX_DJ_LIB) $(CWSDPMI) bin
	$(DJGPP_CC) $(CFLAGS) -DFINDER_HELLO -o $(ROOT)/bin/FINDER.EXE \
		$(HELLO_SRC) -L$(MGRX)/lib/dj2 -lmgrx -lm

linux: $(MGRX_X11_LIB) bin
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/finder-linux \
		$(HELLO_SRC) -L$(MGRX)/lib/unix -lmgrxX -lX11 -lm

dos: $(MGRX_DJ_LIB) $(CWSDPMI) bin
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/bin/FINDER.EXE \
		$(HELLO_SRC) -L$(MGRX)/lib/dj2 -lmgrx -lm

run-linux: hello-linux
	$(ROOT)/bin/finder-linux

run-dosbox: hello-dos
	$(ROOT)/scripts/run-dosbox.sh

# Host fs tests land in a later PR (no MGRX, no plat_clip.c).
test-fs:
	@echo "test-fs: not in Step 1" >&2
	@exit 1

clean:
	rm -f $(ROOT)/bin/finder-linux $(ROOT)/bin/FINDER.EXE
	rm -f $(ROOT)/src/app/*.o
	rm -rf $(ROOT)/build/dosbox-run

distclean: clean
	rm -rf $(ROOT)/third_party/mgrx-1.5.1 $(ROOT)/tools/djgpp
	rm -f $(ROOT)/bin/CWSDPMI.EXE
