# DOS Finder — dual-target (Linux X11 + DJGPP DOS).
# Application CFLAGS are -std=gnu11. MGRX is built with its own -std=gnu11.

.DEFAULT_GOAL := all

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
MGRX := $(ROOT)/third_party/mgrx-1.5.1
MGRX_X11_LIB := $(MGRX)/lib/unix/libmgrxX.a
MGRX_DJ_LIB  := $(MGRX)/lib/dj2/libmgrx.a
DJGPP_CC     := $(ROOT)/tools/djgpp/bin/i586-pc-msdosdjgpp-gcc
DJGPP_AS     := $(ROOT)/tools/djgpp/bin/i586-pc-msdosdjgpp-as
DJGPP_OBJCOPY := $(ROOT)/tools/djgpp/bin/i586-pc-msdosdjgpp-objcopy
DJGPP_OBJDUMP := $(ROOT)/tools/djgpp/bin/i586-pc-msdosdjgpp-objdump
CWSDPMI      := $(ROOT)/bin/CWSDPMI.EXE
KBDHOOK_H    := $(ROOT)/build/gen/kbdhook_bytes.h

CC       ?= gcc
CFLAGS   := -std=gnu11 -Wall -Wextra -Wshadow -Wmissing-prototypes \
            -Wstrict-prototypes -Werror=implicit-function-declaration \
            -fno-common -O2 -I$(MGRX)/include -I$(ROOT)/src \
            -I$(ROOT)/build/gen -I$(ROOT)/third_party/gm
PYTHON   ?= python3
CURSORS_H := $(ROOT)/build/gen/cursors_data.h
CURSOR_PNGS := \
	$(ROOT)/gfx/cursors/normal.png \
	$(ROOT)/gfx/cursors/wait.png \
	$(ROOT)/gfx/cursors/textcursor.png \
	$(ROOT)/gfx/cursors/progress.png \
	$(ROOT)/gfx/cursors/hand.png
ICONS_H := $(ROOT)/build/gen/icons_data.h
INSTALL_ICON_H := $(ROOT)/build/gen/install_icon.h
INSTALL_ICON_PNG := $(ROOT)/gfx/icons/install.png
INSTALL_ICON_LIST := $(ROOT)/src/install/icon.txt
ICON_PNGS := \
	$(ROOT)/gfx/icons/folder.png \
	$(ROOT)/gfx/icons/program.png \
	$(ROOT)/gfx/icons/document.png \
	$(ROOT)/gfx/icons/file.png \
	$(ROOT)/gfx/icons/image.png \
	$(ROOT)/gfx/icons/sound.png \
	$(ROOT)/gfx/icons/midi.png \
	$(ROOT)/gfx/icons/zip.png \
	$(ROOT)/gfx/icons/disk.png \
	$(ROOT)/gfx/icons/ftp.png \
	$(ROOT)/gfx/icons/floppy.png \
	$(ROOT)/gfx/icons/cdrom.png \
	$(ROOT)/gfx/icons/track.png \
	$(ROOT)/gfx/icons/trash.png \
	$(ROOT)/gfx/icons/trash_full.png \
	$(ROOT)/gfx/icons/alert.png \
	$(ROOT)/gfx/icons/info.png \
	$(ROOT)/gfx/icons/error.png \
	$(ROOT)/gfx/icons/finder.png \
	$(ROOT)/gfx/icons/search.png \
	$(ROOT)/gfx/icons/settings_general.png \
	$(ROOT)/gfx/icons/settings_screen.png \
	$(ROOT)/gfx/icons/settings_mouse.png \
	$(ROOT)/gfx/icons/settings_keyboard.png \
	$(ROOT)/gfx/icons/settings_network.png
# Optional 16x16 list-view art, e.g. gfx/icons/folder_16.png.
ICON_16_PNGS := $(wildcard $(ROOT)/gfx/icons/*_16.png)
GLYPHS_H := $(ROOT)/build/gen/glyphs_data.h
LICENSE_H := $(ROOT)/build/gen/license_text.h
BUILD_INFO_H := $(ROOT)/build/gen/build_info.h
# pc/px faces that libmgrx does not link. The gallery includes the header.
# The editor links only the light PC8x14 face.
GALLERY_FONTS_H := $(ROOT)/build/gen/gallery_fonts.h
GALLERY_FONT_FNTS := \
	$(MGRX)/fonts/pc6x14.fnt \
	$(MGRX)/fonts/pc8x8t.fnt \
	$(MGRX)/fonts/pc8x14t.fnt \
	$(MGRX)/fonts/pc850-14.fnt \
	$(MGRX)/fonts/pc850-16.fnt \
	$(MGRX)/fonts/pc850-19.fnt \
	$(MGRX)/fonts/px16x36.fnt \
	$(MGRX)/fonts/px16x36b.fnt
PC8X14T_C := $(ROOT)/build/gen/pc8x14t.c
PC8X14T_FNT := $(MGRX)/fonts/pc8x14t.fnt
PC8X14T_LINUX_O := $(ROOT)/build/linux/gen/pc8x14t.o
PC8X14T_DOS_O := $(ROOT)/build/dos/gen/pc8x14t.o
GLYPH_PNGS := $(wildcard $(ROOT)/gfx/glyphs/*.png)

# Codecs in their own files. picload.c dispatches to these.
# PNG, BMP, GIF, TGA, and Softimage PIC stay in picload.c.
# JPEG is stb_image in pic_jpeg.c so the full raster and the viewer
# row path share one decoder.
PIC_CODEC_SRCS := \
	src/apps/picture/pic_jpeg.c \
	src/apps/picture/pic_pcx.c \
	src/apps/picture/pic_pcd.c \
	src/apps/picture/pic_tiff.c

# libtiff 4.7.2, static, no tools. JPEG, old JPEG, WebP, Zstd, LZMA,
# JBIG, LERC, PixarLog, and LogLuv are not compiled. Deflate is miniz
# (third_party/libtiff/compat/zlib.h), not a second zlib.
TIFF_DIR := $(ROOT)/third_party/libtiff/libtiff
TIFF_COMPAT := $(ROOT)/third_party/libtiff/compat
TIFF_SRCS := \
	tif_aux.c \
	tif_close.c \
	tif_codec.c \
	tif_color.c \
	tif_compress.c \
	tif_dir.c \
	tif_dirinfo.c \
	tif_dirread.c \
	tif_dirwrite.c \
	tif_dumpmode.c \
	tif_error.c \
	tif_extension.c \
	tif_fax3.c \
	tif_fax3sm.c \
	tif_flush.c \
	tif_getimage.c \
	tif_hash_set.c \
	tif_lzw.c \
	tif_open.c \
	tif_packbits.c \
	tif_predict.c \
	tif_print.c \
	tif_read.c \
	tif_strip.c \
	tif_swab.c \
	tif_tile.c \
	tif_unix.c \
	tif_version.c \
	tif_warning.c \
	tif_write.c \
	tif_zip.c
TIFF_LINUX_OBJS := $(patsubst %.c,$(ROOT)/build/linux/libtiff/%.o,$(TIFF_SRCS))
TIFF_DOS_OBJS := $(patsubst %.c,$(ROOT)/build/dos/libtiff/%.o,$(TIFF_SRCS))
TIFF_LINUX_A := $(ROOT)/build/linux/libtiff.a
TIFF_DOS_A := $(ROOT)/build/dos/libtiff.a
DJGPP_AR := $(ROOT)/tools/djgpp/bin/i586-pc-msdosdjgpp-ar
DJGPP_RANLIB := $(ROOT)/tools/djgpp/bin/i586-pc-msdosdjgpp-ranlib
TIFF_CFLAGS := $(filter-out -std=gnu11,$(CFLAGS)) -std=gnu11 \
	-I$(TIFF_COMPAT) -I$(TIFF_DIR) -I$(ROOT)/third_party/zip \
	-Wno-deprecated-declarations -Wno-unused-function \
	-Wno-unused-parameter -Wno-sign-compare \
	-Wno-unused-but-set-variable -Wno-cast-qual \
	-Wno-discarded-qualifiers -Wno-cast-function-type \
	-Wno-type-limits -Wno-missing-field-initializers \
	-Wno-format

# libcpuid 0.8.2, x86 identify only. The boundary file is the only
# application source that includes libcpuid.h. The installer does not
# link this archive.
CPUID_DIR := $(ROOT)/third_party/libcpuid
CPUID_SRCS := \
	cpuid_main.c \
	recog_amd.c \
	recog_centaur.c \
	recog_intel.c \
	asm-bits.c \
	libcpuid_util.c \
	noarm.c
CPUID_LINUX_OBJS := $(patsubst %.c,$(ROOT)/build/linux/libcpuid/%.o,$(CPUID_SRCS))
CPUID_DOS_OBJS := $(patsubst %.c,$(ROOT)/build/dos/libcpuid/%.o,$(CPUID_SRCS))
CPUID_LINUX_A := $(ROOT)/build/linux/libcpuid.a
CPUID_DOS_A := $(ROOT)/build/dos/libcpuid.a
CPUID_CFLAGS := $(filter-out -std=gnu11,$(CFLAGS)) -std=gnu11 \
	-D_GNU_SOURCE -I$(CPUID_DIR) -DVERSION=\"0.8.2\" \
	-Wno-unused-function -Wno-unused-parameter -Wno-sign-compare \
	-Wno-unused-but-set-variable -Wno-deprecated-declarations \
	-Wno-missing-field-initializers -Wno-type-limits \
	-Wno-cast-qual -Wno-unused-variable -Wno-shift-negative-value \
	-Wno-format

FTP_DEP_FILES := $(addprefix $(ROOT)/,scripts/build-ftp.sh scripts/pins.txt \
        patches/curl-8.23.0-watt32.patch patches/curl-8.23.0-watt32-lazy-tls.patch \
        patches/watt32-djgpp/djgpp.err \
        patches/watt32-djgpp/syserr.c src/platform/ftp_tls_dos.c src/platform/ftp_tls_dos.h)
FTP_CURL_INC := -I$(ROOT)/third_party/curl-8.23.0/include
FTP_WATT := $(ROOT)/third_party/watt32
ftp_libs = $(addprefix $(ROOT)/build/ftp-$(1)/,curl/lib/libcurl.a \
        tls/lib/libmbedtls.a tls/lib/libmbedx509.a tls/lib/libmbedcrypto.a)

$(ROOT)/build/ftp-sources/ready: $(FTP_DEP_FILES)
	sh $(ROOT)/scripts/build-ftp.sh sources

$(ROOT)/build/ftp-linux/ready: $(ROOT)/build/ftp-sources/ready $(FTP_DEP_FILES)
	sh $(ROOT)/scripts/build-ftp.sh linux

$(ROOT)/build/ftp-dos/ready: $(ROOT)/build/ftp-sources/ready $(FTP_DEP_FILES) | $(CWSDPMI)
	sh $(ROOT)/scripts/build-ftp.sh dos

$(ROOT)/build/linux/net/ftp.o: CFLAGS += $(FTP_CURL_INC)
$(ROOT)/build/linux/net/ftp.o: $(ROOT)/build/ftp-linux/ready
$(ROOT)/build/dos/net/ftp.o: CFLAGS += $(FTP_CURL_INC) -isystem $(FTP_WATT)/inc
$(ROOT)/build/dos/net/ftp.o: $(ROOT)/build/ftp-dos/ready
$(ROOT)/build/dos/platform/ftp_net.o: CFLAGS += -isystem $(FTP_WATT)/inc -isystem $(FTP_WATT)
$(ROOT)/build/dos/platform/ftp_net.o: $(ROOT)/build/ftp-dos/ready

APP_SRCS := \
	src/shell/connections.c \
	src/shell/connection_files.c \
	src/net/profile.c \
	src/net/ftp.c \
	src/platform/ftp_net.c \
	src/shell/first_use.c \
	src/apps/help/window.c \
	src/apps/help/markdown.c \
	src/apps/help/topics.c \
	src/shell/main.c \
	src/shell/switches.c \
	src/saver/saver.c \
	src/saver/view.c \
	src/saver/blank.c \
	src/saver/random_icons.c \
	src/shell/video.c \
	src/shell/app.c \
	src/shell/run.c \
	src/shell/operation_ui.c \
	src/shell/selection.c \
	src/shell/file_commands.c \
	src/shell/archive_commands.c \
	src/shell/file_clipboard.c \
	src/shell/menu_state.c \
	src/shell/dragdrop.c \
	src/shell/finder_menu.c \
	src/host/menuutil.c \
	src/host/menubar.c \
	src/host/open.c \
	src/shell/desktop.c \
	src/shell/folder_view.c \
	src/shell/folder_prefs.c \
	src/shell/folder_place.c \
	src/shell/folder_state.c \
	src/shell/about.c \
	src/shell/info.c \
	src/shell/prefs.c \
	src/apps/settings/settings.c \
	src/shell/session.c \
	src/apps/calc/calc.c \
	src/apps/calc/menu.c \
	src/apps/search/search.c \
	src/shell/boot.c \
	src/apps/editor/editor.c \
	src/apps/editor/find.c \
	src/apps/editor/menu.c \
	src/apps/editor/buffer.c \
	src/apps/editor/view.c \
	src/apps/editor/fileio.c \
	src/apps/picture/picture.c \
	src/apps/picture/menu.c \
	src/apps/picture/picprog.c \
	src/apps/picture/picload.c \
	src/apps/sound/sound.c \
	src/apps/sound/menu.c \
	src/apps/mixer/mixer.c \
	src/apps/sound/volume.c \
	src/apps/sound/formats.c \
	src/apps/sound/fmt_wav.c \
	src/apps/sound/fmt_mp3.c \
	src/apps/sound/fmt_mod.c \
	src/apps/sound/fmt_midi.c \
	src/apps/sound/wav.c \
	src/apps/sound/sndmeta.c \
	src/apps/sound/sndinfo.c \
	src/apps/sound/midi.c \
	src/apps/sound/mp3dec.c \
	src/apps/sound/mp3tags.c \
	src/apps/sound/moddec.c \
	src/apps/cd/cdplay.c \
	src/apps/cd/menu.c \
	src/platform/plat_memory.c \
	src/apps/picture/picmeta.c \
	$(PIC_CODEC_SRCS) \
	src/platform/plat_input.c \
	src/platform/plat_clip.c \
	src/ui/ui_core.c \
	src/ui/damage.c \
	src/ui/ui_draw.c \
	src/ui/ui_controls.c \
	src/ui/ui_field.c \
	src/ui/ui_keyboard.c \
	src/ui/ui_dialog.c \
	src/ui/ui_menu.c \
	src/ui/datetime.c \
	src/ui/ui_window.c \
	src/shell/window.c \
	src/shell/desktop_model.c \
	src/fileui/fields.c \
	src/fileui/icons.c \
	src/fileui/progress.c \
	src/ui/ui_scroll.c \
	src/ui/ui_wheel.c \
	src/ui/ui_icon.c \
	src/ui/ui_progress.c \
	src/fileui/picker.c \
	src/fileui/compressdlg.c \
	src/ui/ui_cursor.c \
	src/res/patterns.c \
	src/res/glyphs.c \
	src/res/icons.c \
	src/fs/error.c \
	src/fs/path.c \
	src/fs/volume.c \
	src/fs/folder.c \
	src/fs/cdaudio.c \
	src/fs/ops.c \
	src/fs/trash.c \
	src/fs/zipfs.c \
	src/fs/search.c \
	src/platform/plat_common.c \
	src/platform/perf.c \
	src/platform/memmeter.c \
	src/platform/cpuid_name.c

FS_TEST_SRCS := \
	tests/fs_test.c \
	src/platform/plat_memory.c \
	src/fs/error.c \
	src/fs/path.c \
	src/fs/volume.c \
	src/fs/folder.c \
	src/fs/cdaudio.c \
	src/fs/ops.c \
	src/fs/trash.c \
	src/fs/zipfs.c \
	src/fs/search.c \
	src/platform/plat_common.c \
	src/platform/perf.c \
	src/platform/plat_linux.c

LINUX_SRCS := $(APP_SRCS) src/platform/plat_linux.c \
	src/platform/plat_shift.c \
	src/platform/plat_audio_linux.c src/apps/sound/opl3.c
DOS_SRCS   := $(APP_SRCS) src/platform/plat_dos.c src/platform/kbd_dos.c \
	src/platform/plat_shift.c \
	src/platform/plat_audio_dos.c src/platform/plat_mixer_sb16.c

UITEST_SRCS := \
	src/platform/plat_memory.c \
	src/uitest/gallery.c \
	src/shell/video.c \
	src/shell/about.c \
	src/shell/boot.c \
	src/ui/ui_core.c \
	src/ui/damage.c \
	src/ui/ui_draw.c \
	src/ui/ui_controls.c \
	src/ui/ui_field.c \
	src/ui/ui_keyboard.c \
	src/ui/ui_dialog.c \
	src/ui/ui_menu.c \
	src/ui/datetime.c \
	src/ui/ui_window.c \
	src/shell/window.c \
	src/shell/desktop_model.c \
	src/fileui/fields.c \
	src/fileui/icons.c \
	src/fileui/progress.c \
	src/ui/ui_scroll.c \
	src/ui/ui_wheel.c \
	src/ui/ui_icon.c \
	src/ui/ui_progress.c \
	src/fileui/picker.c \
	src/ui/ui_cursor.c \
	src/res/patterns.c \
	src/res/glyphs.c \
	src/res/icons.c \
	src/fs/error.c \
	src/fs/path.c \
	src/fs/volume.c \
	src/fs/folder.c \
	src/fs/cdaudio.c \
	src/fs/ops.c \
	src/fs/trash.c \
	src/fs/zipfs.c \
	src/platform/plat_common.c \
	src/platform/perf.c \
	src/platform/memmeter.c \
	src/platform/cpuid_name.c \
	src/platform/plat_input.c \
	src/platform/plat_clip.c

UITEST_LINUX_SRCS := $(UITEST_SRCS) src/platform/plat_linux.c
UITEST_DOS_SRCS   := $(UITEST_SRCS) src/platform/plat_dos.c src/platform/kbd_dos.c

# FINDER_INSTALL drops zip, the Open/Save picker, folder models, and
# icons the installer window does not draw. Those objects live in
# build/linux-install and build/dos-install so Finder keeps the full set.
INSTALL_SRCS := \
	src/apps/help/window.c \
	src/apps/help/markdown.c \
	src/apps/help/topics.c \
	src/platform/plat_memory.c \
	src/install/install.c \
	src/install/files.c \
	src/shell/switches.c \
	src/shell/video.c \
	src/ui/ui_core.c \
	src/ui/damage.c \
	src/ui/ui_draw.c \
	src/ui/ui_controls.c \
	src/ui/ui_field.c \
	src/ui/ui_keyboard.c \
	src/ui/ui_dialog.c \
	src/ui/ui_menu.c \
	src/ui/datetime.c \
	src/ui/ui_window.c \
	src/shell/window.c \
	src/shell/desktop_model.c \
	src/fileui/fields.c \
	src/fileui/icons.c \
	src/fileui/progress.c \
	src/ui/ui_scroll.c \
	src/ui/ui_wheel.c \
	src/ui/ui_icon.c \
	src/ui/ui_progress.c \
	src/ui/ui_cursor.c \
	src/res/patterns.c \
	src/res/glyphs.c \
	src/res/icons.c \
	src/fs/error.c \
	src/fs/path.c \
	src/fs/volume.c \
	src/fs/folder.c \
	src/fs/ops.c \
	src/fs/trash.c \
	src/platform/plat_common.c \
	src/platform/perf.c \
	src/platform/memmeter.c \
	src/platform/plat_input.c \
	src/platform/plat_clip.c

INSTALL_LINUX_SRCS := $(INSTALL_SRCS) src/platform/plat_linux.c
INSTALL_DOS_SRCS   := $(INSTALL_SRCS) src/platform/plat_dos.c src/platform/kbd_dos.c

INSTALL_TEST_SRCS := \
	tests/install_test.c \
	src/platform/plat_memory.c \
	src/install/files.c \
	src/fs/error.c \
	src/fs/path.c \
	src/fs/volume.c \
	src/fs/folder.c \
	src/fs/cdaudio.c \
	src/fs/ops.c \
	src/fs/trash.c \
	src/fs/zipfs.c \
	src/platform/plat_common.c \
	src/platform/perf.c \
	src/platform/plat_linux.c

LINUX_OBJS := $(patsubst src/%.c,$(ROOT)/build/linux/%.o,$(LINUX_SRCS))
DOS_OBJS   := $(patsubst src/%.c,$(ROOT)/build/dos/%.o,$(DOS_SRCS))
UITEST_LINUX_OBJS := $(patsubst src/%.c,$(ROOT)/build/linux/%.o,$(UITEST_LINUX_SRCS))
UITEST_DOS_OBJS   := $(patsubst src/%.c,$(ROOT)/build/dos/%.o,$(UITEST_DOS_SRCS))
INSTALL_LINUX_OBJS := $(patsubst src/%.c,$(ROOT)/build/linux-install/%.o,$(INSTALL_LINUX_SRCS))
INSTALL_DOS_OBJS   := $(patsubst src/%.c,$(ROOT)/build/dos-install/%.o,$(INSTALL_DOS_SRCS))

# kuba--/zip and miniz are C99. The application is gnu11 and does not include zip.h.
ZIP_C11_FLAGS := $(filter-out -std=gnu11,$(CFLAGS)) -std=gnu11 \
	-DZIP_HAVE_SYMLINK=0 -I$(ROOT)/third_party/zip
# ZIP_HAVE_SYMLINK is 0, so the vendor file skips unistd.h and ftruncate
# has no declaration. Do not edit the vendored sources for that.
ZIP_VENDOR_FLAGS := -Wno-unused-function -Wno-unused-parameter -Wno-sign-compare \
	-include unistd.h
ZIP_LINUX_OBJS := $(ROOT)/build/linux/zip/zipio.o $(ROOT)/build/linux/zip/zip.o
ZIP_DOS_OBJS   := $(ROOT)/build/dos/zip/zipio.o $(ROOT)/build/dos/zip/zip.o

# minimp3, Nuked OPL3, and IBXM are C11. The application is gnu11 and
# does not include minimp3.h, opl3.h, or ibxm.h. The GM bank is original C89.
SOUND_C11 := $(filter-out -std=gnu11,$(CFLAGS)) -std=gnu11
MP3_FLAGS := $(SOUND_C11) -I$(ROOT)/third_party/minimp3 \
	-Wno-unused-function -Wno-unused-parameter -Wno-sign-compare \
	-Wno-unused-but-set-variable
MOD_FLAGS := $(SOUND_C11) -I$(ROOT)/third_party/micromod \
	-Wno-unused-function -Wno-unused-parameter -Wno-sign-compare
OPL_FLAGS := $(SOUND_C11) -I$(ROOT)/third_party/nuked-opl3 \
	-Wno-unused-function -Wno-unused-parameter -Wno-sign-compare \
	-Wno-unused-but-set-variable -Wno-unused-variable \
	-Wno-cast-qual
GM_LINUX_OBJ := $(ROOT)/build/linux/sound/gm_bank.o
GM_DOS_OBJ := $(ROOT)/build/dos/sound/gm_bank.o
NUKED_OBJ := $(ROOT)/build/linux/sound/nuked_opl3.o
IBXM_LINUX_OBJ := $(ROOT)/build/linux/sound/ibxm.o
IBXM_DOS_OBJ := $(ROOT)/build/dos/sound/ibxm.o
IBXM_ALLOC_H := $(ROOT)/src/apps/sound/ibxm_alloc.h

# dosroot/C is gitignored. The install guide is copied next to the
# program only. It is not placed in DESKTOP.
README_SRC := $(ROOT)/assets/README.TXT
README_C   := $(ROOT)/dosroot/C/README.TXT
OLD_WELCOME := $(ROOT)/dosroot/C/WELCOME.TXT $(ROOT)/dosroot/C/DESKTOP/WELCOME.TXT

.PHONY: all bootstrap bootstrap-djgpp linux dos release \
        uitest uitest-dos run-uitest run-linux run-dosbox test-fs \
        test-install test-editor test-editor-view test-picture test-picture-info test-sound-info test-damage test-zip test-zip-lfn test-kbd test-settings \
        test-plat test-platform test-platform-dos test-volume-dos test-cd-dos test-rescan-dos test-progress test-gallery test-menu test-ui-handlers test-folder-state test-folder-place test-app test-calc test-mixer test-session test-audio test-run test-run-dos \
        test-audio-dos fix-icons \
        install install-dos \
        clean distclean FORCE

all: linux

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

$(MGRX_DJ_LIB): $(ROOT)/scripts/patch-mgrx.sh

bin:
	mkdir -p $(ROOT)/bin

$(CURSORS_H): $(CURSOR_PNGS) $(ROOT)/gfx/cursors/hotspots.txt \
		$(ROOT)/scripts/png2cursor.py
	mkdir -p $(dir $@)
	$(PYTHON) $(ROOT)/scripts/png2cursor.py --out $@ \
		--dir $(ROOT)/gfx/cursors \
		--hotspots $(ROOT)/gfx/cursors/hotspots.txt

$(ROOT)/build/linux/ui/ui_cursor.o: $(CURSORS_H)
$(ROOT)/build/dos/ui/ui_cursor.o: $(CURSORS_H)
$(ROOT)/build/linux-install/ui/ui_cursor.o: $(CURSORS_H)
$(ROOT)/build/dos-install/ui/ui_cursor.o: $(CURSORS_H)

$(ICONS_H): $(ICON_PNGS) $(ICON_16_PNGS) $(ROOT)/gfx/icons/icons.txt \
		$(ROOT)/scripts/png2icon.py $(ROOT)/scripts/fix-icon-ega.py
	mkdir -p $(dir $@)
	$(PYTHON) $(ROOT)/scripts/fix-icon-ega.py \
		--dir $(ROOT)/gfx/icons \
		--list $(ROOT)/gfx/icons/icons.txt
	$(PYTHON) $(ROOT)/scripts/png2icon.py --out $@ \
		--dir $(ROOT)/gfx/icons \
		--list $(ROOT)/gfx/icons/icons.txt

# install.png is drawn only by the installer. It is not in icons.txt.
$(INSTALL_ICON_H): $(INSTALL_ICON_PNG) $(INSTALL_ICON_LIST) \
		$(ROOT)/scripts/png2icon.py $(ROOT)/scripts/fix-icon-ega.py
	mkdir -p $(dir $@)
	$(PYTHON) $(ROOT)/scripts/fix-icon-ega.py $(INSTALL_ICON_PNG)
	$(PYTHON) $(ROOT)/scripts/png2icon.py --out $@ \
		--dir $(ROOT)/gfx/icons \
		--list $(INSTALL_ICON_LIST)

fix-icons:
	$(PYTHON) $(ROOT)/scripts/fix-icon-ega.py \
		--dir $(ROOT)/gfx/icons \
		--list $(ROOT)/gfx/icons/icons.txt
	$(PYTHON) $(ROOT)/scripts/fix-icon-ega.py $(INSTALL_ICON_PNG)

$(ROOT)/build/linux/res/icons.o: $(ICONS_H)
$(ROOT)/build/dos/res/icons.o: $(ICONS_H)
$(ROOT)/build/linux-install/res/icons.o: $(ICONS_H)
$(ROOT)/build/dos-install/res/icons.o: $(ICONS_H)
$(ROOT)/build/linux/install/install.o: $(INSTALL_ICON_H) $(LICENSE_H)
$(ROOT)/build/dos/install/install.o: $(INSTALL_ICON_H) $(LICENSE_H)
$(ROOT)/build/linux-install/install/install.o: $(INSTALL_ICON_H) $(LICENSE_H)
$(ROOT)/build/dos-install/install/install.o: $(INSTALL_ICON_H) $(LICENSE_H)

$(GLYPHS_H): $(GLYPH_PNGS) $(ROOT)/scripts/png2glyph.py $(ROOT)/scripts/png2icon.py
	mkdir -p $(dir $@)
	$(PYTHON) $(ROOT)/scripts/png2glyph.py --dir $(ROOT)/gfx/glyphs --out $@

$(ROOT)/build/linux/res/glyphs.o: $(GLYPHS_H)
$(ROOT)/build/dos/res/glyphs.o: $(GLYPHS_H)
$(ROOT)/build/linux-install/res/glyphs.o: $(GLYPHS_H)
$(ROOT)/build/dos-install/res/glyphs.o: $(GLYPHS_H)

$(LICENSE_H): $(ROOT)/LICENSE $(ROOT)/scripts/txt2c.py
	mkdir -p $(dir $@)
	$(PYTHON) $(ROOT)/scripts/txt2c.py --src $(ROOT)/LICENSE --out $@ \
		--name g_license_text

# The stamp is this build's local time, so refresh it whenever About
# is compiled. FORCE keeps the header out of date.
FORCE:

$(BUILD_INFO_H): FORCE
	mkdir -p $(dir $@)
	$(PYTHON) $(ROOT)/scripts/build_info.py --root $(ROOT) --out $@

$(ROOT)/build/linux/shell/about.o: $(LICENSE_H) $(BUILD_INFO_H)
$(ROOT)/build/dos/shell/about.o: $(LICENSE_H) $(BUILD_INFO_H)

C11FLAGS := $(filter-out -std=gnu11,$(CFLAGS)) -std=gnu11 -I$(ROOT)/third_party/stb

$(ROOT)/build/linux/apps/picture/picload.o: src/apps/picture/picload.c \
		$(ROOT)/third_party/stb/stb_image.h
	mkdir -p $(dir $@)
	$(CC) $(C11FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(ROOT)/build/dos/apps/picture/picload.o: src/apps/picture/picload.c \
		$(ROOT)/third_party/stb/stb_image.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(C11FLAGS) -MMD -MP -c $< -o $@

$(ROOT)/build/linux/apps/picture/pic_jpeg.o: src/apps/picture/pic_jpeg.c \
		$(ROOT)/third_party/stb/stb_image.h
	mkdir -p $(dir $@)
	$(CC) $(C11FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(ROOT)/build/dos/apps/picture/pic_jpeg.o: src/apps/picture/pic_jpeg.c \
		$(ROOT)/third_party/stb/stb_image.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(C11FLAGS) -MMD -MP -c $< -o $@

# pic_tiff.c includes tiffio.h. The generic rule has no libtiff include path.
$(ROOT)/build/linux/apps/picture/pic_tiff.o: src/apps/picture/pic_tiff.c \
		$(TIFF_DIR)/tiffio.h $(TIFF_COMPAT)/tiffconf.h
	mkdir -p $(dir $@)
	$(CC) $(filter-out -std=gnu11,$(CFLAGS)) -std=gnu11 -D__XWIN__ \
		-I$(TIFF_COMPAT) -I$(TIFF_DIR) -MMD -MP -c $< -o $@

$(ROOT)/build/dos/apps/picture/pic_tiff.o: src/apps/picture/pic_tiff.c \
		$(TIFF_DIR)/tiffio.h $(TIFF_COMPAT)/tiffconf.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(filter-out -std=gnu11,$(CFLAGS)) -std=gnu11 \
		-I$(TIFF_COMPAT) -I$(TIFF_DIR) -MMD -MP -c $< -o $@

$(TIFF_LINUX_OBJS): $(TIFF_COMPAT)/tif_config.h $(TIFF_COMPAT)/tiffconf.h \
		$(TIFF_COMPAT)/zlib.h
$(TIFF_DOS_OBJS): $(TIFF_COMPAT)/tif_config.h $(TIFF_COMPAT)/tiffconf.h \
		$(TIFF_COMPAT)/zlib.h

$(ROOT)/build/linux/libtiff/%.o: $(TIFF_DIR)/%.c
	mkdir -p $(dir $@)
	$(CC) $(TIFF_CFLAGS) -c $< -o $@

$(ROOT)/build/dos/libtiff/%.o: $(TIFF_DIR)/%.c
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(TIFF_CFLAGS) -c $< -o $@

$(TIFF_LINUX_A): $(TIFF_LINUX_OBJS)
	$(AR) rcs $@ $(TIFF_LINUX_OBJS)

$(TIFF_DOS_A): $(TIFF_DOS_OBJS)
	$(DJGPP_AR) rcs $@ $(TIFF_DOS_OBJS)
	$(DJGPP_RANLIB) $@

$(ROOT)/build/linux/libcpuid/%.o: $(CPUID_DIR)/%.c
	mkdir -p $(dir $@)
	$(CC) $(CPUID_CFLAGS) -MMD -MP -c $< -o $@

$(ROOT)/build/dos/libcpuid/%.o: $(CPUID_DIR)/%.c
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(CPUID_CFLAGS) -MMD -MP -c $< -o $@

$(CPUID_LINUX_A): $(CPUID_LINUX_OBJS)
	$(AR) rcs $@ $(CPUID_LINUX_OBJS)

$(CPUID_DOS_A): $(CPUID_DOS_OBJS)
	$(DJGPP_AR) rcs $@ $(CPUID_DOS_OBJS)
	$(DJGPP_RANLIB) $@

# cpuid_name.c is the only application file that includes libcpuid.h.
$(ROOT)/build/linux/platform/cpuid_name.o: src/platform/cpuid_name.c \
		$(CPUID_DIR)/libcpuid.h
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -D__XWIN__ -I$(CPUID_DIR) -MMD -MP -c $< -o $@

$(ROOT)/build/dos/platform/cpuid_name.o: src/platform/cpuid_name.c \
		$(CPUID_DIR)/libcpuid.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(CFLAGS) -I$(CPUID_DIR) -MMD -MP -c $< -o $@

$(ROOT)/build/linux/zip/zipio.o: src/zip/zipio.c src/zip/zipio.h \
		$(ROOT)/third_party/zip/zip.h
	mkdir -p $(dir $@)
	$(CC) $(ZIP_C11_FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(ROOT)/build/linux/zip/zip.o: $(ROOT)/third_party/zip/zip.c \
		$(ROOT)/third_party/zip/zip.h $(ROOT)/third_party/zip/miniz.h
	mkdir -p $(dir $@)
	$(CC) $(ZIP_C11_FLAGS) $(ZIP_VENDOR_FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(ROOT)/build/dos/zip/zipio.o: src/zip/zipio.c src/zip/zipio.h \
		$(ROOT)/third_party/zip/zip.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(ZIP_C11_FLAGS) -MMD -MP -c $< -o $@

$(ROOT)/build/dos/zip/zip.o: $(ROOT)/third_party/zip/zip.c \
		$(ROOT)/third_party/zip/zip.h $(ROOT)/third_party/zip/miniz.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(ZIP_C11_FLAGS) $(ZIP_VENDOR_FLAGS) -MMD -MP -c $< -o $@

$(ROOT)/build/linux/apps/sound/mp3dec.o: src/apps/sound/mp3dec.c \
		$(ROOT)/third_party/minimp3/minimp3.h
	mkdir -p $(dir $@)
	$(CC) $(MP3_FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(ROOT)/build/dos/apps/sound/mp3dec.o: src/apps/sound/mp3dec.c \
		$(ROOT)/third_party/minimp3/minimp3.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(MP3_FLAGS) -MMD -MP -c $< -o $@

$(ROOT)/build/linux/apps/sound/moddec.o: src/apps/sound/moddec.c \
		src/apps/sound/moddec.h $(ROOT)/third_party/micromod/ibxm.h
	mkdir -p $(dir $@)
	$(CC) $(MOD_FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(ROOT)/build/dos/apps/sound/moddec.o: src/apps/sound/moddec.c \
		src/apps/sound/moddec.h $(ROOT)/third_party/micromod/ibxm.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(MOD_FLAGS) -MMD -MP -c $< -o $@

$(IBXM_LINUX_OBJ): $(ROOT)/third_party/micromod/ibxm.c \
		$(ROOT)/third_party/micromod/ibxm.h $(IBXM_ALLOC_H)
	mkdir -p $(dir $@)
	$(CC) $(MOD_FLAGS) -D__XWIN__ -include $(IBXM_ALLOC_H) -MMD -MP -c $< -o $@

$(IBXM_DOS_OBJ): $(ROOT)/third_party/micromod/ibxm.c \
		$(ROOT)/third_party/micromod/ibxm.h $(IBXM_ALLOC_H)
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(MOD_FLAGS) -include $(IBXM_ALLOC_H) -MMD -MP -c $< -o $@

$(ROOT)/build/linux/apps/sound/opl3.o: src/apps/sound/opl3.c $(ROOT)/src/apps/sound/oplwrap.h \
		$(ROOT)/third_party/nuked-opl3/opl3.h
	mkdir -p $(dir $@)
	$(CC) $(OPL_FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(NUKED_OBJ): $(ROOT)/third_party/nuked-opl3/opl3.c \
		$(ROOT)/third_party/nuked-opl3/opl3.h
	mkdir -p $(dir $@)
	$(CC) $(OPL_FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(GM_LINUX_OBJ): $(ROOT)/third_party/gm/gm_bank.c $(ROOT)/third_party/gm/gm_bank.h
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(GM_DOS_OBJ): $(ROOT)/third_party/gm/gm_bank.c $(ROOT)/third_party/gm/gm_bank.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(GALLERY_FONTS_H): $(ROOT)/scripts/gallery_fonts.py $(GALLERY_FONT_FNTS)
	mkdir -p $(dir $@)
	$(PYTHON) $(ROOT)/scripts/gallery_fonts.py --out $@ $(GALLERY_FONT_FNTS)

$(PC8X14T_C): $(ROOT)/scripts/gallery_fonts.py $(PC8X14T_FNT)
	mkdir -p $(dir $@)
	$(PYTHON) $(ROOT)/scripts/gallery_fonts.py --symbol GrFont_PC8x14t \
		--out $@ $(PC8X14T_FNT)

$(PC8X14T_LINUX_O): $(PC8X14T_C)
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(PC8X14T_DOS_O): $(PC8X14T_C)
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(ROOT)/build/linux/uitest/gallery.o $(ROOT)/build/dos/uitest/gallery.o: $(GALLERY_FONTS_H)

$(ROOT)/build/linux/%.o: src/%.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(KBDHOOK_H): $(ROOT)/src/platform/kbdhook.S $(ROOT)/scripts/kbdhook_bytes.py
	mkdir -p $(dir $@)
	$(PYTHON) $(ROOT)/scripts/kbdhook_bytes.py \
		--assembler $(DJGPP_AS) --objcopy $(DJGPP_OBJCOPY) \
		--objdump $(DJGPP_OBJDUMP) \
		--src $(ROOT)/src/platform/kbdhook.S --out $@

$(ROOT)/build/dos/platform/kbd_dos.o: $(KBDHOOK_H)
$(ROOT)/build/dos-install/platform/kbd_dos.o: $(KBDHOOK_H)

$(ROOT)/build/dos/%.o: src/%.c
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(ROOT)/build/linux-install/%.o: src/%.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -D__XWIN__ -DFINDER_INSTALL -MMD -MP -c $< -o $@

$(ROOT)/build/dos-install/%.o: src/%.c
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(CFLAGS) -DFINDER_INSTALL -MMD -MP -c $< -o $@

-include $(LINUX_OBJS:.o=.d)
-include $(DOS_OBJS:.o=.d)
-include $(PC8X14T_LINUX_O:.o=.d)
-include $(PC8X14T_DOS_O:.o=.d)
-include $(UITEST_LINUX_OBJS:.o=.d)
-include $(UITEST_DOS_OBJS:.o=.d)
-include $(INSTALL_LINUX_OBJS:.o=.d)
-include $(INSTALL_DOS_OBJS:.o=.d)
-include $(ZIP_LINUX_OBJS:.o=.d)
-include $(ZIP_DOS_OBJS:.o=.d)
-include $(GM_LINUX_OBJ:.o=.d)
-include $(GM_DOS_OBJ:.o=.d)
-include $(NUKED_OBJ:.o=.d)
-include $(IBXM_LINUX_OBJ:.o=.d)
-include $(IBXM_DOS_OBJ:.o=.d)
-include $(CPUID_LINUX_OBJS:.o=.d)
-include $(CPUID_DOS_OBJS:.o=.d)

$(README_C): $(README_SRC)
	mkdir -p $(dir $@)
	cp $(README_SRC) $@
	rm -f $(OLD_WELCOME)

linux: $(MGRX_X11_LIB) bin $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(LICENSE_H) $(LINUX_OBJS) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) $(GM_LINUX_OBJ) $(NUKED_OBJ) $(IBXM_LINUX_OBJ) $(TIFF_LINUX_A) $(CPUID_LINUX_A) $(README_C) $(ROOT)/bin/install-linux
	rm -f $(OLD_WELCOME)
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/finder-linux $(LINUX_OBJS) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) \
		$(GM_LINUX_OBJ) $(NUKED_OBJ) $(IBXM_LINUX_OBJ) $(TIFF_LINUX_A) $(CPUID_LINUX_A) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lasound $(call ftp_libs,linux) -lpthread -lm

dos: $(MGRX_DJ_LIB) $(CWSDPMI) bin $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(LICENSE_H) $(DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(GM_DOS_OBJ) $(IBXM_DOS_OBJ) $(TIFF_DOS_A) $(CPUID_DOS_A) $(README_C) $(ROOT)/bin/INSTALL.EXE
	rm -f $(OLD_WELCOME)
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/bin/FINDUI.EXE $(DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) \
		$(GM_DOS_OBJ) $(IBXM_DOS_OBJ) $(TIFF_DOS_A) $(CPUID_DOS_A) \
		$(call ftp_libs,dos) $(FTP_WATT)/lib/libwatt.a -L$(MGRX)/lib/dj2 -lmgrx -lm
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=__crt0_glob_function \
		-o $(ROOT)/bin/FINDER.EXE $(ROOT)/src/launch/launch.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c

release: dos
	$(PYTHON) $(ROOT)/scripts/release.py --root $(ROOT)

$(ROOT)/bin/install-linux: $(MGRX_X11_LIB) bin $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(INSTALL_LINUX_OBJS)
	$(CC) $(CFLAGS) -D__XWIN__ -o $@ $(INSTALL_LINUX_OBJS) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lm

$(ROOT)/bin/INSTALL.EXE: $(MGRX_DJ_LIB) $(CWSDPMI) bin $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(INSTALL_DOS_OBJS)
	$(DJGPP_CC) $(CFLAGS) -o $@ $(INSTALL_DOS_OBJS) \
		-L$(MGRX)/lib/dj2 -lmgrx -lm

install: $(ROOT)/bin/install-linux

install-dos: $(ROOT)/bin/INSTALL.EXE

uitest: $(MGRX_X11_LIB) bin $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(LICENSE_H) $(GALLERY_FONTS_H) $(UITEST_LINUX_OBJS) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) $(CPUID_LINUX_A)
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/ui-gallery $(UITEST_LINUX_OBJS) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) \
		$(CPUID_LINUX_A) -L$(MGRX)/lib/unix -lmgrxX -lX11 -lm

uitest-dos: $(MGRX_DJ_LIB) $(CWSDPMI) bin $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(LICENSE_H) $(GALLERY_FONTS_H) $(UITEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A)
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/bin/UITEST.EXE $(UITEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) \
		$(CPUID_DOS_A) -L$(MGRX)/lib/dj2 -lmgrx -lm

# Gallery interaction checks; no graphics mode or event loop.
test-gallery: bin $(MGRX_X11_LIB) $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(LICENSE_H) $(GALLERY_FONTS_H) $(UITEST_LINUX_OBJS) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) $(CPUID_LINUX_A)
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=ui_cursor_update -o $(ROOT)/bin/gallery_test \
		$(ROOT)/tests/gallery_test.c \
		$(filter-out $(ROOT)/build/linux/uitest/gallery.o,$(UITEST_LINUX_OBJS)) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) \
		$(CPUID_LINUX_A) -L$(MGRX)/lib/unix -lmgrxX -lX11 -lm
	$(ROOT)/bin/gallery_test

run-uitest: uitest
	$(ROOT)/bin/ui-gallery $(ARGS)

run-linux: linux
	$(ROOT)/bin/finder-linux $(ARGS)

run-dosbox: dos
	$(ROOT)/scripts/run-dosbox.sh $(ARGS)

test-fs: bin $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -Wl,--wrap=plat_name_limits,--wrap=plat_host_path,--wrap=plat_block_realloc,--wrap=plat_block_alloc -o $(ROOT)/bin/fs_test $(FS_TEST_SRCS) $(ZIP_LINUX_OBJS)
	$(ROOT)/bin/fs_test

test-install: bin $(ZIP_LINUX_OBJS) $(MGRX_X11_LIB) $(INSTALL_ICON_H) $(LICENSE_H) $(INSTALL_LINUX_OBJS)
	$(CC) $(CFLAGS) -o $(ROOT)/bin/install_test $(INSTALL_TEST_SRCS) $(ZIP_LINUX_OBJS)
	$(ROOT)/bin/install_test
	$(CC) $(CFLAGS) -D__XWIN__ -DFINDER_INSTALL -o $(ROOT)/bin/install_wizard_test \
		$(ROOT)/tests/install_wizard_test.c \
		$(filter-out $(ROOT)/build/linux-install/install/install.o,$(INSTALL_LINUX_OBJS)) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lm
	$(ROOT)/bin/install_wizard_test

test-zip: bin $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -Wl,--wrap=plat_name_limits -o $(ROOT)/bin/zip_test \
		$(ROOT)/tests/zip_test.c \
		$(ROOT)/src/platform/plat_memory.c \
		$(ROOT)/src/fs/zipfs.c \
		$(ROOT)/src/fs/error.c \
		$(ROOT)/src/fs/path.c \
		$(ROOT)/src/fs/volume.c \
		$(ROOT)/src/fs/folder.c \
		$(ROOT)/src/fs/cdaudio.c \
		$(ROOT)/src/fs/ops.c \
		$(ROOT)/src/fs/trash.c \
		$(ROOT)/src/platform/plat_common.c \
		$(ROOT)/src/platform/perf.c \
		$(ROOT)/src/platform/plat_linux.c \
		$(ZIP_LINUX_OBJS) -lm
	$(ROOT)/bin/zip_test

test-app: bin $(ZIP_LINUX_OBJS) $(ICONS_H)
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=plat_eject,--wrap=plat_name_limits -o $(ROOT)/bin/app_commands_test \
		$(ROOT)/tests/app_commands_test.c $(ROOT)/src/shell/selection.c $(ROOT)/src/shell/desktop_model.c \
		$(ROOT)/src/shell/file_commands.c $(ROOT)/src/shell/archive_commands.c $(ROOT)/src/shell/file_clipboard.c \
		$(ROOT)/src/shell/dragdrop.c $(ROOT)/src/shell/connection_files.c $(ROOT)/src/net/profile.c $(ROOT)/src/ui/ui_draw.c \
		$(ROOT)/src/fileui/icons.c $(ROOT)/src/res/icons.c $(ROOT)/src/shell/menu_state.c \
		$(ROOT)/src/shell/operation_ui.c $(ROOT)/src/shell/folder_state.c \
		$(filter-out tests/fs_test.c,$(FS_TEST_SRCS)) $(ZIP_LINUX_OBJS) -lm
	$(ROOT)/bin/app_commands_test
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/connection_eject_test \
		$(ROOT)/tests/connection_eject_test.c $(ROOT)/src/shell/desktop_model.c \
		$(ROOT)/src/ui/ui_controls.c $(ROOT)/src/ui/ui_draw.c $(ROOT)/src/ui/ui_window.c \
		$(ROOT)/src/ui/ui_scroll.c $(ROOT)/src/ui/ui_wheel.c
	$(ROOT)/bin/connection_eject_test

test-folder-state: bin $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -Wl,--wrap=plat_block_alloc -o $(ROOT)/bin/folder_state_test \
		$(ROOT)/tests/folder_state_test.c $(ROOT)/src/shell/folder_state.c \
		$(ROOT)/src/shell/folder_prefs.c $(ROOT)/src/net/profile.c \
		$(filter-out tests/fs_test.c,$(FS_TEST_SRCS)) $(ZIP_LINUX_OBJS) -lm
	$(ROOT)/bin/folder_state_test

test-folder-place: bin
	$(CC) $(CFLAGS) -o $(ROOT)/bin/folder_place_test \
		$(ROOT)/tests/folder_place_test.c $(ROOT)/src/shell/folder_place.c
	$(ROOT)/bin/folder_place_test

test-editor: bin $(MGRX_X11_LIB) $(PC8X14T_LINUX_O)
	$(CC) $(filter-out -I$(MGRX)/include,$(CFLAGS)) -o $(ROOT)/bin/editor_wrap_test \
		$(ROOT)/tests/editor_wrap_test.c $(ROOT)/src/apps/editor/buffer.c
	$(ROOT)/bin/editor_wrap_test
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/editor_font_test \
		$(ROOT)/tests/editor_font_test.c $(PC8X14T_LINUX_O) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lm
	$(ROOT)/bin/editor_font_test

test-editor-view: bin $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/editor_view_test \
		$(ROOT)/tests/editor_view_test.c $(ROOT)/src/apps/editor/view.c $(ROOT)/src/apps/editor/buffer.c
	$(ROOT)/bin/editor_view_test
	$(CC) $(CFLAGS) -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/editor_damage_test \
		$(ROOT)/tests/editor_damage_test.c $(ROOT)/src/apps/editor/view.c \
		$(ROOT)/src/apps/editor/buffer.c $(ROOT)/src/ui/damage.c \
		$(ROOT)/src/ui/ui_window.c $(ROOT)/src/ui/ui_scroll.c
	$(ROOT)/bin/editor_damage_test
	$(CC) $(CFLAGS) -D__XWIN__ -Wl,--wrap=fread,--wrap=ferror -o $(ROOT)/bin/editor_fileio_test \
		$(ROOT)/tests/editor_fileio_test.c $(ROOT)/src/apps/editor/fileio.c $(ROOT)/src/apps/editor/buffer.c \
		$(filter-out tests/fs_test.c,$(FS_TEST_SRCS)) $(ZIP_LINUX_OBJS) -lm
	$(ROOT)/bin/editor_fileio_test

test-run: bin
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/run_test $(ROOT)/tests/run_test.c
	$(ROOT)/bin/run_test

test-run-dos: $(CWSDPMI) bin
	mkdir -p $(ROOT)/build/dos-launch-test
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=__crt0_glob_function,--wrap=getch,--wrap=kbhit \
		-o $(ROOT)/bin/LAUNTEST.EXE \
		$(ROOT)/src/launch/launch.c $(ROOT)/tests/launch_keys.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/build/dos-launch-test/FINDUI.EXE $(ROOT)/tests/launch_worker.c
	$(ROOT)/scripts/run-platform-test.sh LAUNTEST.EXE LAUNCH.OUT --log $(ROOT)/build/dos-launch-test/FINDUI.EXE

test-session: bin
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/session_test \
		$(ROOT)/tests/session_test.c $(ROOT)/src/fs/path.c $(ROOT)/src/ui/ui_window.c $(ROOT)/src/shell/window.c
	$(ROOT)/bin/session_test
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/session_quit_test \
		$(ROOT)/tests/session_quit_test.c $(ROOT)/src/apps/editor/editor.c $(ROOT)/src/apps/editor/buffer.c
	$(ROOT)/bin/session_quit_test

test-settings: bin $(ICONS_H)
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/settings_test \
		$(ROOT)/tests/settings_test.c $(ROOT)/src/shell/prefs.c \
		$(ROOT)/src/shell/first_use.c \
		$(ROOT)/src/saver/saver.c \
		$(ROOT)/src/shell/session.c $(ROOT)/src/fs/path.c \
		$(ROOT)/src/platform/ftp_net.c $(ROOT)/src/res/icons.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_input.c \
		$(ROOT)/src/ui/ui_keyboard.c $(ROOT)/src/ui/ui_field.c \
		$(ROOT)/src/ui/ui_window.c $(ROOT)/src/ui/ui_scroll.c \
		$(ROOT)/src/ui/ui_wheel.c $(ROOT)/src/ui/datetime.c \
		$(ROOT)/src/fileui/fields.c \
		$(ROOT)/src/ui/ui_controls.c
	$(ROOT)/bin/settings_test

test-mixer: bin
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/mixer_test \
		$(ROOT)/tests/mixer_test.c $(ROOT)/src/apps/sound/volume.c
	$(ROOT)/bin/mixer_test
	$(CC) $(CFLAGS) -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/mixer_linux_test \
		$(ROOT)/tests/mixer_linux_test.c $(ROOT)/src/platform/plat_audio_linux.c \
		$(ROOT)/src/apps/sound/volume.c
	$(ROOT)/bin/mixer_linux_test

test-calc: bin
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/calc_test $(ROOT)/tests/calc_test.c \
		$(ROOT)/src/ui/ui_controls.c $(ROOT)/src/ui/ui_draw.c \
		$(ROOT)/src/ui/damage.c
	$(ROOT)/bin/calc_test

test-menu: bin
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/menu_blink_test \
		$(ROOT)/tests/menu_blink_test.c $(ROOT)/src/ui/ui_menu.c $(ROOT)/src/ui/datetime.c
	$(ROOT)/bin/menu_blink_test

# Link the toolkit without Finder, editor, or gallery application stubs.
UI_HANDLERS_TEST_OBJS := $(filter-out $(ROOT)/build/linux/shell/% $(ROOT)/build/linux/uitest/% $(ROOT)/build/linux/ui/ui_core.o $(ROOT)/build/linux/platform/cpuid_name.o,$(UITEST_LINUX_OBJS))
UI_TOOLKIT_TEST_OBJS := $(filter-out $(ROOT)/build/linux/fileui/% $(ROOT)/build/linux/fs/%,$(UI_HANDLERS_TEST_OBJS))
test-ui-handlers: bin $(MGRX_X11_LIB) $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(UI_HANDLERS_TEST_OBJS) $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/ui_handlers_test \
		$(ROOT)/tests/ui_handlers_test.c $(UI_TOOLKIT_TEST_OBJS) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lm
	$(ROOT)/bin/ui_handlers_test
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/ui_occlusion_test \
		$(ROOT)/tests/ui_occlusion_test.c $(UI_TOOLKIT_TEST_OBJS) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lm
	$(ROOT)/bin/ui_occlusion_test
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/picker_seed_test \
		$(ROOT)/tests/picker_seed_test.c $(ROOT)/src/fs/path.c
	$(ROOT)/bin/picker_seed_test
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/ui_dialog_test $(ROOT)/tests/ui_dialog_test.c $(ROOT)/src/ui/ui_controls.c
	$(ROOT)/bin/ui_dialog_test

test-kbd: $(KBDHOOK_H) bin
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/bin/KBDTEST.EXE \
		$(ROOT)/tests/kbd_dos.c $(ROOT)/src/platform/kbd_dos.c
	$(ROOT)/scripts/run-kbd-test.sh

test-audio: bin $(IBXM_LINUX_OBJ)
	$(CC) -std=gnu11 -Wall -Wextra -Wshadow -Wmissing-prototypes \
		-Wstrict-prototypes -Werror=implicit-function-declaration \
		-fno-common -O2 -I$(ROOT)/src -I$(ROOT)/third_party/minimp3 \
		-I$(ROOT)/third_party/micromod \
		-I$(ROOT)/third_party/gm \
		-DTONE_MP3=\"$(ROOT)/tests/audio/tone.mp3\" \
		-DTONE_MOD=\"$(ROOT)/tests/audio/tone.mod\" \
		-DTONE_S3M=\"$(ROOT)/tests/audio/tone.s3m\" \
		-DTONE_XM=\"$(ROOT)/tests/audio/tone.xm\" \
		-o $(ROOT)/bin/audio_test \
		$(ROOT)/tests/audio_test.c $(ROOT)/src/apps/sound/volume.c \
		$(ROOT)/src/platform/plat_mixer_sb16.c \
		$(ROOT)/src/apps/sound/wav.c \
		$(ROOT)/src/apps/sound/midi.c $(ROOT)/src/apps/sound/mp3dec.c $(ROOT)/src/apps/sound/mp3tags.c \
		$(ROOT)/src/apps/sound/moddec.c \
		$(ROOT)/src/platform/plat_memory.c $(IBXM_LINUX_OBJ) \
		$(ROOT)/third_party/gm/gm_bank.c -lm
	$(ROOT)/bin/audio_test

test-audio-dos: $(CWSDPMI) bin $(IBXM_DOS_OBJ) $(ROOT)/build/dos/apps/sound/moddec.o
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections -Wl,--gc-sections \
		-o $(ROOT)/bin/AUDTEST.EXE $(ROOT)/tests/audio_dos_test.c \
		$(ROOT)/src/platform/plat_audio_dos.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c \
		$(ROOT)/src/platform/plat_memory.c $(IBXM_DOS_OBJ) $(ROOT)/build/dos/apps/sound/moddec.o
	$(ROOT)/scripts/run-platform-test.sh AUDTEST.EXE AUDIO.OUT

test-picture: bin $(TIFF_LINUX_A)
	$(CC) -std=gnu11 -Wall -Wextra -Wshadow -Wmissing-prototypes \
		-Wstrict-prototypes -Werror=implicit-function-declaration \
		-fno-common -O2 -I$(ROOT)/src \
		-o $(ROOT)/bin/picture_prog_test \
		$(ROOT)/tests/picture_prog_test.c $(ROOT)/src/apps/picture/picprog.c
	$(ROOT)/bin/picture_prog_test
	$(CC) -std=gnu11 -Wall -Wextra -Wshadow -Wmissing-prototypes \
		-Wstrict-prototypes -Werror=implicit-function-declaration \
		-fno-common -O2 -I$(ROOT)/src -I$(ROOT)/third_party/stb \
		-I$(TIFF_COMPAT) -I$(TIFF_DIR) \
		-DPCD_EXAMPLE=\"$(ROOT)/docs/references/formats/example.pcd\" \
		-o $(ROOT)/bin/picture_test \
		$(ROOT)/tests/picture_test.c $(ROOT)/src/apps/picture/picload.c \
		$(ROOT)/src/apps/picture/picprog.c \
		$(ROOT)/src/platform/plat_memory.c \
		$(ROOT)/src/apps/picture/picmeta.c \
		$(addprefix $(ROOT)/,$(PIC_CODEC_SRCS)) \
		$(TIFF_LINUX_A) -lm
	$(ROOT)/bin/picture_test

ZIP_LFN_DOS_OBJS := $(addprefix $(ROOT)/build/dos/, \
    fs/error.o fs/path.o fs/volume.o fs/folder.o fs/cdaudio.o fs/ops.o fs/zipfs.o fs/search.o \
    platform/plat_common.o platform/perf.o platform/plat_dos.o platform/plat_memory.o platform/kbd_dos.o) $(ZIP_DOS_OBJS)

test-zip-lfn: bin $(ZIP_LFN_DOS_OBJS)
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/bin/ziplfn.exe \
		$(ROOT)/tests/zip_lfn_dos_test.c $(ZIP_LFN_DOS_OBJS) -lm
	$(ROOT)/scripts/run-zip-lfn-test.sh

test-picture-info: bin
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/picture_info_test \
		$(ROOT)/tests/picture_info_test.c $(ROOT)/src/apps/picture/picmeta.c $(ROOT)/src/platform/perf.c
	$(ROOT)/bin/picture_info_test

test-sound-info: bin
	$(CC) -std=gnu11 -Wall -Wextra -Wshadow -Wmissing-prototypes \
		-Wstrict-prototypes -Werror=implicit-function-declaration \
		-fno-common -O2 -I$(ROOT)/src \
		-DSOUND_AUDIO_DIR=\"$(ROOT)/tests/audio\" \
		-o $(ROOT)/bin/sound_info_test \
		$(ROOT)/tests/sound_info_test.c \
		$(ROOT)/src/apps/sound/mp3tags.c \
		$(ROOT)/src/apps/sound/sndmeta.c \
		$(ROOT)/src/apps/sound/sndinfo.c
	$(ROOT)/bin/sound_info_test

test-damage: bin
	$(CC) $(CFLAGS) -o $(ROOT)/bin/damage_test \
		$(ROOT)/tests/damage_test.c $(ROOT)/src/ui/damage.c
	$(ROOT)/bin/damage_test

test-progress: bin
	$(CC) $(CFLAGS) -o $(ROOT)/bin/progress_fill_test \
		$(ROOT)/tests/progress_fill_test.c
	$(ROOT)/bin/progress_fill_test
	$(CC) $(CFLAGS) -D__XWIN__ -ffunction-sections -fdata-sections -Wl,--gc-sections \
		-o $(ROOT)/bin/ui_progress_test tests/ui_progress_test.c
	$(ROOT)/bin/ui_progress_test

test-platform: bin
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/platform_backend_test \
		$(ROOT)/tests/platform_backend_test.c $(ROOT)/src/platform/plat_memory.c \
		$(ROOT)/src/platform/plat_input.c
	$(ROOT)/bin/platform_backend_test
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/keyboard_backend_test \
		$(ROOT)/tests/keyboard_backend_test.c $(ROOT)/src/ui/ui_keyboard.c
	$(ROOT)/bin/keyboard_backend_test

# Intercept only BIOS/mouse calls; allocator uses real guest DPMI services.
test-platform-dos: bin
	mkdir -p $(ROOT)/build/platform-test-objects
	$(DJGPP_CC) $(CFLAGS) -D__dpmi_int=backend_test_interrupt -c \
		$(ROOT)/src/platform/plat_input.c -o $(ROOT)/build/platform-test-objects/input.o
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/bin/PLATTEST.EXE \
		$(ROOT)/tests/platform_backend_test.c $(ROOT)/src/platform/plat_memory.c \
		$(ROOT)/build/platform-test-objects/input.o
	$(ROOT)/scripts/run-platform-test.sh
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=__dpmi_get_memory_information,--wrap=__dpmi_get_capabilities \
		-Wl,--wrap=__dpmi_get_free_memory_information,--wrap=__dpmi_allocate_memory \
		-o $(ROOT)/bin/MEMTEST.EXE $(ROOT)/tests/memory_dos_test.c \
		$(ROOT)/src/platform/plat_memory.c $(ROOT)/src/platform/plat_dos.c \
		$(ROOT)/src/platform/plat_common.c
	$(ROOT)/scripts/run-platform-test.sh MEMTEST.EXE MEMORY.OUT

test-volume-dos: bin
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=plat_list_drives,--wrap=plat_drive_kind \
		-Wl,--wrap=_is_cdrom_drive,--wrap=_dos_getdiskfree,--wrap=findfirst,--wrap=__dpmi_int \
		-o $(ROOT)/bin/VOLTEST.EXE $(ROOT)/tests/volume_dos_test.c \
		$(ROOT)/src/fs/volume.c $(ROOT)/src/fs/error.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c
	$(ROOT)/scripts/run-platform-test.sh VOLTEST.EXE VOLUME.OUT
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=biosequip,--wrap=_is_cdrom_drive \
		-Wl,--wrap=getmntent,--wrap=__dpmi_int \
		-o $(ROOT)/bin/DRIVTEST.EXE $(ROOT)/tests/drive_dos_test.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c
	$(ROOT)/scripts/run-platform-test.sh DRIVTEST.EXE DRIVE.OUT

test-cd-dos: bin
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=_is_cdrom_drive,--wrap=__dpmi_int \
		-o $(ROOT)/bin/CDTEST.EXE $(ROOT)/tests/cd_dos_test.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c
	$(ROOT)/scripts/run-platform-test.sh CDTEST.EXE CD.OUT

test-rescan-dos: bin
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections \
		-o $(ROOT)/bin/RESCAN.EXE $(ROOT)/tests/rescan_dos_test.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c
	$(ROOT)/scripts/run-rescan-test.sh

test-plat: bin $(CPUID_LINUX_A)
	$(CC) $(CFLAGS) -I$(CPUID_DIR) \
		-DCPU_FIXTURE='"$(ROOT)/tests/fixtures/pentium-ii-dixon.cpuid"' \
		-DCPU_BRAND_FIXTURE='"$(ROOT)/tests/fixtures/pentium-ii-brand.cpuid"' \
		-o $(ROOT)/bin/plat_info_test \
		$(ROOT)/tests/plat_info_test.c \
		$(ROOT)/src/platform/cpuid_name.c \
		$(ROOT)/src/platform/plat_common.c \
		$(ROOT)/src/platform/perf.c \
		$(ROOT)/src/platform/memmeter.c \
		$(ROOT)/src/shell/switches.c \
		$(ROOT)/src/platform/plat_linux.c \
		$(CPUID_LINUX_A)
	$(ROOT)/bin/plat_info_test

clean:
	rm -f $(ROOT)/build/finder-*.zip $(ROOT)/build/FINDER.ZIP
	rm -f $(ROOT)/bin/MEMTEST.EXE $(ROOT)/bin/VOLTEST.EXE $(ROOT)/bin/DRIVTEST.EXE $(ROOT)/bin/CDTEST.EXE $(ROOT)/bin/AUDTEST.EXE $(ROOT)/bin/RESCAN.EXE $(ROOT)/bin/RESCANTEST.EXE
	rm -f $(ROOT)/bin/finder-linux \
		$(ROOT)/bin/editor_wrap_test $(ROOT)/bin/editor_font_test $(ROOT)/bin/editor_view_test $(ROOT)/bin/editor_damage_test $(ROOT)/bin/picture_test $(ROOT)/bin/audio_test $(ROOT)/bin/fs_test \
		$(ROOT)/bin/install_test $(ROOT)/bin/install_wizard_test $(ROOT)/bin/install-linux \
		$(ROOT)/bin/ziplfn.exe $(ROOT)/bin/picture_info_test $(ROOT)/bin/sound_info_test $(ROOT)/bin/zip_test $(ROOT)/bin/plat_info_test $(ROOT)/bin/settings_test $(ROOT)/bin/calc_test $(ROOT)/bin/mixer_test $(ROOT)/bin/mixer_linux_test \
		$(ROOT)/bin/progress_fill_test $(ROOT)/bin/ui_progress_test $(ROOT)/bin/damage_test $(ROOT)/bin/ui_handlers_test $(ROOT)/bin/ui_occlusion_test $(ROOT)/bin/ui_controls_test $(ROOT)/bin/fileui_progress_test $(ROOT)/bin/folder_state_test $(ROOT)/bin/picker_seed_test $(ROOT)/bin/app_commands_test $(ROOT)/bin/platform_backend_test $(ROOT)/bin/PLATTEST.EXE $(ROOT)/bin/keyboard_backend_test
	rm -f $(ROOT)/bin/connection_eject_test $(ROOT)/bin/FTPTEST.EXE $(ROOT)/bin/session_test $(ROOT)/bin/session_quit_test $(ROOT)/bin/run_test $(ROOT)/bin/LAUNTEST.EXE
	rm -f $(ROOT)/bin/ui-gallery $(ROOT)/bin/UITEST.EXE $(ROOT)/bin/gallery_test
	rm -f $(ROOT)/bin/FINDER.EXE $(ROOT)/bin/FINDUI.EXE $(ROOT)/bin/INSTALL.EXE
	rm -rf $(ROOT)/build/linux $(ROOT)/build/dos \
		$(ROOT)/build/linux-install $(ROOT)/build/dos-install \
		$(ROOT)/build/gen $(ROOT)/build/ftp-sources $(ROOT)/build/ftp-linux $(ROOT)/build/ftp-dos $(ROOT)/build/dosbox-run $(ROOT)/build/platform-test-objects $(ROOT)/build/dos-launch-test

distclean: clean
	rm -rf $(ROOT)/third_party/mgrx-1.5.1 $(ROOT)/third_party/mbedtls \
		$(ROOT)/third_party/curl-8.23.0 $(ROOT)/third_party/watt32 $(ROOT)/tools/djgpp
	rm -f $(ROOT)/bin/CWSDPMI.EXE

HELP_NAMES := desktop folder editor picture sound cd search calc settings about license info open save pickdir help mixer firstuse trash redraw perf mem connections install
HELP_HEADERS := $(addprefix $(ROOT)/build/gen/help_,$(addsuffix .h,$(HELP_NAMES)))
$(ROOT)/build/gen/help_%.h: $(ROOT)/assets/help/%.md $(ROOT)/scripts/txt2c.py
	$(PYTHON) $(ROOT)/scripts/txt2c.py --src $< --out $@ --name g_help_$*

$(ROOT)/build/linux/apps/help/topics.o $(ROOT)/build/dos/apps/help/topics.o: $(HELP_HEADERS)
$(ROOT)/build/linux-install/apps/help/topics.o $(ROOT)/build/dos-install/apps/help/topics.o: $(ROOT)/build/gen/help_install.h

.PHONY: test-help
test-help: bin $(HELP_HEADERS)
	$(CC) $(CFLAGS) -DHELP_ASSET_DIR='"$(ROOT)/assets/help"' \
		-o $(ROOT)/bin/help_test tests/help_test.c src/apps/help/markdown.c src/apps/help/topics.c
	$(ROOT)/bin/help_test
	$(CC) $(CFLAGS) -DFINDER_INSTALL -o $(ROOT)/bin/help_install_test \
		tests/help_install_test.c src/apps/help/markdown.c src/apps/help/topics.c
	$(ROOT)/bin/help_install_test

.PHONY: test-help-ui
test-help-ui: $(ROOT)/build/linux/shell/window.o bin $(HELP_HEADERS) $(MGRX_X11_LIB) $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(UI_HANDLERS_TEST_OBJS) $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -D__XWIN__ -Wl,--wrap=GrSleep -o $(ROOT)/bin/help_window_test \
		tests/help_window_test.c src/apps/help/markdown.c src/apps/help/topics.c $(ROOT)/build/linux/shell/window.o \
		$(UI_HANDLERS_TEST_OBJS) $(ZIP_LINUX_OBJS) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lm
	$(ROOT)/bin/help_window_test

.PHONY: test-ui-controls
test-ui-controls: bin
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/ui_controls_test tests/ui_controls_test.c
	$(ROOT)/bin/ui_controls_test

.PHONY: test-fileui
test-fileui: bin
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections -Wl,--gc-sections \
		-o $(ROOT)/bin/fileui_progress_test tests/fileui_progress_test.c \
		src/fileui/progress.c src/fs/path.c
	$(ROOT)/bin/fileui_progress_test

.PHONY: test-ftp-dos
test-ftp-dos: bin $(KBDHOOK_H) $(ROOT)/build/ftp-dos/ready
	$(DJGPP_CC) $(CFLAGS) $(FTP_CURL_INC) -isystem $(FTP_WATT)/inc -isystem $(FTP_WATT) \
		-ffunction-sections -fdata-sections -Wl,--gc-sections \
		-o $(ROOT)/bin/FTPTEST.EXE tests/ftp_backend_test.c \
		src/net/profile.c src/net/ftp.c src/platform/ftp_net.c \
		src/fs/folder.c src/fs/path.c src/fs/error.c src/platform/plat_dos.c \
		src/platform/plat_common.c src/platform/plat_memory.c src/platform/kbd_dos.c \
		$(call ftp_libs,dos) $(FTP_WATT)/lib/libwatt.a
	sh $(ROOT)/scripts/run-ftp-test.sh
