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
DJGPP_STUBEDIT := $(ROOT)/tools/djgpp/i586-pc-msdosdjgpp/bin/stubedit
DJGPP_NM := $(ROOT)/tools/djgpp/bin/i586-pc-msdosdjgpp-nm
DJDIR := $(ROOT)/tools/djgpp/i586-pc-msdosdjgpp
DXE3GEN := $(DJDIR)/bin/dxe3gen
DOS_LAUNCHER_MINSTACK := 64k
CALC_DIR := $(ROOT)/bin/APPS/CALC.APP
CALC_BUNDLE := $(CALC_DIR)/MAIN.APP $(CALC_DIR)/MANIFEST.INI
MIXER_DIR := $(ROOT)/bin/APPS/MIXER.APP
MIXER_BUNDLE := $(MIXER_DIR)/MAIN.APP $(MIXER_DIR)/MANIFEST.INI
PICTURE_DIR := $(ROOT)/bin/APPS/PICTURE.APP
PICTURE_BUNDLE := $(PICTURE_DIR)/MAIN.APP $(PICTURE_DIR)/MANIFEST.INI
EDITOR_DIR := $(ROOT)/bin/APPS/EDITOR.APP
EDITOR_BUNDLE := $(EDITOR_DIR)/MAIN.APP $(EDITOR_DIR)/MANIFEST.INI
VIEWER_DIR := $(ROOT)/bin/APPS/VIEWER.APP
VIEWER_BUNDLE := $(VIEWER_DIR)/MAIN.APP $(VIEWER_DIR)/MANIFEST.INI
SOUND_DIR := $(ROOT)/bin/APPS/SOUND.APP
VIDEO_DIR := $(ROOT)/bin/APPS/VIDEO.APP
SOUND_BUNDLE := $(SOUND_DIR)/MAIN.APP $(SOUND_DIR)/MANIFEST.INI
VIDEO_BUNDLE := $(VIDEO_DIR)/MAIN.APP $(VIDEO_DIR)/MANIFEST.INI
CD_DIR := $(ROOT)/bin/APPS/CDPLAYER.APP
CD_BUNDLE := $(CD_DIR)/MAIN.APP $(CD_DIR)/MANIFEST.INI
KYU_DIR := $(ROOT)/bin/APPS/KYUSHIKI.APP
KYU_BUNDLE := $(KYU_DIR)/MAIN.APP $(KYU_DIR)/MANIFEST.INI
HELLO_EXAMPLE := $(ROOT)/sdk/examples/hello
HELLO_APP := $(ROOT)/build/dos/dev-apps/HELLO.APP
SND_DIR := $(ROOT)/bin/MODULES/SND
NET_DIR := $(ROOT)/bin/MODULES
PIC_DIR := $(NET_DIR)/PIC
CWSDPMI      := $(ROOT)/bin/CWSDPMI.EXE
HELP_ZIP     := $(ROOT)/bin/HELP.ZIP
KBDHOOK_H    := $(ROOT)/build/gen/kbdhook_bytes.h

CC       ?= gcc
CFLAGS   := -std=gnu11 -Wall -Wextra -Wshadow -Wmissing-prototypes \
            -Wstrict-prototypes -Werror=implicit-function-declaration \
            -fno-common -O2 -I$(MGRX)/include -I$(ROOT)/src \
            -I$(ROOT)/build/gen -I$(ROOT)/third_party/gm -I$(ROOT)/sdk
# FINDUI.EXE is built for size. -Os replaces -O2. -ffunction-sections
# lets the FINDUI link drop unused functions. -fdata-sections is left
# off: the DJGPP linker script puts .bss.* into the loadable .data
# section, so zeroed arrays would join the loaded image. Linux, the
# installer, and DOS tests that compile their own sources stay at -O2.
DOS_SIZE_FLAGS := -Os -ffunction-sections
dos_cflags = $(filter-out -O2,$(1)) $(DOS_SIZE_FLAGS)
DOS_SIZE_STAMP := $(ROOT)/build/dos/.size-flags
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
	$(ROOT)/gfx/icons/apps.png \
	$(ROOT)/gfx/icons/program.png \
	$(ROOT)/gfx/icons/app.png \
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
	$(ROOT)/gfx/icons/power.png \
	$(ROOT)/gfx/icons/search.png \
	$(ROOT)/gfx/icons/settings_general.png \
	$(ROOT)/gfx/icons/settings_applications.png \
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

# Linux links the codecs. DOS builds them as picture DXEs.
PIC_CODEC_SRCS := \
	src/apps/picture/pic_stb.c \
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

$(ROOT)/build/ftp-dos/ready: $(ROOT)/build/ftp-sources/ready $(FTP_DEP_FILES) $(ROOT)/scripts/fetch-nasm.sh | $(CWSDPMI)
	sh $(ROOT)/scripts/build-ftp.sh dos

$(ROOT)/build/linux/net/ftp.o: CFLAGS += $(FTP_CURL_INC)
$(ROOT)/build/linux/net/ftp.o: $(ROOT)/build/ftp-linux/ready
KYU_CURL_OBJS := $(addprefix $(ROOT)/build/linux/apps/kyushiki/,wrp_http.o prp_download.o prp_transport.o kyushiki.o)
$(KYU_CURL_OBJS): CFLAGS += $(FTP_CURL_INC)
$(KYU_CURL_OBJS): $(ROOT)/build/ftp-linux/ready
$(ROOT)/build/dos/net/ftp.o: CFLAGS += $(FTP_CURL_INC) -isystem $(FTP_WATT)/inc
$(ROOT)/build/dos/net/ftp.o: $(ROOT)/build/ftp-dos/ready
$(ROOT)/build/dos/platform/network_dxe.o: CFLAGS += -isystem $(FTP_WATT)/inc -isystem $(FTP_WATT)
$(ROOT)/build/dos/platform/network_dxe.o: $(ROOT)/build/ftp-dos/ready
$(ROOT)/build/dos/platform/curl_dxe.o: CFLAGS += $(FTP_CURL_INC) -isystem $(FTP_WATT)/inc
$(ROOT)/build/dos/platform/curl_dxe.o: $(ROOT)/build/ftp-dos/ready
$(ROOT)/build/dos/host/app_module.o: CFLAGS += $(FTP_CURL_INC) -isystem $(FTP_WATT)/inc
$(ROOT)/build/dos/host/app_module.o: $(ROOT)/build/ftp-dos/ready

CALC_SRCS := src/apps/calc/calc.c src/apps/calc/menu.c

EDITOR_APP_SRCS := $(addprefix src/apps/editor/,editor.c buffer.c commands.c fileio.c find.c state.c view.c)

SETTINGS_SRCS := $(addprefix src/apps/settings/,settings.c general.c applications.c screen.c mouse.c keyboard.c datetime.c network.c)

PRP_SRCS := $(addprefix src/apps/kyushiki/,prp_proto.c prp_session.c prp_transport.c)
KYU_CORE_SRCS := $(addprefix src/apps/kyushiki/,kyu_common.c bookmarks.c prp_swap.c wrp_proto.c \
                 wrp_session.c prp_download.c wrp_download.c wrp_picfmt.c wrp_http.c)
KYU_SRCS := src/apps/kyushiki/kyushiki.c src/apps/kyushiki/menu.c src/apps/kyushiki/bookmark_ui.c \
            src/apps/kyushiki/kyu_profiles.c src/apps/kyushiki/kyu_debug.c $(KYU_CORE_SRCS) $(PRP_SRCS)

APP_SRCS := \
	src/fs/ini.c \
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
	src/saver/dvd.c \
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
	src/host/document.c \
	src/host/assoc.c \
	src/host/openwith.c \
	src/host/app_catalog.c \
	src/host/app_storage.c \
	src/host/activity.c \
	src/host/app_module.c \
	src/shell/desktop.c \
	src/shell/folder_view.c \
	src/shell/folder_prefs.c \
	src/shell/folder_place.c \
	src/shell/folder_state.c \
	src/shell/folder_comments.c \
	src/shell/about.c \
	src/shell/info.c \
	src/shell/prefs.c \
	$(SETTINGS_SRCS) \
	src/shell/session.c \
	src/apps/search/search.c \
	src/shell/boot.c \
	$(EDITOR_APP_SRCS) \
	src/apps/viewer/viewer.c src/apps/viewer/menu.c src/host/viewer_bridge.c \
	$(KYU_SRCS) \
	src/apps/editor/menu.c \
	src/apps/editor/wrapset.c \
	src/apps/picture/picture.c \
	src/apps/picture/info.c \
	src/apps/picture/menu.c \
	src/apps/picture/picprog.c \
	src/apps/picture/picload.c \
	src/apps/picture/picdxe.c \
	src/apps/video/video.c \
	src/apps/video/menu.c \
	src/apps/video/stats.c \
	src/host/video_loader.c \
	src/apps/sound/sound.c \
	src/apps/sound/menu.c \
	src/apps/sound/soundset.c \
	src/apps/sound/audioset.c \
	src/apps/mixer/mixer_host.c \
	src/apps/sound/volume.c \
	src/apps/sound/formats.c \
	src/apps/sound/pcmclip.c \
	src/apps/sound/fmt_wav.c \
	src/apps/sound/fmt_mp3.c \
	src/apps/sound/fmt_mod.c \
	src/apps/sound/fmt_midi.c \
	src/apps/sound/snddxe.c \
	src/apps/sound/sndmeta.c \
	src/apps/sound/sndinfo.c \
	src/apps/sound/mp3tags.c \
	src/apps/cd/cdplay.c \
	src/apps/cd/menu.c \
	src/platform/plat_memory.c \
	src/apps/picture/picmeta.c \
	src/platform/plat_input.c \
	src/platform/plat_clip.c \
	src/ui/ui_core.c \
	src/ui/damage.c \
	src/ui/ui_draw.c \
	src/ui/ui_color.c \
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
	src/fs/description.c \
	src/fs/ops.c \
	src/fs/trash.c \
	src/fs/zipfs.c \
	src/fs/search.c \
	src/platform/plat_common.c \
	src/platform/timezone.c \
	src/platform/perf.c \
	src/platform/memmeter.c \
	src/platform/cpuid_name.c

LINUX_SRCS := $(APP_SRCS) $(CALC_SRCS) src/apps/mixer/mixer.c $(PIC_CODEC_SRCS) \
	src/apps/sound/wav.c \
	src/apps/sound/midi.c \
	src/apps/sound/mp3dec.c \
	src/apps/sound/moddec.c \
	src/platform/plat_linux.c \
	src/platform/plat_shift.c \
	src/platform/plat_audio_linux.c src/apps/sound/opl3.c
DOS_SRCS   := $(filter-out src/apps/video/video.c src/apps/video/menu.c src/apps/video/stats.c src/apps/viewer/viewer.c src/apps/viewer/menu.c src/apps/picture/picture.c src/apps/picture/menu.c $(EDITOR_APP_SRCS) src/apps/editor/menu.c src/apps/sound/sound.c src/apps/sound/menu.c src/apps/cd/cdplay.c src/apps/cd/menu.c $(KYU_SRCS),$(APP_SRCS)) \
	src/host/picture_bridge.c src/host/editor_bridge.c src/host/sound_bridge.c src/host/cd_bridge.c \
	src/platform/dxe_dos.c src/platform/net_dxe_host.c \
	src/platform/plat_dos.c src/platform/kbd_dos.c \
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
	src/ui/ui_color.c \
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
	src/fs/description.c \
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

LINUX_OBJS := $(patsubst src/%.c,$(ROOT)/build/linux/%.o,$(LINUX_SRCS)) $(ROOT)/build/linux/video-decoder.o
VIDEO_DXE := $(ROOT)/bin/MODULES/VID/FFMPEG.DXE
DOS_OBJS   := $(patsubst src/%.c,$(ROOT)/build/dos/%.o,$(DOS_SRCS))
UITEST_LINUX_OBJS := $(patsubst src/%.c,$(ROOT)/build/linux/%.o,$(UITEST_LINUX_SRCS))
UITEST_DOS_OBJS   := $(patsubst src/%.c,$(ROOT)/build/dos/%.o,$(UITEST_DOS_SRCS))
INSTALL_LINUX_OBJS := $(patsubst src/%.c,$(ROOT)/build/linux-install/%.o,$(INSTALL_LINUX_SRCS)) $(PC8X14T_LINUX_O)
INSTALL_DOS_OBJS   := $(patsubst src/%.c,$(ROOT)/build/dos-install/%.o,$(INSTALL_DOS_SRCS)) $(PC8X14T_DOS_O)

# Rebuild FINDUI objects when DOS_SIZE_FLAGS changes. The recipe leaves
# the stamp's timestamp alone when the flags are unchanged.
$(DOS_SIZE_STAMP): FORCE
	mkdir -p $(dir $@)
	printf '%s\n' '$(DOS_SIZE_FLAGS)' | cmp -s - $@ || printf '%s\n' '$(DOS_SIZE_FLAGS)' > $@

# kuba--/zip and miniz are C99. The application is gnu11 and does not include zip.h.
ZIP_C11_FLAGS := $(filter-out -std=gnu11,$(CFLAGS)) -std=gnu11 \
	-DZIP_HAVE_SYMLINK=0 -I$(ROOT)/third_party/zip
# ZIP_HAVE_SYMLINK is 0, so the vendor file skips unistd.h and ftruncate
# has no declaration. Do not edit the vendored sources for that.
ZIP_VENDOR_FLAGS := -Wno-unused-function -Wno-unused-parameter -Wno-sign-compare \
	-include unistd.h
# App code uses the same allocator on both hosts. Legacy providers
# obtain the SDK handle on init. Shared codecs use the caller's scope.
APP_ALLOC_HEADER := $(ROOT)/src/host/app_alloc.h

define track_app_allocations
$(2): $(APP_ALLOC_HEADER)
$(2): private APP_ALLOC_FLAGS = -DFINDER_APP_ALLOC_OWNER=$(1) $(3) -include $(APP_ALLOC_HEADER)
endef

$(eval $(call track_app_allocations,editor_alloc_owner,$(patsubst src/%.c,$(ROOT)/build/linux/%.o,$(EDITOR_APP_SRCS)),-DFINDER_APP_ALLOC_BINDING))
$(eval $(call track_app_allocations,picture_alloc_owner,$(ROOT)/build/linux/apps/picture/picture.o,-DFINDER_APP_ALLOC_BINDING))
$(eval $(call track_app_allocations,sound_alloc_owner,$(ROOT)/build/linux/apps/sound/sound.o,-DFINDER_APP_ALLOC_BINDING))
$(eval $(call track_app_allocations,video_alloc_owner,$(ROOT)/build/linux/apps/video/video.o,-DFINDER_APP_ALLOC_BINDING))
$(eval $(call track_app_allocations,app_module_alloc_owner,$(ROOT)/build/linux/apps/calc/calc.o $(ROOT)/build/linux/apps/mixer/mixer.o))
$(eval $(call track_app_allocations,cd_alloc_owner,$(ROOT)/build/linux/apps/cd/cdplay.o,-DFINDER_APP_ALLOC_BINDING))
$(eval $(call track_app_allocations,help_alloc_owner,$(foreach host,linux dos,$(addprefix $(ROOT)/build/$(host)/apps/help/,topics.o window.o)),-DFINDER_APP_ALLOC_BINDING))
$(eval $(call track_app_allocations,viewer_alloc_owner,$(ROOT)/build/linux/apps/viewer/viewer.o,-DFINDER_APP_ALLOC_BINDING))
$(eval $(call track_app_allocations,kyushiki_alloc_owner,$(patsubst src/%.c,$(ROOT)/build/linux/%.o,$(KYU_SRCS)),-DFINDER_APP_ALLOC_BINDING))
$(eval $(call track_app_allocations,search_alloc_owner,$(foreach host,linux dos,$(ROOT)/build/$(host)/apps/search/search.o),-DFINDER_APP_ALLOC_BINDING))
$(eval $(call track_app_allocations,settings_alloc_owner,$(foreach host,linux dos,$(ROOT)/build/$(host)/apps/settings/settings.o),-DFINDER_APP_ALLOC_BINDING))
$(eval $(call track_app_allocations,settings_alloc_owner,$(foreach host,linux dos,$(ROOT)/build/$(host)/apps/settings/applications.o)))
APP_CODEC_OBJS := $(foreach host,linux dos, \
	$(patsubst src/%.c,$(ROOT)/build/$(host)/%.o,$(PIC_CODEC_SRCS)) \
	$(addprefix $(ROOT)/build/$(host)/apps/sound/,fmt_midi.o pcmclip.o wav.o midi.o mp3dec.o moddec.o) \
	$(ROOT)/build/$(host)/libtiff/tif_unix.o)
$(eval $(call track_app_allocations,plat_mem_current_owner,$(APP_CODEC_OBJS)))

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
SND_CODEC_DOS_OBJS := \
	$(ROOT)/build/dos/apps/sound/wav.o \
	$(ROOT)/build/dos/apps/sound/mp3dec.o \
	$(ROOT)/build/dos/apps/sound/moddec.o \
	$(ROOT)/build/dos/apps/sound/midi.o
SND_DXES := $(SND_DIR)/WAV.DXE $(SND_DIR)/MP3.DXE $(SND_DIR)/MOD.DXE $(SND_DIR)/MIDI.DXE

PIC_CODEC_DOS_OBJS := $(patsubst src/%.c,$(ROOT)/build/dos/%.o,$(PIC_CODEC_SRCS))
PIC_DXES := $(PIC_DIR)/STB.DXE $(PIC_DIR)/JPEG.DXE $(PIC_DIR)/TIFF.DXE $(PIC_DIR)/PCX.DXE $(PIC_DIR)/PCD.DXE

$(DOS_OBJS) $(UITEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) \
	$(GM_DOS_OBJ) $(IBXM_DOS_OBJ) $(SND_CODEC_DOS_OBJS) $(PIC_CODEC_DOS_OBJS) \
	$(TIFF_DOS_OBJS) $(CPUID_DOS_OBJS): $(DOS_SIZE_STAMP)

# dosroot/C is gitignored. The install guide is copied next to the
# program only. It is not placed in DESKTOP.
README_SRC := $(ROOT)/assets/README.TXT
README_C   := $(ROOT)/dosroot/C/README.TXT
OLD_WELCOME := $(ROOT)/dosroot/C/WELCOME.TXT $(ROOT)/dosroot/C/DESKTOP/WELCOME.TXT

.PHONY: all bootstrap bootstrap-djgpp linux dos dos-runtime release \
        uitest uitest-dos run-uitest run-linux run-dosbox fix-icons \
        install install-dos \
        clean distclean FORCE

all: linux

bootstrap:
	$(ROOT)/scripts/bootstrap.sh

bootstrap-djgpp: bootstrap
	$(ROOT)/scripts/fetch-djgpp.sh
	$(ROOT)/scripts/fetch-nasm.sh
	$(ROOT)/scripts/fetch-cwsdpmi.sh
	$(ROOT)/scripts/build-mgrx-djgpp.sh

$(MGRX_X11_LIB): $(ROOT)/scripts/patch-mgrx.sh
	$(MAKE) bootstrap
	touch $@

# Both bootstraps patch the same MGRX source tree.
$(MGRX_DJ_LIB) $(CWSDPMI): | $(MGRX_X11_LIB)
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

$(ROOT)/build/linux/apps/picture/pic_stb.o: src/apps/picture/pic_stb.c \
		$(ROOT)/third_party/stb/stb_image.h
	mkdir -p $(dir $@)
	$(CC) $(C11FLAGS) $(APP_ALLOC_FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(ROOT)/build/dos/apps/picture/pic_stb.o: src/apps/picture/pic_stb.c \
		$(ROOT)/third_party/stb/stb_image.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(call dos_cflags,$(C11FLAGS)) $(APP_ALLOC_FLAGS) -MMD -MP -c $< -o $@

JPEG_DIR := $(ROOT)/third_party/libjpeg
JPEG_NAMES := $(notdir $(patsubst %.c,%.o,$(wildcard $(JPEG_DIR)/*.c)))
JPEG_LINUX_A := $(ROOT)/build/linux/libjpeg.a
JPEG_DOS_A := $(ROOT)/build/dos/libjpeg.a

$(ROOT)/build/linux/libjpeg/%.o: $(JPEG_DIR)/%.c $(wildcard $(JPEG_DIR)/*.h)
	mkdir -p $(dir $@)
	$(CC) -std=gnu11 -O2 -I$(ROOT)/src -c $< -o $@

$(ROOT)/build/dos/libjpeg/%.o: $(JPEG_DIR)/%.c $(wildcard $(JPEG_DIR)/*.h)
	mkdir -p $(dir $@)
	$(DJGPP_CC) -std=gnu11 -O2 -I$(ROOT)/src -c $< -o $@

$(JPEG_LINUX_A): $(addprefix $(ROOT)/build/linux/libjpeg/,$(JPEG_NAMES))
	$(AR) rcs $@ $^

$(JPEG_DOS_A): $(addprefix $(ROOT)/build/dos/libjpeg/,$(JPEG_NAMES))
	$(DJGPP_AR) rcs $@ $^
	$(DJGPP_RANLIB) $@

$(ROOT)/build/linux/apps/picture/pic_jpeg.o: src/apps/picture/pic_jpeg.c \
		$(JPEG_DIR)/jpeglib.h
	mkdir -p $(dir $@)
	$(CC) $(C11FLAGS) $(APP_ALLOC_FLAGS) -I$(JPEG_DIR) -D__XWIN__ -MMD -MP -c $< -o $@

$(ROOT)/build/dos/apps/picture/pic_jpeg.o: src/apps/picture/pic_jpeg.c \
		$(JPEG_DIR)/jpeglib.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(call dos_cflags,$(C11FLAGS)) $(APP_ALLOC_FLAGS) -I$(JPEG_DIR) -MMD -MP -c $< -o $@

# pic_tiff.c includes tiffio.h. The generic rule has no libtiff include path.
$(ROOT)/build/linux/apps/picture/pic_tiff.o: src/apps/picture/pic_tiff.c \
		$(TIFF_DIR)/tiffio.h $(TIFF_COMPAT)/tiffconf.h
	mkdir -p $(dir $@)
	$(CC) $(filter-out -std=gnu11,$(CFLAGS)) -std=gnu11 $(APP_ALLOC_FLAGS) -D__XWIN__ \
		-I$(TIFF_COMPAT) -I$(TIFF_DIR) -MMD -MP -c $< -o $@

$(ROOT)/build/dos/apps/picture/pic_tiff.o: src/apps/picture/pic_tiff.c \
		$(TIFF_DIR)/tiffio.h $(TIFF_COMPAT)/tiffconf.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(call dos_cflags,$(filter-out -std=gnu11,$(CFLAGS))) -std=gnu11 $(APP_ALLOC_FLAGS) \
		-I$(TIFF_COMPAT) -I$(TIFF_DIR) -MMD -MP -c $< -o $@

$(TIFF_LINUX_OBJS): $(TIFF_COMPAT)/tif_config.h $(TIFF_COMPAT)/tiffconf.h \
		$(TIFF_COMPAT)/zlib.h
$(TIFF_DOS_OBJS): $(TIFF_COMPAT)/tif_config.h $(TIFF_COMPAT)/tiffconf.h \
		$(TIFF_COMPAT)/zlib.h

$(ROOT)/build/linux/libtiff/%.o: $(TIFF_DIR)/%.c
	mkdir -p $(dir $@)
	$(CC) $(TIFF_CFLAGS) $(APP_ALLOC_FLAGS) -c $< -o $@

$(ROOT)/build/dos/libtiff/%.o: $(TIFF_DIR)/%.c
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(call dos_cflags,$(TIFF_CFLAGS)) $(APP_ALLOC_FLAGS) -c $< -o $@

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
	$(DJGPP_CC) $(call dos_cflags,$(CPUID_CFLAGS)) -MMD -MP -c $< -o $@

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
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -I$(CPUID_DIR) -MMD -MP -c $< -o $@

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
	$(DJGPP_CC) $(call dos_cflags,$(ZIP_C11_FLAGS)) -MMD -MP -c $< -o $@

$(ROOT)/build/dos/zip/zip.o: $(ROOT)/third_party/zip/zip.c \
		$(ROOT)/third_party/zip/zip.h $(ROOT)/third_party/zip/miniz.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(call dos_cflags,$(ZIP_C11_FLAGS)) $(ZIP_VENDOR_FLAGS) -MMD -MP -c $< -o $@

$(ROOT)/build/linux/apps/sound/mp3dec.o: src/apps/sound/mp3dec.c \
		$(ROOT)/third_party/minimp3/minimp3.h
	mkdir -p $(dir $@)
	$(CC) $(MP3_FLAGS) $(APP_ALLOC_FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(ROOT)/build/dos/apps/sound/mp3dec.o: src/apps/sound/mp3dec.c \
		$(ROOT)/third_party/minimp3/minimp3.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(call dos_cflags,$(MP3_FLAGS)) $(APP_ALLOC_FLAGS) -MMD -MP -c $< -o $@

$(ROOT)/build/linux/apps/sound/moddec.o: src/apps/sound/moddec.c \
		src/apps/sound/moddec.h $(ROOT)/third_party/micromod/ibxm.h
	mkdir -p $(dir $@)
	$(CC) $(MOD_FLAGS) $(APP_ALLOC_FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

$(ROOT)/build/dos/apps/sound/moddec.o: src/apps/sound/moddec.c \
		src/apps/sound/moddec.h $(ROOT)/third_party/micromod/ibxm.h
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(call dos_cflags,$(MOD_FLAGS)) $(APP_ALLOC_FLAGS) -MMD -MP -c $< -o $@

$(IBXM_LINUX_OBJ): $(ROOT)/third_party/micromod/ibxm.c \
		$(ROOT)/third_party/micromod/ibxm.h $(IBXM_ALLOC_H)
	mkdir -p $(dir $@)
	$(CC) $(MOD_FLAGS) -D__XWIN__ -include $(IBXM_ALLOC_H) -MMD -MP -c $< -o $@

$(IBXM_DOS_OBJ): $(ROOT)/third_party/micromod/ibxm.c \
		$(ROOT)/third_party/micromod/ibxm.h $(IBXM_ALLOC_H)
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(call dos_cflags,$(MOD_FLAGS)) -include $(IBXM_ALLOC_H) -MMD -MP -c $< -o $@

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
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -MMD -MP -c $< -o $@

# dxe3gen writes dxe_tmp.o in the current directory. Each recipe uses
# its own work directory so a parallel build does not share that file.
# dxe_unres.py rejects a relative relocation that is not a call or jump,
# which is what a raced dxe_tmp.o leaves behind.
.PHONY: app-sdk dev-hello
app-sdk:
	$(PYTHON) $(ROOT)/sdk/export.py $(ROOT) $(ROOT)/build/finder-app-sdk.zip

dev-hello: $(CWSDPMI)
	$(MAKE) -C $(HELLO_EXAMPLE) SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp \
		BUILD_DIR=$(ROOT)/build/dos/sdk-hello BUNDLE_DIR=$(HELLO_APP) check

$(CALC_BUNDLE) &: $(CALC_SRCS) src/apps/calc/calc.h src/apps/calc/manifest.ini sdk/finder_app.h sdk/app.mk sdk/calculator.mk sdk/package.py scripts/dxe_unres.py src/host/app_imports.h
	$(MAKE) -f $(ROOT)/sdk/calculator.mk SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(ROOT)/build/dos/calc-sdk BUNDLE_DIR=$(CALC_DIR) all

$(MIXER_BUNDLE) &: src/apps/mixer/mixer.c src/apps/mixer/manifest.ini sdk/finder_app.h sdk/app.mk sdk/mixer.mk sdk/package.py scripts/dxe_unres.py src/host/app_imports.h
	$(MAKE) -f $(ROOT)/sdk/mixer.mk SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(ROOT)/build/dos/mixer-sdk BUNDLE_DIR=$(MIXER_DIR) all

# Let the SDK submake check the headers used by the bundled window code.
$(PICTURE_BUNDLE) &: FORCE | $(MGRX_DJ_LIB)
	$(MAKE) -f $(ROOT)/sdk/picture.mk SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(ROOT)/build/dos/picture-sdk BUNDLE_DIR=$(PICTURE_DIR) all

$(EDITOR_BUNDLE) &: FORCE | $(MGRX_DJ_LIB)
	$(MAKE) -f $(ROOT)/sdk/editor.mk SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(ROOT)/build/dos/editor-sdk BUNDLE_DIR=$(EDITOR_DIR) all
$(VIEWER_BUNDLE) &: FORCE | $(MGRX_DJ_LIB)
	$(MAKE) -f $(ROOT)/sdk/viewer.mk SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(ROOT)/build/dos/viewer-sdk BUNDLE_DIR=$(VIEWER_DIR) all

$(VIDEO_BUNDLE) &: FORCE | $(MGRX_DJ_LIB)
	$(MAKE) -f $(ROOT)/sdk/video.mk SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(ROOT)/build/dos/video-sdk BUNDLE_DIR=$(VIDEO_DIR) all

$(SOUND_BUNDLE) &: FORCE | $(MGRX_DJ_LIB)
	$(MAKE) -f $(ROOT)/sdk/sound.mk SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(ROOT)/build/dos/sound-sdk BUNDLE_DIR=$(SOUND_DIR) all

$(CD_BUNDLE) &: FORCE | $(MGRX_DJ_LIB)
	$(MAKE) -f $(ROOT)/sdk/cd.mk SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(ROOT)/build/dos/cd-sdk BUNDLE_DIR=$(CD_DIR) all

$(KYU_BUNDLE) &: FORCE | $(MGRX_DJ_LIB) $(ROOT)/build/ftp-dos/ready
	$(MAKE) -f $(ROOT)/sdk/kyushiki.mk SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(ROOT)/build/dos/kyushiki-sdk BUNDLE_DIR=$(KYU_DIR) all

# --show-exp only reads a name that ends in .DXE, so the check sees
# build-WAV.DXE and the recipe publishes WAV.DXE after that check passes.
DXE_ENV = DJDIR=$(DJDIR) PATH=$(DJDIR)/bin:$(ROOT)/tools/djgpp/bin:$$PATH

$(SND_DIR)/%.DXE: $(ROOT)/scripts/dxe_unres.py $(ROOT)/src/apps/sound/snddxe.c
	rm -rf $(SND_DIR)/$*-work
	mkdir -p $(SND_DIR)/$*-work
	cd $(SND_DIR)/$*-work && $(DXE_ENV) $(DXE3GEN) -o $(SND_DIR)/build-$*.DXE -U \
		-E $(SND_EXPORT) $(filter %.o %.a,$^)
	rm -rf $(SND_DIR)/$*-work
	$(DXE_ENV) $(PYTHON) $(ROOT)/scripts/dxe_unres.py --dxe3gen $(DXE3GEN) \
		--dxe $(SND_DIR)/build-$*.DXE --export $(SND_EXPORT) \
		--host-exports $(ROOT)/src/apps/sound/snddxe.c
	mv $(SND_DIR)/build-$*.DXE $@

$(SND_DIR)/WAV.DXE: SND_EXPORT = _wav_api
$(SND_DIR)/WAV.DXE: $(ROOT)/build/dos/apps/sound/wav.o
$(SND_DIR)/MP3.DXE: SND_EXPORT = _mp3_api
$(SND_DIR)/MP3.DXE: $(ROOT)/build/dos/apps/sound/mp3dec.o
$(SND_DIR)/MOD.DXE: SND_EXPORT = _mod_api
$(SND_DIR)/MOD.DXE: $(ROOT)/build/dos/apps/sound/moddec.o $(IBXM_DOS_OBJ)
$(SND_DIR)/MIDI.DXE: SND_EXPORT = _midi_api
$(SND_DIR)/MIDI.DXE: $(ROOT)/build/dos/apps/sound/midi.o $(GM_DOS_OBJ)

# dxe3gen uses a fixed temporary object. Give each parallel link its own directory.
$(PIC_DIR)/%.DXE: $(ROOT)/scripts/dxe_unres.py $(ROOT)/src/apps/picture/picdxe.c
	rm -rf $(PIC_DIR)/$*-work
	mkdir -p $(PIC_DIR)/$*-work
	cd $(PIC_DIR)/$*-work && $(DXE_ENV) $(DXE3GEN) -o $(PIC_DIR)/build-$*.DXE -U \
		-E $(PIC_EXPORT) $(filter %.o %.a,$^)
	rm -rf $(PIC_DIR)/$*-work
	$(DXE_ENV) $(PYTHON) $(ROOT)/scripts/dxe_unres.py --dxe3gen $(DXE3GEN) \
		--dxe $(PIC_DIR)/build-$*.DXE --export $(PIC_EXPORT) \
		--host-exports $(ROOT)/src/apps/picture/picdxe.c
	mv $(PIC_DIR)/build-$*.DXE $@

$(PIC_DIR)/STB.DXE: PIC_EXPORT = _pic_codec_stb
$(PIC_DIR)/STB.DXE: $(ROOT)/build/dos/apps/picture/pic_stb.o
$(PIC_DIR)/JPEG.DXE: PIC_EXPORT = _pic_codec_jpeg
$(PIC_DIR)/JPEG.DXE: $(ROOT)/build/dos/apps/picture/pic_jpeg.o $(JPEG_DOS_A)
$(PIC_DIR)/TIFF.DXE: PIC_EXPORT = _pic_codec_tiff
$(PIC_DIR)/TIFF.DXE: $(ROOT)/build/dos/apps/picture/pic_tiff.o $(TIFF_DOS_A)
$(PIC_DIR)/PCX.DXE: PIC_EXPORT = _pic_codec_pcx
$(PIC_DIR)/PCX.DXE: $(ROOT)/build/dos/apps/picture/pic_pcx.o
$(PIC_DIR)/PCD.DXE: PIC_EXPORT = _pic_codec_pcd
$(PIC_DIR)/PCD.DXE: $(ROOT)/build/dos/apps/picture/pic_pcd.o

NET_DXE_CHECK := $(ROOT)/scripts/dxe_unres.py
NET_DXE_EXPORTS := $(ROOT)/src/platform/net_dxe_exports.h
NET_DXE_OBJS := $(addprefix $(ROOT)/build/dos/platform/,network_dxe.o curl_dxe.o)
NET_DXES := $(NET_DIR)/NETWORK.DXE $(NET_DIR)/CURL.DXE
# The socket API imported by libcurl. Keep the module's other Watt-32
# symbols private.
WATT_EXPORTS := accept bind closesocket connect fcntlsocket freeaddrinfo \
    getaddrinfo getpeername getsockname getsockopt listen poll \
    recv recvfrom recvmsg send sendmsg sendto setsockopt socket

$(NET_DIR)/NETWORK.DXE: $(ROOT)/build/dos/platform/network_dxe.o $(ROOT)/build/ftp-dos/ready $(NET_DXE_CHECK) $(NET_DXE_EXPORTS) $(ROOT)/Makefile
	mkdir -p $(NET_DIR) $(ROOT)/build/ftp-dos/network-dxe
	cd $(ROOT)/build/ftp-dos/network-dxe && $(DXE_ENV) $(DXE3GEN) \
		-o $(NET_DIR)/build-NETWORK.DXE -U -E _finder_network_api \
		$(foreach name,$(WATT_EXPORTS),-E _$(name) -u _$(name)) \
		$< $(FTP_WATT)/lib/libwatt.a --wrap=atexit
	$(DXE_ENV) $(PYTHON) $(NET_DXE_CHECK) --dxe3gen $(DXE3GEN) \
		--dxe $(NET_DIR)/build-NETWORK.DXE --host-exports $(NET_DXE_EXPORTS) \
		--export _finder_network_api $(foreach name,$(WATT_EXPORTS),--export _$(name))
	mv $(NET_DIR)/build-NETWORK.DXE $@

$(NET_DIR)/CURL.DXE: $(ROOT)/build/dos/platform/curl_dxe.o $(NET_DIR)/NETWORK.DXE $(ROOT)/build/ftp-dos/ready $(NET_DXE_CHECK) $(NET_DXE_EXPORTS) $(ROOT)/Makefile
	mkdir -p $(ROOT)/build/ftp-dos/curl-dxe
	ln -sf $(NET_DIR)/NETWORK.DXE $(ROOT)/build/ftp-dos/curl-dxe/NETWORK.DXE
	cd $(ROOT)/build/ftp-dos/curl-dxe && $(DXE_ENV) $(DXE3GEN) \
		-o $(NET_DIR)/build-CURL.DXE -U -E _finder_curl_api -E _finder_curl_ws_api -P NETWORK.DXE \
		$< $(call ftp_libs,dos)
	$(DXE_ENV) $(PYTHON) $(NET_DXE_CHECK) --dxe3gen $(DXE3GEN) \
		--dxe $(NET_DIR)/build-CURL.DXE --host-exports $(NET_DXE_EXPORTS) \
		--export _finder_curl_api --export _finder_curl_ws_api --dependency $(NET_DIR)/NETWORK.DXE
	mv $(NET_DIR)/build-CURL.DXE $@

$(NET_DXE_OBJS): $(DOS_SIZE_STAMP)
-include $(NET_DXE_OBJS:.o=.d)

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
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -MMD -MP -c $< -o $@

$(ROOT)/build/linux/uitest/gallery.o $(ROOT)/build/dos/uitest/gallery.o: $(GALLERY_FONTS_H)

$(ROOT)/build/linux/%.o: src/%.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(APP_ALLOC_FLAGS) -D__XWIN__ -MMD -MP -c $< -o $@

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
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) $(APP_ALLOC_FLAGS) -MMD -MP -c $< -o $@

$(ROOT)/build/linux-install/%.o: src/%.c
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -D__XWIN__ -DFINDER_INSTALL -MMD -MP -c $< -o $@

$(ROOT)/build/dos-install/%.o: src/%.c
	mkdir -p $(dir $@)
	$(DJGPP_CC) $(CFLAGS) -DFINDER_INSTALL -MMD -MP -c $< -o $@

-include $(LINUX_OBJS:.o=.d)
-include $(DOS_OBJS:.o=.d)
-include $(PIC_CODEC_DOS_OBJS:.o=.d)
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

linux: $(HELP_ZIP) $(MGRX_X11_LIB) bin $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(LICENSE_H) $(LINUX_OBJS) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) $(GM_LINUX_OBJ) $(NUKED_OBJ) $(IBXM_LINUX_OBJ) $(JPEG_LINUX_A) $(TIFF_LINUX_A) $(CPUID_LINUX_A) $(README_C) $(ROOT)/bin/install-linux
	rm -f $(OLD_WELCOME)
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/finder-linux $(LINUX_OBJS) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) \
		$(GM_LINUX_OBJ) $(NUKED_OBJ) $(IBXM_LINUX_OBJ) $(JPEG_LINUX_A) $(TIFF_LINUX_A) $(CPUID_LINUX_A) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lasound $(call ftp_libs,linux) -lpthread -lm

dos: dos-runtime
ifneq ($(wildcard $(HELLO_EXAMPLE)/Makefile),)
	$(MAKE) dev-hello
endif

dos-runtime: $(VIDEO_DXE) $(VIDEO_BUNDLE) $(CALC_BUNDLE) $(MIXER_BUNDLE) $(PICTURE_BUNDLE) $(EDITOR_BUNDLE) $(VIEWER_BUNDLE) $(SOUND_BUNDLE) $(CD_BUNDLE) $(KYU_BUNDLE) $(HELP_ZIP) $(MGRX_DJ_LIB) $(CWSDPMI) bin $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(LICENSE_H) $(DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(SND_DXES) $(PIC_DXES) $(NET_DXES) $(CPUID_DOS_A) $(README_C) $(ROOT)/bin/INSTALL.EXE
	rm -f $(OLD_WELCOME)
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -Wl,--gc-sections \
		-o $(ROOT)/bin/FINDUI.EXE $(DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) \
		$(CPUID_DOS_A) \
		-L$(MGRX)/lib/dj2 -lmgrx -lm
	@if $(DJGPP_NM) $(ROOT)/bin/FINDUI.EXE | grep -E ' [Tt] _(wav_open|mp3_open|mod_open|midi_open)$$'; then \
		echo "FINDUI.EXE still contains a sound decoder"; exit 1; \
	fi
	@if $(DJGPP_NM) $(ROOT)/bin/FINDUI.EXE | grep -E ' (_pic_codec_(stb|tiff|pcx|pcd)|_TIFFClientOpenExt|_stbi_load_from_memory)$$'; then \
		echo "FINDUI.EXE still contains a picture decoder"; exit 1; \
	fi
	@if $(DJGPP_NM) $(ROOT)/bin/FINDUI.EXE | grep -E ' (_video_api|_avcodec_open2|_finder_app_v1|_(cd|editor|picture|sound|video|viewer|kyushiki)_app_v1|_(cd|editor|picture|sound|video|viewer)_register_menus|_kyu_.*|_wrp_.*|_prp_.*|_editor_buffer_insert)$$'; then \
		echo "FINDUI.EXE still contains bundled app window or menu code"; exit 1; \
	fi
	@if $(DJGPP_NM) $(ROOT)/bin/FINDUI.EXE | grep -E ' (_curl_easy_init|_watt_sock_init|_mbedtls_ssl_init)$$'; then \
		echo "FINDUI.EXE still contains a networking module"; exit 1; \
	fi
	@if $(DJGPP_NM) $(ROOT)/bin/FINDUI.EXE | grep -E ' _mixer_app_v1$$'; then \
		echo "FINDUI.EXE still contains the mixer"; exit 1; \
	fi
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=__crt0_glob_function \
		-o $(ROOT)/bin/FINDER.EXE $(ROOT)/src/launch/launch.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c \
		$(ROOT)/src/platform/power_dos.c
	$(DJGPP_STUBEDIT) $(ROOT)/bin/FINDER.EXE minstack=$(DOS_LAUNCHER_MINSTACK)

release: dos-runtime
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

run-uitest: uitest
	$(ROOT)/bin/ui-gallery $(ARGS)

run-linux: linux
	$(ROOT)/bin/finder-linux $(ARGS)

run-dosbox: dos
	$(ROOT)/scripts/run-dosbox.sh $(ARGS)

clean:
	rm -f $(ROOT)/bin/video_decode_probe $(ROOT)/bin/video_app_test $(ROOT)/bin/VIDAPP.EXE
	rm -rf $(ROOT)/build/video-probe
	rm -f $(ROOT)/build/finder-*.zip $(ROOT)/build/FINDER.ZIP
	rm -f $(ROOT)/bin/MEMTEST.EXE $(ROOT)/bin/VOLTEST.EXE $(ROOT)/bin/DRIVTEST.EXE $(ROOT)/bin/CDTEST.EXE $(ROOT)/bin/AUDTEST.EXE $(ROOT)/bin/RESCAN.EXE $(ROOT)/bin/RESCANTEST.EXE $(ROOT)/bin/SAVETEST.EXE $(ROOT)/bin/save_test
	rm -f $(ROOT)/bin/finder-linux \
		$(ROOT)/bin/editor_wrap_test $(ROOT)/bin/editor_font_test $(ROOT)/bin/editor_view_test $(ROOT)/bin/editor_damage_test $(ROOT)/bin/picture_test $(ROOT)/bin/audio_test $(ROOT)/bin/fs_test \
		$(ROOT)/bin/install_test $(ROOT)/bin/install_wizard_test $(ROOT)/bin/install-linux \
		$(ROOT)/bin/ziplfn.exe $(ROOT)/bin/picture_info_test $(ROOT)/bin/sound_info_test $(ROOT)/bin/zip_test $(ROOT)/bin/plat_info_test $(ROOT)/bin/settings_test $(ROOT)/bin/calc_test $(ROOT)/bin/mixer_test $(ROOT)/bin/mixer_linux_test \
		$(ROOT)/bin/progress_fill_test $(ROOT)/bin/ui_progress_test $(ROOT)/bin/damage_test $(ROOT)/bin/ui_handlers_test $(ROOT)/bin/ui_occlusion_test $(ROOT)/bin/ui_controls_test $(ROOT)/bin/fileui_progress_test $(ROOT)/bin/folder_state_test $(ROOT)/bin/picker_seed_test $(ROOT)/bin/app_commands_test $(ROOT)/bin/platform_backend_test $(ROOT)/bin/PLATTEST.EXE $(ROOT)/bin/keyboard_backend_test
	rm -f $(ROOT)/bin/connection_eject_test $(ROOT)/bin/FTPTEST.EXE $(ROOT)/bin/session_test $(ROOT)/bin/session_quit_test $(ROOT)/bin/run_test $(ROOT)/bin/LAUNTEST.EXE
	rm -f $(ROOT)/bin/ui-gallery $(ROOT)/bin/UITEST.EXE $(ROOT)/bin/gallery_test $(ROOT)/bin/kyushiki_test $(ROOT)/bin/websocket_test $(ROOT)/bin/prp_test
	rm -f $(ROOT)/bin/FINDER.EXE $(ROOT)/bin/FINDUI.EXE $(ROOT)/bin/INSTALL.EXE $(HELP_ZIP) \
		$(ROOT)/bin/SNDTEST.EXE $(ROOT)/bin/PICTEST.EXE $(ROOT)/bin/CALCTEST.EXE $(ROOT)/bin/PICAPP.EXE $(ROOT)/bin/EDAPP.EXE $(ROOT)/bin/CDAPP.EXE $(ROOT)/bin/KYUAPP.EXE
	rm -rf $(ROOT)/bin/MODULES $(CALC_DIR) $(MIXER_DIR) $(PICTURE_DIR) $(EDITOR_DIR) $(VIEWER_DIR) $(SOUND_DIR) $(VIDEO_DIR) $(CD_DIR) $(KYU_DIR)
	rm -rf $(ROOT)/build/linux $(ROOT)/build/dos \
		$(ROOT)/build/linux-install $(ROOT)/build/dos-install \
		$(ROOT)/build/gen $(ROOT)/build/ftp-sources $(ROOT)/build/ftp-linux $(ROOT)/build/ftp-dos $(ROOT)/build/dosbox-run $(ROOT)/build/platform-test-objects $(ROOT)/build/dos-launch-test

distclean: clean
	rm -rf $(ROOT)/third_party/ffmpeg-5.1.4
	rm -rf $(ROOT)/third_party/mgrx-1.5.1 $(ROOT)/third_party/mbedtls \
		$(ROOT)/third_party/curl-8.23.0 $(ROOT)/third_party/watt32 $(ROOT)/tools/djgpp $(ROOT)/tools/nasm
	rm -f $(ROOT)/bin/CWSDPMI.EXE

HELP_TOPICS := $(filter-out $(ROOT)/assets/help/install.md,$(wildcard $(ROOT)/assets/help/*.md))
HELP_INSTALL_H := $(ROOT)/build/gen/help_install.h

$(HELP_ZIP): $(HELP_TOPICS) $(ROOT)/assets/help $(ROOT)/Makefile | bin
	$(PYTHON) -m zipfile -c $@.tmp $(HELP_TOPICS)
	mv $@.tmp $@

$(HELP_INSTALL_H): $(ROOT)/assets/help/install.md $(ROOT)/scripts/txt2c.py
	$(PYTHON) $(ROOT)/scripts/txt2c.py --src $< --out $@ --name g_help_install

$(ROOT)/build/linux-install/apps/help/topics.o $(ROOT)/build/dos-install/apps/help/topics.o: $(HELP_INSTALL_H)

# Shared FFmpeg libraries for the player and the native hash probes.
VIDEO_PROBE_BUILD := $(ROOT)/build/video-probe
VIDEO_PROBE_FFMPEG := $(VIDEO_PROBE_BUILD)/ffmpeg
$(VIDEO_PROBE_FFMPEG)/.ready: $(ROOT)/scripts/build-video-probe-libs.sh $(ROOT)/scripts/pins.txt
	CC="$(CC)" $(ROOT)/scripts/build-video-probe-libs.sh

VIDEO_DOS := $(VIDEO_PROBE_BUILD)/dos
VIDEO_AV := $(VIDEO_DOS)/ffmpeg
$(VIDEO_AV)/.ready: scripts/build-video-probe-libs.sh scripts/pins.txt | $(CWSDPMI)
	$(ROOT)/scripts/build-video-probe-libs.sh dos



VIDEO_LIBS = $(1)/libavformat/libavformat.a $(1)/libavcodec/libavcodec.a $(1)/libavutil/libavutil.a
VIDEO_DECODER := src/apps/video/decoder.c src/apps/video/decoder.h
$(ROOT)/build/linux/video-decoder.o: $(VIDEO_DECODER) $(VIDEO_PROBE_FFMPEG)/.ready
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -I$(ROOT)/third_party/ffmpeg-5.1.4 -I$(VIDEO_PROBE_FFMPEG) -r -o $@ $< $(call VIDEO_LIBS,$(VIDEO_PROBE_FFMPEG))
	# Limit allocation tracking to the linked FFmpeg objects.
	objcopy --redefine-sym malloc=video_malloc --redefine-sym free=video_free \
		--redefine-sym realloc=video_realloc --redefine-sym posix_memalign=video_memalign $@

$(VIDEO_DXE): $(VIDEO_DECODER) $(VIDEO_AV)/.ready src/host/video_exports.h scripts/dxe_unres.py
	mkdir -p $(@D) $(VIDEO_DOS)/player
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -fdata-sections -I$(ROOT)/third_party/ffmpeg-5.1.4 -I$(VIDEO_AV) -c $< -o $(VIDEO_DOS)/player/decoder.o
	cd $(VIDEO_DOS)/player && $(DXE_ENV) $(DXE3GEN) -o trial.DXE -U -E _video_api decoder.o $(call VIDEO_LIBS,../ffmpeg)
	$(DXE_ENV) $(PYTHON) scripts/dxe_unres.py --dxe3gen $(DXE3GEN) --dxe $(VIDEO_DOS)/player/trial.DXE --export _video_api --host-exports src/host/video_exports.h
	mv $(VIDEO_DOS)/player/trial.DXE $@

include $(ROOT)/tests/tests.mk
