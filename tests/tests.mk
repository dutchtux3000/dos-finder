# Included by the root Makefile. Run make test-<name> from the repository root.

# Exercise test infrastructure without starting an emulator.
.PHONY: check-test-tools
check-test-tools:
	@$(PYTHON) -m unittest discover -s $(ROOT)/tests -p 'test_*.py'

test test-linux test-all: check-test-tools

# Resolve the inventory only for suite commands. Keep all selected targets in
# one Make invocation so shared prerequisites (including test-save) run once.
.PHONY: test test-linux test-dos test-all
test test-linux test-dos test-all:
	@targets="$$($(PYTHON) $(ROOT)/tests/inventory.py $@)" && \
	    $(MAKE) --no-print-directory -k $(if $(filter test-dos test-all,$@),-j1) $$targets

# Only build local archives after the full suite succeeds, even under make -j.
.PHONY: test-release
test-release: test-all
	$(MAKE) --no-print-directory release

# Run the union in a single serial submake, including all DOS prerequisites.
.PHONY: test-group
test-group:
	@targets="$$($(PYTHON) $(ROOT)/tests/inventory.py $@)" || exit 1; \
	    echo "Selected $$targets"; \
	    $(MAKE) --no-print-directory -k -j1 $$targets || { \
	        echo "INCOMPLETE: required checks for GROUP=$$GROUP did not pass" >&2; \
	        exit 1; \
	    }

.PHONY: test-doctor
test-doctor:
	@CC="$(CC)" sh $(ROOT)/tests/doctor.sh

# Keep all DOS modes from one Make invocation in the same report.
ifneq ($(filter test-%,$(MAKECMDGOALS)),)
ifndef DOS_TEST_RUN
export DOS_TEST_RUN := $(shell date +%s%N)
endif
endif

.PHONY: test-report
test-report:
	@$(PYTHON) $(ROOT)/scripts/dos-report.py

.PHONY: test-list
test-list:
	@$(PYTHON) $(ROOT)/tests/inventory.py

FS_TEST_SRCS := \
	tests/fs_test.c \
	src/platform/plat_memory.c \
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
	src/platform/perf.c \
	src/platform/plat_linux.c

INSTALL_TEST_SRCS := \
	tests/install_test.c \
	src/platform/plat_memory.c \
	src/install/files.c \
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
	src/platform/plat_linux.c

# Gallery interaction checks; no graphics mode or event loop.
.PHONY: test-gallery
test-gallery: bin $(MGRX_X11_LIB) $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(LICENSE_H) $(GALLERY_FONTS_H) $(UITEST_LINUX_OBJS) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) $(CPUID_LINUX_A)
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=ui_cursor_update -o $(ROOT)/bin/gallery_test \
		$(ROOT)/tests/gallery_test.c \
		$(filter-out $(ROOT)/build/linux/uitest/gallery.o,$(UITEST_LINUX_OBJS)) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) \
		$(CPUID_LINUX_A) -L$(MGRX)/lib/unix -lmgrxX -lX11 -lm
	$(ROOT)/bin/gallery_test

.PHONY: test-fs
test-fs: bin $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -Wl,--wrap=readdir,--wrap=plat_name_limits,--wrap=plat_host_path,--wrap=plat_block_realloc,--wrap=plat_block_alloc,--wrap=plat_block_free -o $(ROOT)/bin/fs_test $(FS_TEST_SRCS) $(ZIP_LINUX_OBJS)
	$(ROOT)/bin/fs_test

.PHONY: test-install
test-install: bin $(ZIP_LINUX_OBJS) $(MGRX_X11_LIB) $(INSTALL_ICON_H) $(LICENSE_H) $(INSTALL_LINUX_OBJS)
	$(CC) $(CFLAGS) -o $(ROOT)/bin/install_test $(INSTALL_TEST_SRCS) $(ZIP_LINUX_OBJS)
	$(ROOT)/bin/install_test
	$(CC) $(CFLAGS) -D__XWIN__ -DFINDER_INSTALL -o $(ROOT)/bin/install_wizard_test \
		$(ROOT)/tests/install_wizard_test.c \
		$(filter-out $(ROOT)/build/linux-install/install/install.o,$(INSTALL_LINUX_OBJS)) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lm
	$(ROOT)/bin/install_wizard_test

.PHONY: test-zip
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
		$(ROOT)/src/fs/description.c \
		$(ROOT)/src/fs/ops.c \
		$(ROOT)/src/fs/trash.c \
		$(ROOT)/src/platform/plat_common.c \
		$(ROOT)/src/platform/perf.c \
		$(ROOT)/src/platform/plat_linux.c \
		$(ZIP_LINUX_OBJS) -lm
	$(ROOT)/bin/zip_test

.PHONY: test-assoc
test-assoc: bin
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/assoc_test \
		$(ROOT)/tests/assoc_test.c $(ROOT)/src/host/assoc.c
	$(ROOT)/bin/assoc_test

.PHONY: test-document
test-document: bin $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/document_test \
		$(ROOT)/tests/document_test.c $(ROOT)/src/host/document.c \
		$(filter-out tests/fs_test.c,$(FS_TEST_SRCS)) $(ZIP_LINUX_OBJS) -lm
	$(ROOT)/bin/document_test

.PHONY: test-save
test-save: bin $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/save_test \
		$(ROOT)/tests/save_test.c $(ROOT)/src/host/document.c \
		$(ROOT)/src/apps/editor/fileio.c $(ROOT)/src/apps/editor/buffer.c \
		$(filter-out tests/fs_test.c,$(FS_TEST_SRCS)) $(ZIP_LINUX_OBJS) -lm
	$(ROOT)/bin/save_test

.PHONY: test-app
test-app: bin $(ZIP_LINUX_OBJS) $(ICONS_H) $(PC8X14T_LINUX_O)
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=plat_eject,--wrap=plat_name_limits -o $(ROOT)/bin/app_commands_test \
		$(ROOT)/tests/app_commands_test.c $(ROOT)/src/shell/selection.c $(ROOT)/src/shell/desktop_model.c \
		$(ROOT)/src/shell/file_commands.c $(ROOT)/src/shell/archive_commands.c $(ROOT)/src/shell/file_clipboard.c \
		$(ROOT)/src/shell/dragdrop.c $(ROOT)/src/shell/connection_files.c $(ROOT)/src/net/profile.c $(ROOT)/src/ui/ui_draw.c \
		$(ROOT)/src/fs/ini.c \
		$(ROOT)/src/fileui/icons.c $(ROOT)/src/res/icons.c $(ROOT)/src/shell/menu_state.c \
		$(ROOT)/src/shell/operation_ui.c $(ROOT)/src/shell/folder_state.c \
		$(ROOT)/src/host/document.c $(ROOT)/src/host/activity.c $(ROOT)/src/apps/editor/state.c \
		$(filter-out tests/fs_test.c,$(FS_TEST_SRCS)) $(ZIP_LINUX_OBJS) $(PC8X14T_LINUX_O) -lm
	$(ROOT)/bin/app_commands_test
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=plat_msec,--wrap=ui_draw_choice_list -o $(ROOT)/bin/connection_eject_test \
		$(ROOT)/tests/connection_eject_test.c $(ROOT)/src/shell/desktop_model.c \
		$(ROOT)/src/ui/ui_controls.c $(ROOT)/src/ui/ui_draw.c $(ROOT)/src/ui/ui_window.c \
		$(ROOT)/src/ui/ui_scroll.c $(ROOT)/src/ui/ui_wheel.c $(ROOT)/src/platform/plat_common.c \
		$(PC8X14T_LINUX_O)
	$(ROOT)/bin/connection_eject_test

.PHONY: test-activity
test-activity: bin
	$(CC) $(CFLAGS) -O0 -o $(ROOT)/bin/activity_test \
		$(ROOT)/tests/activity_test.c $(ROOT)/src/host/activity.c
	$(ROOT)/bin/activity_test

.PHONY: test-folder-state
test-folder-state: bin $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -Wl,--wrap=plat_block_alloc -o $(ROOT)/bin/folder_state_test \
		$(ROOT)/tests/folder_state_test.c $(ROOT)/src/shell/folder_state.c \
		$(ROOT)/src/shell/folder_prefs.c $(ROOT)/src/net/profile.c $(ROOT)/src/fs/ini.c \
		$(filter-out tests/fs_test.c,$(FS_TEST_SRCS)) $(ZIP_LINUX_OBJS) -lm
	$(ROOT)/bin/folder_state_test

.PHONY: test-folder-comments
test-folder-comments: bin $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -o $(ROOT)/bin/folder_comment_test \
		$(ROOT)/tests/folder_comment_test.c $(ROOT)/src/shell/folder_comments.c \
		$(ROOT)/src/shell/folder_state.c \
		$(filter-out tests/fs_test.c,$(FS_TEST_SRCS)) $(ZIP_LINUX_OBJS) -lm
	$(ROOT)/bin/folder_comment_test

.PHONY: test-folder-place
test-folder-place: bin
	$(CC) $(CFLAGS) -o $(ROOT)/bin/folder_place_test \
		$(ROOT)/tests/folder_place_test.c $(ROOT)/src/shell/folder_place.c
	$(ROOT)/bin/folder_place_test

.PHONY: test-editor
test-editor: bin $(MGRX_X11_LIB) $(PC8X14T_LINUX_O) test-save
	$(CC) $(filter-out -I$(MGRX)/include,$(CFLAGS)) -o $(ROOT)/bin/editor_wrap_test \
		$(ROOT)/tests/editor_wrap_test.c $(ROOT)/src/apps/editor/buffer.c
	$(ROOT)/bin/editor_wrap_test
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/editor_font_test \
		$(ROOT)/tests/editor_font_test.c $(PC8X14T_LINUX_O) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lm
	$(ROOT)/bin/editor_font_test

.PHONY: test-editor-view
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
		$(ROOT)/src/host/document.c \
		$(filter-out tests/fs_test.c,$(FS_TEST_SRCS)) $(ZIP_LINUX_OBJS) -lm
	$(ROOT)/bin/editor_fileio_test

.PHONY: test-run
test-run: bin
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/run_test $(ROOT)/tests/run_test.c
	$(ROOT)/bin/run_test

.PHONY: test-run-dos
test-run-dos: $(CWSDPMI) bin
	mkdir -p $(ROOT)/build/dos-launch-test
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=__crt0_glob_function,--wrap=getch,--wrap=kbhit \
		-o $(ROOT)/bin/LAUNTEST.EXE \
		$(ROOT)/src/launch/launch.c $(ROOT)/tests/launch_keys.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c \
		$(ROOT)/src/platform/power_dos.c
	$(DJGPP_STUBEDIT) $(ROOT)/bin/LAUNTEST.EXE minstack=$(DOS_LAUNCHER_MINSTACK)
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/build/dos-launch-test/FINDUI.EXE $(ROOT)/tests/launch_worker.c
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh LAUNTEST.EXE LAUNCH.OUT --log $(ROOT)/build/dos-launch-test/FINDUI.EXE

.PHONY: test-power-dos
test-power-dos: $(CWSDPMI) bin
	mkdir -p $(ROOT)/build/power-test
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=__crt0_glob_function,--wrap=plat_power_reboot,--wrap=plat_power_off,--wrap=plat_power_flush \
		-o $(ROOT)/bin/PWRTEST.EXE $(ROOT)/src/launch/launch.c \
		$(ROOT)/tests/power_launch_test.c $(ROOT)/src/platform/plat_common.c \
		$(ROOT)/src/platform/plat_dos.c
	$(DJGPP_STUBEDIT) $(ROOT)/bin/PWRTEST.EXE minstack=$(DOS_LAUNCHER_MINSTACK)
	$(DJGPP_CC) $(CFLAGS) -DPOWER_TEST_WORKER -o $(ROOT)/build/power-test/FINDUI.EXE \
		$(ROOT)/tests/power_launch_test.c
	DOS_TEST_TARGET=$@ sh $(ROOT)/scripts/run-power-test.sh

.PHONY: test-session
test-session: bin
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/session_test \
		$(ROOT)/tests/session_test.c $(ROOT)/src/fs/path.c $(ROOT)/src/ui/ui_window.c $(ROOT)/src/shell/window.c \
		$(ROOT)/src/apps/editor/state.c
	$(ROOT)/bin/session_test
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/session_quit_test \
		$(ROOT)/tests/session_quit_test.c $(ROOT)/src/apps/editor/editor.c $(ROOT)/src/apps/editor/buffer.c
	$(ROOT)/bin/session_quit_test

.PHONY: test-settings
test-settings: bin $(ICONS_H)
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=app_catalog_read -o $(ROOT)/bin/settings_test \
		$(ROOT)/tests/settings_test.c $(ROOT)/src/shell/prefs.c \
		$(ROOT)/src/platform/timezone.c \
		$(ROOT)/src/apps/editor/wrapset.c $(ROOT)/src/apps/sound/soundset.c \
		$(ROOT)/src/apps/sound/audioset.c \
		$(ROOT)/src/host/app_storage.c $(ROOT)/src/fs/ini.c \
		$(ROOT)/src/host/app_catalog.c \
		$(ROOT)/src/fs/error.c \
		$(ROOT)/src/shell/first_use.c \
		$(ROOT)/src/saver/saver.c \
		$(ROOT)/src/saver/dvd.c \
		$(ROOT)/src/shell/session.c $(ROOT)/src/fs/path.c \
		$(ROOT)/src/platform/ftp_net.c $(ROOT)/src/res/icons.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_input.c \
		$(ROOT)/src/ui/ui_keyboard.c $(ROOT)/src/ui/ui_field.c \
		$(ROOT)/src/ui/ui_window.c $(ROOT)/src/ui/ui_scroll.c \
		$(ROOT)/src/ui/ui_wheel.c $(ROOT)/src/ui/datetime.c \
		$(ROOT)/src/fileui/fields.c \
		$(ROOT)/src/ui/ui_controls.c
	$(ROOT)/bin/settings_test

.PHONY: test-mixer
test-mixer: bin
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/mixer_test \
		$(ROOT)/tests/mixer_test.c $(ROOT)/src/apps/mixer/mixer.c \
		$(ROOT)/src/apps/mixer/mixer_host.c $(ROOT)/src/apps/sound/volume.c
	$(ROOT)/bin/mixer_test
	$(CC) $(CFLAGS) -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/mixer_linux_test \
		$(ROOT)/tests/mixer_linux_test.c $(ROOT)/src/platform/plat_audio_linux.c \
		$(ROOT)/src/apps/sound/volume.c
	$(ROOT)/bin/mixer_linux_test

.PHONY: test-calc
test-calc: bin $(PC8X14T_LINUX_O)
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/calc_test $(ROOT)/tests/calc_test.c \
		$(ROOT)/src/host/activity.c $(ROOT)/src/apps/help/topics.c \
		$(ROOT)/src/ui/ui_controls.c $(ROOT)/src/ui/ui_draw.c \
		$(ROOT)/src/ui/damage.c $(PC8X14T_LINUX_O)
	$(ROOT)/bin/calc_test

CALC_TEST_DOS_OBJS := $(filter-out $(ROOT)/build/dos/shell/main.o,$(DOS_OBJS))
CALC_TEST_ROOT := $(ROOT)/build/dos/calc-test
CALC_TEST_APPS := $(CALC_TEST_ROOT)/APPS
CALC_TEST_BUNDLE ?= $(CALC_DIR)

$(CALC_TEST_APPS)/CHECK.APP/MAIN.APP: tests/calc_sdk/fixture.c tests/calc_sdk/manifest.ini tests/calc_sdk/Makefile sdk/app.mk sdk/finder_app.h sdk/export.py sdk/package.py scripts/dxe_unres.py src/host/app_imports.h
	$(PYTHON) $(ROOT)/sdk/export.py $(ROOT) $(CALC_TEST_ROOT)/sdk.zip
	$(PYTHON) -m zipfile -e $(CALC_TEST_ROOT)/sdk.zip $(CALC_TEST_ROOT)/sdk
	mkdir -p $(CALC_TEST_ROOT)/standalone
	cp tests/calc_sdk/fixture.c tests/calc_sdk/manifest.ini tests/calc_sdk/Makefile $(CALC_TEST_ROOT)/standalone/
	$(MAKE) -C $(CALC_TEST_ROOT)/standalone SDK_DIR=$(CALC_TEST_ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp APP_CPPFLAGS=-DFIXTURE_EXTENDED BUILD_DIR=$(CALC_TEST_ROOT)/work BUNDLE_DIR=$(@D) check
	printf A > $(@D)/DEMO.TXT

$(CALC_TEST_APPS)/PEER.APP/MAIN.APP: $(CALC_TEST_APPS)/CHECK.APP/MAIN.APP tests/tests.mk
	$(MAKE) -C $(CALC_TEST_ROOT)/standalone APP_ID=PEER SDK_DIR=$(CALC_TEST_ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(CALC_TEST_ROOT)/peer BUNDLE_DIR=$(@D) check
	printf B > $(@D)/DEMO.TXT

$(CALC_TEST_APPS)/WRONG.APP/MAIN.APP: tests/calc_sdk/fixture.c tests/calc_sdk/manifest.ini tests/calc_sdk/Makefile sdk/app.mk sdk/finder_app.h
	$(MAKE) -C tests/calc_sdk APP_ID=WRONG APP_CPPFLAGS=-DFIXTURE_ABI=2 SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(CALC_TEST_ROOT)/wrong BUNDLE_DIR=$(@D) all
	printf A > $(@D)/DEMO.TXT

$(CALC_TEST_APPS)/IMPORT.APP/MAIN.APP: tests/calc_sdk/fixture.c tests/calc_sdk/manifest.ini tests/calc_sdk/Makefile tests/calc_sdk/rejected_imports.h sdk/app.mk sdk/finder_app.h
	$(MAKE) -C tests/calc_sdk APP_ID=IMPORT APP_CPPFLAGS=-DFIXTURE_FORBIDDEN_IMPORT SDK_IMPORTS=$(ROOT)/tests/calc_sdk/rejected_imports.h SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(CALC_TEST_ROOT)/import BUNDLE_DIR=$(@D) all
	printf A > $(@D)/DEMO.TXT

$(CALC_TEST_APPS)/FAILINIT.APP/MAIN.APP: tests/calc_sdk/fixture.c tests/calc_sdk/manifest.ini tests/calc_sdk/Makefile sdk/app.mk sdk/finder_app.h
	$(MAKE) -C tests/calc_sdk APP_ID=FAILINIT APP_CPPFLAGS=-DFIXTURE_INIT_FAIL SDK_DIR=$(ROOT)/sdk DJGPP_ROOT=$(ROOT)/tools/djgpp BUILD_DIR=$(CALC_TEST_ROOT)/failinit BUNDLE_DIR=$(@D) all

.PHONY: test-calc-dxe
test-calc-dxe: $(HELP_ZIP) $(CALC_BUNDLE) $(MIXER_BUNDLE) $(CALC_TEST_APPS)/CHECK.APP/MAIN.APP $(CALC_TEST_APPS)/PEER.APP/MAIN.APP $(CALC_TEST_APPS)/WRONG.APP/MAIN.APP $(CALC_TEST_APPS)/IMPORT.APP/MAIN.APP $(CALC_TEST_APPS)/FAILINIT.APP/MAIN.APP $(CWSDPMI) $(MGRX_DJ_LIB) $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A)
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -Wl,--gc-sections -o $(ROOT)/bin/CALCTEST.EXE \
		$(ROOT)/tests/calc_dxe_dos_test.c $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) \
		$(ZIP_DOS_OBJS) $(CPUID_DOS_A) -L$(MGRX)/lib/dj2 -lmgrx -lm
	mkdir -p $(CALC_TEST_APPS)/CALC.APP
	cp "$(CALC_TEST_BUNDLE)/MAIN.APP" "$(CALC_TEST_BUNDLE)/MANIFEST.INI" $(CALC_TEST_APPS)/CALC.APP/
	$(PYTHON) $(ROOT)/tests/calc_sdk/negative_images.py $(ROOT) $(CALC_TEST_APPS)
	mkdir -p $(CALC_TEST_ROOT)/PICKLOC $(CALC_TEST_ROOT)/PICKZIP
	printf L > $(CALC_TEST_ROOT)/PICKLOC/PICK.TXT
	printf Z > $(CALC_TEST_ROOT)/PICKZIP/PICK.TXT
	$(PYTHON) -m zipfile -c $(CALC_TEST_ROOT)/PICKER.ZIP $(CALC_TEST_ROOT)/PICKZIP/PICK.TXT
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh CALCTEST.EXE CALCDXE.OUT "" "" $(CALC_TEST_APPS) $(MIXER_DIR) \
		$(CALC_TEST_ROOT)/PICKLOC $(CALC_TEST_ROOT)/PICKER.ZIP $(HELP_ZIP)
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh CALCTEST.EXE CALCDXE.OUT handoff "" $(CALC_TEST_APPS)

PICTURE_APP_TEST := $(ROOT)/build/dos/picture-app-test
EDITOR_APP_TEST := $(ROOT)/build/dos/editor-app-test

.PHONY: test-app-memory
test-app-memory: $(HELP_ZIP) $(MGRX_X11_LIB) $(LINUX_OBJS) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) $(GM_LINUX_OBJ) $(NUKED_OBJ) $(IBXM_LINUX_OBJ) $(JPEG_LINUX_A) $(TIFF_LINUX_A) $(CPUID_LINUX_A)
	$(CC) $(CFLAGS) -D__XWIN__ -Wl,--wrap=GrCreateFrameContext,--wrap=GrSleep,--wrap=XSetSelectionOwner \
		-o $(ROOT)/bin/app_memory_test tests/app_memory_test.c \
		$(filter-out $(ROOT)/build/linux/shell/main.o,$(LINUX_OBJS)) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) \
		$(GM_LINUX_OBJ) $(NUKED_OBJ) $(IBXM_LINUX_OBJ) $(JPEG_LINUX_A) $(TIFF_LINUX_A) $(CPUID_LINUX_A) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lasound $(call ftp_libs,linux) -lpthread -lm
	dir=$$(mktemp -d $(ROOT)/build/app-memory-XXXXXX) && timeout 45 $(ROOT)/bin/app_memory_test "$$dir"

.PHONY: test-app-memory-dos
test-app-memory-dos: $(HELP_ZIP) $(VIEWER_BUNDLE) $(EDITOR_BUNDLE) $(PICTURE_BUNDLE) $(PIC_DXES) $(CWSDPMI) $(MGRX_DJ_LIB) $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A)
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -Wl,--gc-sections -o $(ROOT)/bin/APPMEM.EXE \
		tests/app_memory_test.c $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) \
		$(ZIP_DOS_OBJS) $(CPUID_DOS_A) -L$(MGRX)/lib/dj2 -lmgrx -lm
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh APPMEM.EXE APPMEM.OUT "" "" $(ROOT)/bin/APPS \
		$(ROOT)/bin/MODULES $(HELP_ZIP)

.PHONY: test-picture-app-dos
test-picture-app-dos: $(VIEWER_BUNDLE) $(PICTURE_BUNDLE) $(CALC_TEST_APPS)/CHECK.APP/MAIN.APP $(PIC_DXES) $(CWSDPMI) $(MGRX_DJ_LIB) $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A)
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -Wl,--gc-sections,--wrap=stat,--wrap=app_connection_document_path -o $(ROOT)/bin/PICAPP.EXE \
		$(ROOT)/tests/picture_app_dos_test.c $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) \
		$(ZIP_DOS_OBJS) $(CPUID_DOS_A) -L$(MGRX)/lib/dj2 -lmgrx -lm
	mkdir -p $(PICTURE_APP_TEST)/APPS/VIEWER.APP
	cp $(VIEWER_BUNDLE) $(PICTURE_APP_TEST)/APPS/VIEWER.APP/
	mkdir -p $(PICTURE_APP_TEST)/APPS/PICTURE.APP
	cp $(PICTURE_BUNDLE) $(PICTURE_APP_TEST)/APPS/PICTURE.APP/
	mkdir -p $(PICTURE_APP_TEST)/ARTVIEW.APP
	cp $(CALC_TEST_APPS)/CHECK.APP/MAIN.APP $(CALC_TEST_APPS)/CHECK.APP/DEMO.TXT $(PICTURE_APP_TEST)/ARTVIEW.APP/
	printf '[App]\nName=Alternate Viewer\nExtensions=PNG\n[Icons]\nPNG=sketch\n' > $(PICTURE_APP_TEST)/ARTVIEW.APP/MANIFEST.INI
	cp $(ROOT)/gfx/icons/document.png $(PICTURE_APP_TEST)/LOCAL.PNG
	cp $(PICTURE_APP_TEST)/LOCAL.PNG $(PICTURE_APP_TEST)/OTHER.PNG
	$(PYTHON) -m zipfile -c $(PICTURE_APP_TEST)/NESTED.ZIP $(PICTURE_APP_TEST)/LOCAL.PNG
	$(PYTHON) -m zipfile -c $(PICTURE_APP_TEST)/PICS.ZIP $(PICTURE_APP_TEST)/LOCAL.PNG $(PICTURE_APP_TEST)/NESTED.ZIP
	$(PYTHON) tests/jpeg_fixture.py $(PICTURE_APP_TEST)/JPEG
	$(PYTHON) -m zipfile -c $(PICTURE_APP_TEST)/JPEG/PREVIEW.ZIP $(PICTURE_APP_TEST)/JPEG/GRAY.JPG
	DOS_PLATFORM_TIMEOUT=240 DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh PICAPP.EXE PICAPP.OUT "" "" $(PICTURE_APP_TEST)/APPS \
		$(ROOT)/bin/MODULES $(PICTURE_APP_TEST)/LOCAL.PNG $(PICTURE_APP_TEST)/OTHER.PNG \
		$(PICTURE_APP_TEST)/PICS.ZIP $(PICTURE_APP_TEST)/ARTVIEW.APP $(PICTURE_APP_TEST)/JPEG

.PHONY: test-editor-app-dos
test-editor-app-dos: $(EDITOR_BUNDLE) $(CWSDPMI) $(MGRX_DJ_LIB) $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A)
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -Wl,--gc-sections,--wrap=fileui_pick_save,--wrap=ui_confirm,--wrap=ui_confirm3 \
		-o $(ROOT)/bin/EDAPP.EXE $(ROOT)/tests/editor_app_dos_test.c $(CALC_TEST_DOS_OBJS) \
		$(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A) -L$(MGRX)/lib/dj2 -lmgrx -lm
	mkdir -p $(EDITOR_APP_TEST)/APPS/EDITOR.APP
	cp $(EDITOR_BUNDLE) $(EDITOR_APP_TEST)/APPS/EDITOR.APP/
	printf local > $(EDITOR_APP_TEST)/LOCAL.LOG
	printf zip > $(EDITOR_APP_TEST)/MEMBER.DOC
	printf '\320\317\021\340\241\261\032\341' > $(EDITOR_APP_TEST)/BINARY.DOC
	$(PYTHON) -m zipfile -c $(EDITOR_APP_TEST)/TEXTS.ZIP $(EDITOR_APP_TEST)/MEMBER.DOC
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh EDAPP.EXE EDAPP.OUT "" "" $(EDITOR_APP_TEST)/APPS \
		$(EDITOR_APP_TEST)/LOCAL.LOG $(EDITOR_APP_TEST)/BINARY.DOC $(EDITOR_APP_TEST)/TEXTS.ZIP

SOUND_APP_TEST := $(ROOT)/build/dos/sound-app-test

.PHONY: test-sound-app-dos
test-sound-app-dos: $(CALC_TEST_APPS)/PEER.APP/MAIN.APP $(SOUND_BUNDLE) $(SND_DXES) $(CWSDPMI) $(MGRX_DJ_LIB) $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A)
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -Wl,--gc-sections,--wrap=plat_audio_write,--wrap=stat \
		-o $(ROOT)/bin/SNDAPP.EXE $(ROOT)/tests/sound_app_dos_test.c $(CALC_TEST_DOS_OBJS) \
		$(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A) -L$(MGRX)/lib/dj2 -lmgrx -lm
	mkdir -p $(SOUND_APP_TEST)/APPS/SOUND.APP
	cp $(SOUND_BUNDLE) $(SOUND_APP_TEST)/APPS/SOUND.APP/
	mkdir -p $(SOUND_APP_TEST)/APPS/PEER.APP $(SOUND_APP_TEST)/APPS/OWNER.APP
	cp $(CALC_TEST_APPS)/PEER.APP/MANIFEST.INI $(CALC_TEST_APPS)/PEER.APP/MAIN.APP $(SOUND_APP_TEST)/APPS/PEER.APP/
	cp $(CALC_TEST_APPS)/PEER.APP/MANIFEST.INI $(CALC_TEST_APPS)/PEER.APP/MAIN.APP $(SOUND_APP_TEST)/APPS/OWNER.APP/
	printf X > $(SOUND_APP_TEST)/APPS/PEER.APP/DEMO.TXT
	printf Y > $(SOUND_APP_TEST)/APPS/OWNER.APP/DEMO.TXT
	$(PYTHON) -c 'from pathlib import Path; import sys; Path(sys.argv[1]).write_bytes(bytes.fromhex("4d546864000000060000000100604d54726b0000000d00903c648740803c0000ff2f00"))' $(SOUND_APP_TEST)/TONE.MID
	$(PYTHON) -c 'import math, struct, sys, wave; w = wave.open(sys.argv[1], "wb"); w.setparams((1, 2, 22050, 0, "NONE", "")); w.writeframes(b"".join(struct.pack("<h", int(4000 * math.sin(i * 2 * math.pi / 50))) for i in range(50)) * 4410); w.close()' $(SOUND_APP_TEST)/TONE.WAV
	# MPEG-1 Layer III silence, 32 kbps mono at 48 kHz, 96-byte frames.
	$(PYTHON) -c 'from pathlib import Path; import sys; Path(sys.argv[1]).write_bytes((bytes.fromhex("fffb14c4") + bytes(92)) * 8)' $(SOUND_APP_TEST)/RATE48.MP3
	$(PYTHON) -m zipfile -c $(SOUND_APP_TEST)/TONES.ZIP $(SOUND_APP_TEST)/TONE.WAV
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh SNDAPP.EXE SNDAPP.OUT "" "" $(SOUND_APP_TEST)/APPS \
		$(ROOT)/bin/MODULES $(SOUND_APP_TEST)/TONE.WAV $(SOUND_APP_TEST)/TONES.ZIP $(SOUND_APP_TEST)/RATE48.MP3 $(SOUND_APP_TEST)/TONE.MID

CD_APP_TEST := $(ROOT)/build/dos/cd-app-test

.PHONY: test-cd-app-dos
test-cd-app-dos: $(CD_BUNDLE) $(CWSDPMI) $(MGRX_DJ_LIB) $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A)
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -Wl,--gc-sections \
		-o $(ROOT)/bin/CDAPP.EXE $(ROOT)/tests/cd_app_dos_test.c $(CALC_TEST_DOS_OBJS) \
		$(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A) -L$(MGRX)/lib/dj2 -lmgrx -lm
	mkdir -p $(CD_APP_TEST)/APPS/CDPLAYER.APP
	cp $(CD_BUNDLE) $(CD_APP_TEST)/APPS/CDPLAYER.APP/
	$(PYTHON) $(ROOT)/tests/cd_fixture.py $(CD_APP_TEST)
	DOS_TEST_MOUNT_CD=1 DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh CDAPP.EXE CDAPP.OUT "" "" $(CD_APP_TEST)/APPS \
		$(CD_APP_TEST)/AUDIO.CUE $(CD_APP_TEST)/AUDIO.BIN

.PHONY: test-menu
test-menu: bin
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=plat_msec -o $(ROOT)/bin/menu_blink_test \
		$(ROOT)/tests/menu_blink_test.c $(ROOT)/src/ui/ui_menu.c $(ROOT)/src/ui/datetime.c \
		$(ROOT)/src/platform/perf.c $(ROOT)/src/platform/plat_common.c
	$(ROOT)/bin/menu_blink_test

# Link the toolkit without Finder, editor, or gallery application stubs.
UI_HANDLERS_TEST_OBJS := $(filter-out $(ROOT)/build/linux/shell/% $(ROOT)/build/linux/uitest/% $(ROOT)/build/linux/ui/ui_core.o $(ROOT)/build/linux/platform/cpuid_name.o,$(UITEST_LINUX_OBJS)) $(PC8X14T_LINUX_O)
UI_TOOLKIT_TEST_OBJS := $(filter-out $(ROOT)/build/linux/fileui/% $(ROOT)/build/linux/fs/%,$(UI_HANDLERS_TEST_OBJS))
.PHONY: test-ui-handlers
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

.PHONY: test-kbd
test-kbd: $(KBDHOOK_H) bin
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/bin/KBDTEST.EXE \
		$(ROOT)/tests/kbd_dos.c $(ROOT)/src/platform/kbd_dos.c
	$(ROOT)/scripts/run-kbd-test.sh

.PHONY: test-audio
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

.PHONY: test-snddxe
test-snddxe: $(CWSDPMI) bin $(SND_DXES)
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/SNDTEST.EXE \
		$(ROOT)/tests/snddxe_dos_test.c \
		$(ROOT)/src/apps/sound/snddxe.c \
		$(ROOT)/src/apps/sound/mp3tags.c \
		$(ROOT)/src/platform/dxe_dos.c \
		$(ROOT)/src/platform/plat_memory.c \
		$(ROOT)/src/platform/plat_common.c \
		$(ROOT)/src/platform/plat_dos.c
	$(ROOT)/scripts/run-snddxe-test.sh

.PHONY: test-audio-dos
test-audio-dos: $(CWSDPMI) bin $(IBXM_DOS_OBJ) $(ROOT)/build/dos/apps/sound/moddec.o
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections -Wl,--gc-sections \
		-o $(ROOT)/bin/AUDTEST.EXE $(ROOT)/tests/audio_dos_test.c \
		$(ROOT)/src/platform/plat_audio_dos.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c \
		$(ROOT)/src/platform/plat_memory.c $(IBXM_DOS_OBJ) $(ROOT)/build/dos/apps/sound/moddec.o
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh AUDTEST.EXE AUDIO.OUT

.PHONY: test-picture
test-picture: bin $(JPEG_LINUX_A) $(TIFF_LINUX_A)
	$(PYTHON) tests/jpeg_fixture.py $(ROOT)/build/jpeg-test
	$(CC) -std=gnu11 -Wall -Wextra -Wshadow -Wmissing-prototypes \
		-Wstrict-prototypes -Werror=implicit-function-declaration \
		-fno-common -O2 -I$(ROOT)/src \
		-o $(ROOT)/bin/picture_prog_test \
		$(ROOT)/tests/picture_prog_test.c $(ROOT)/src/apps/picture/picprog.c
	$(ROOT)/bin/picture_prog_test
	$(CC) -std=gnu11 -Wall -Wextra -Wshadow -Wmissing-prototypes \
		-Wstrict-prototypes -Werror=implicit-function-declaration \
		-fno-common -O2 -I$(ROOT)/src -I$(ROOT)/third_party/stb \
		-I$(JPEG_DIR) -I$(TIFF_COMPAT) -I$(TIFF_DIR) \
		-DPCD_EXAMPLE=\"$(ROOT)/docs/references/formats/example.pcd\" \
		-Wl,--wrap=tmpfile,--wrap=fclose,--wrap=fread -o $(ROOT)/bin/picture_test \
		$(ROOT)/tests/picture_test.c $(ROOT)/src/apps/picture/picload.c \
		$(ROOT)/src/apps/picture/picdxe.c \
		$(ROOT)/src/apps/picture/picprog.c \
		$(ROOT)/src/platform/plat_memory.c \
		$(ROOT)/src/apps/picture/picmeta.c \
		$(addprefix $(ROOT)/,$(PIC_CODEC_SRCS)) \
		$(JPEG_LINUX_A) $(TIFF_LINUX_A) -lm
	$(ROOT)/bin/picture_test

PIC_TEST_DOS_OBJS := $(addprefix $(ROOT)/build/dos/, \
    apps/picture/picload.o apps/picture/picdxe.o apps/picture/picprog.o apps/picture/picmeta.o \
    platform/dxe_dos.o platform/plat_memory.o)

.PHONY: test-picdxe
test-picdxe: $(CWSDPMI) $(PIC_DXES) $(PIC_TEST_DOS_OBJS)
	$(DJGPP_CC) $(CFLAGS) -Wl,--gc-sections -DPCD_EXAMPLE=\"EXAMPLE.PCD\" \
		-o $(ROOT)/bin/PICTEST.EXE $(ROOT)/tests/picture_test.c $(PIC_TEST_DOS_OBJS) -lm
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh PICTEST.EXE PICDXE.OUT "" \
		$(ROOT)/docs/references/formats/example.pcd $(ROOT)/bin/MODULES

ZIP_LFN_DOS_OBJS := $(addprefix $(ROOT)/build/dos/, \
    fs/error.o fs/path.o fs/volume.o fs/folder.o fs/cdaudio.o fs/description.o fs/ops.o fs/trash.o fs/zipfs.o fs/search.o \
    platform/plat_common.o platform/perf.o platform/plat_dos.o platform/plat_memory.o platform/kbd_dos.o) $(ZIP_DOS_OBJS)

.PHONY: test-zip-lfn
test-zip-lfn: bin $(ZIP_LFN_DOS_OBJS)
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/bin/ziplfn.exe \
		$(ROOT)/tests/zip_lfn_dos_test.c $(ZIP_LFN_DOS_OBJS) -lm
	$(ROOT)/scripts/run-zip-lfn-test.sh

.PHONY: test-save-dos
test-save-dos: bin $(ZIP_LFN_DOS_OBJS)
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/bin/SAVETEST.EXE \
		$(ROOT)/tests/save_test.c $(ROOT)/src/host/document.c \
		$(ROOT)/src/apps/editor/fileio.c $(ROOT)/src/apps/editor/buffer.c \
		$(ZIP_LFN_DOS_OBJS) -lm
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh SAVETEST.EXE SAVE.OUT

.PHONY: test-picture-info
test-picture-info: bin
	$(CC) $(CFLAGS) -O0 -D__XWIN__ -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/picture_info_test \
		$(ROOT)/tests/picture_info_test.c $(ROOT)/src/apps/picture/picmeta.c $(ROOT)/src/platform/perf.c
	$(ROOT)/bin/picture_info_test

.PHONY: test-sound-info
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

.PHONY: test-damage
test-damage: bin
	$(CC) $(CFLAGS) -o $(ROOT)/bin/damage_test \
		$(ROOT)/tests/damage_test.c $(ROOT)/src/ui/damage.c
	$(ROOT)/bin/damage_test

.PHONY: test-progress
test-progress: bin
	$(CC) $(CFLAGS) -o $(ROOT)/bin/progress_fill_test \
		$(ROOT)/tests/progress_fill_test.c
	$(ROOT)/bin/progress_fill_test
	$(CC) $(CFLAGS) -D__XWIN__ -ffunction-sections -fdata-sections -Wl,--gc-sections \
		-o $(ROOT)/bin/ui_progress_test tests/ui_progress_test.c
	$(ROOT)/bin/ui_progress_test

.PHONY: test-platform
test-platform: bin
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/platform_backend_test \
		$(ROOT)/tests/platform_backend_test.c $(ROOT)/src/platform/plat_memory.c \
		$(ROOT)/src/platform/plat_input.c
	$(ROOT)/bin/platform_backend_test
	$(CC) $(CFLAGS) -D__XWIN__ -o $(ROOT)/bin/keyboard_backend_test \
		$(ROOT)/tests/keyboard_backend_test.c $(ROOT)/src/ui/ui_keyboard.c
	$(ROOT)/bin/keyboard_backend_test

# Mock input interrupts and timing only. The allocator uses real DPMI services.
.PHONY: test-platform-dos
test-platform-dos: bin
	mkdir -p $(ROOT)/build/platform-test-objects
	$(DJGPP_CC) $(CFLAGS) -D__dpmi_int=backend_test_interrupt \
		-Duclock=backend_clock -D__dpmi_yield=backend_yield -c \
		$(ROOT)/src/platform/plat_input.c -o $(ROOT)/build/platform-test-objects/input.o
	$(DJGPP_CC) $(CFLAGS) -o $(ROOT)/bin/PLATTEST.EXE \
		$(ROOT)/tests/platform_backend_test.c $(ROOT)/src/platform/plat_memory.c \
		$(ROOT)/build/platform-test-objects/input.o
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=__dpmi_get_memory_information,--wrap=__dpmi_get_capabilities \
		-Wl,--wrap=__dpmi_get_free_memory_information,--wrap=__dpmi_allocate_memory \
		-o $(ROOT)/bin/MEMTEST.EXE $(ROOT)/tests/memory_dos_test.c \
		$(ROOT)/src/platform/plat_memory.c $(ROOT)/src/platform/plat_dos.c \
		$(ROOT)/src/platform/plat_common.c
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh MEMTEST.EXE MEMORY.OUT

.PHONY: test-volume-dos
test-volume-dos: bin
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=plat_list_drives,--wrap=plat_drive_kind \
		-Wl,--wrap=_is_cdrom_drive,--wrap=_dos_getdiskfree,--wrap=findfirst,--wrap=__dpmi_int \
		-o $(ROOT)/bin/VOLTEST.EXE $(ROOT)/tests/volume_dos_test.c \
		$(ROOT)/src/fs/volume.c $(ROOT)/src/fs/error.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh VOLTEST.EXE VOLUME.OUT
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=biosequip,--wrap=_is_cdrom_drive \
		-Wl,--wrap=getmntent,--wrap=__dpmi_int \
		-o $(ROOT)/bin/DRIVTEST.EXE $(ROOT)/tests/drive_dos_test.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh DRIVTEST.EXE DRIVE.OUT

.PHONY: test-cd-dos
test-cd-dos: bin
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=_is_cdrom_drive,--wrap=__dpmi_int \
		-o $(ROOT)/bin/CDTEST.EXE $(ROOT)/tests/cd_dos_test.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh CDTEST.EXE CD.OUT

.PHONY: test-rescan-dos
test-rescan-dos: bin
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections \
		-o $(ROOT)/bin/RESCAN.EXE $(ROOT)/tests/rescan_dos_test.c \
		$(ROOT)/src/platform/plat_common.c $(ROOT)/src/platform/plat_dos.c
	$(ROOT)/scripts/run-rescan-test.sh

.PHONY: test-plat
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

PRP_TEST_SRCS := $(PRP_SRCS) src/apps/kyushiki/kyu_common.c

.PHONY: test-prp
test-prp: bin $(ROOT)/build/ftp-linux/ready
	$(CC) $(CFLAGS) $(FTP_CURL_INC) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/prp_test tests/prp_test.c \
		$(PRP_TEST_SRCS) src/platform/plat_memory.c
	$(ROOT)/bin/prp_test

.PHONY: test-websocket
test-websocket: bin $(ROOT)/build/ftp-linux/ready
	$(CC) $(CFLAGS) $(FTP_CURL_INC) -ffunction-sections -fdata-sections \
		-Wl,--gc-sections -o $(ROOT)/bin/websocket_test tests/websocket_test.c $(PRP_TEST_SRCS) \
		src/net/ftp.c src/platform/ftp_net.c src/platform/plat_common.c src/platform/plat_memory.c \
		$(call ftp_libs,linux) -lpthread -lm
	$(PYTHON) tests/websocket_fixture.py $(ROOT)/bin/websocket_test

# The live Level 1 checks use the reference server on loopback only.
ifeq ($(PRP_REFERENCE),1)
KYU_REFERENCE := -DPRP_REFERENCE -I$(ROOT)/third_party/stb tests/prp_reference.c \
    $(addprefix src/apps/picture/,picload.c picprog.c pic_stb.c pic_jpeg.c) -I$(JPEG_DIR) $(JPEG_LINUX_A)
test-kyushiki: test-prp $(JPEG_LINUX_A)
endif

.PHONY: test-kyushiki
test-kyushiki: bin $(ROOT)/build/ftp-linux/ready
	$(CC) $(CFLAGS) $(FTP_CURL_INC) -DFINDER_INSTALL -ffunction-sections -fdata-sections \
		-Wl,--gc-sections,--wrap=app_storage_commit,--wrap=fwrite,--wrap=fread,--wrap=fclose -o $(ROOT)/bin/kyushiki_test \
		tests/kyushiki_test.c $(KYU_REFERENCE) \
		$(KYU_CORE_SRCS) $(PRP_SRCS) src/apps/kyushiki/kyu_profiles.c \
		src/fs/path.c src/fs/ops.c src/fs/folder.c src/fs/error.c \
		src/host/app_storage.c src/platform/plat_memory.c $(ROOT)/src/fs/ini.c \
		$(call ftp_libs,linux) -lpthread -lm
	$(ROOT)/bin/kyushiki_test

KYU_APP_TEST := $(ROOT)/build/dos/kyushiki-app-test

.PHONY: test-kyushiki-dos test-kyushiki-swap-dos kyushiki-dos-fixture
kyushiki-dos-fixture: $(KYU_BUNDLE) $(PIC_DIR)/STB.DXE $(PIC_DIR)/JPEG.DXE $(CWSDPMI) $(MGRX_DJ_LIB) $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A)
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) $(FTP_CURL_INC) -isystem $(FTP_WATT)/inc \
		-Wl,--gc-sections,--wrap=finder_curl_acquire,--wrap=finder_curl_release,--wrap=finder_curl_websocket \
		-Wl,--wrap=GrAllocColor,--wrap=GrPutScanline \
		-Wl,--wrap=plat_mem_block_realloc,--wrap=pic_decode_view,--wrap=fwrite,--wrap=fread \
		-o $(ROOT)/bin/KYUAPP.EXE $(ROOT)/tests/kyushiki_app_dos_test.c $(CALC_TEST_DOS_OBJS) \
		$(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A) -L$(MGRX)/lib/dj2 -lmgrx -lm
	mkdir -p $(KYU_APP_TEST)/APPS/KYUSHIKI.APP $(KYU_APP_TEST)/MODULES/PIC
	cp $(KYU_BUNDLE) $(KYU_APP_TEST)/APPS/KYUSHIKI.APP/
	cp $(PIC_DIR)/STB.DXE $(PIC_DIR)/JPEG.DXE $(KYU_APP_TEST)/MODULES/PIC/
	cp $(ROOT)/tests/fixtures/desktop-640x480.png $(KYU_APP_TEST)/VIEW.PNG

KYU_SWAP_WIDTHS ?= 640 800 1024
test-kyushiki-swap-dos: kyushiki-dos-fixture
	$(PYTHON) tests/kyushiki_swap.py $(KYU_APP_TEST)/SWAP $(if $(filter 1,$(KYU_SWAP_LIVE)),--live)
	set -e; for width in $(KYU_SWAP_WIDTHS); do \
		DOS_PLATFORM_TIMEOUT=240 DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh KYUAPP.EXE KYUAPP.OUT "$$width" "" \
			$(KYU_APP_TEST)/APPS $(KYU_APP_TEST)/MODULES $(KYU_APP_TEST)/SWAP/S$$width.DAT; \
	done

test-kyushiki-dos: kyushiki-dos-fixture
	DOS_PLATFORM_TIMEOUT=200 DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh KYUAPP.EXE KYUAPP.OUT "" "" \
		$(KYU_APP_TEST)/APPS $(KYU_APP_TEST)/MODULES $(KYU_APP_TEST)/VIEW.PNG \
		$(ROOT)/tests/fixtures/kyushiki/TESTIMG

.PHONY: test-help
test-help: $(HELP_ZIP) $(HELP_INSTALL_H) $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -DHELP_ASSET_DIR='"$(ROOT)/assets/help"' \
		-o $(ROOT)/bin/help_test tests/help_test.c src/apps/help/markdown.c src/apps/help/topics.c \
		src/platform/plat_linux.c src/platform/plat_common.c $(ZIP_LINUX_OBJS)
	$(ROOT)/bin/help_test
	$(CC) $(CFLAGS) -DFINDER_INSTALL -o $(ROOT)/bin/help_install_test \
		tests/help_install_test.c src/apps/help/markdown.c src/apps/help/topics.c
	$(ROOT)/bin/help_install_test

.PHONY: test-help-ui
test-help-ui: $(ROOT)/build/linux/shell/window.o $(HELP_ZIP) $(MGRX_X11_LIB) $(CURSORS_H) $(ICONS_H) $(GLYPHS_H) $(UI_HANDLERS_TEST_OBJS) $(ZIP_LINUX_OBJS)
	$(CC) $(CFLAGS) -D__XWIN__ -Wl,--wrap=GrSleep,--wrap=plat_sibling_path,--wrap=ui_error -o $(ROOT)/bin/help_window_test \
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
test-ftp-dos: bin $(CWSDPMI) $(NET_DXES) $(PIC_DIR)/STB.DXE $(MGRX_DJ_LIB) $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A)
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) $(FTP_CURL_INC) -isystem $(FTP_WATT)/inc \
		-Wl,--gc-sections,--wrap=ui_confirm,--wrap=ui_draw_button \
		-Wl,--wrap=plat_local_now,--wrap=dxe_sym_sized \
		-o $(ROOT)/bin/FTPTEST.EXE tests/ftp_backend_test.c tests/websocket_test.c $(PRP_TEST_SRCS) \
		$(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A) \
		-L$(MGRX)/lib/dj2 -lmgrx -lm
	sh $(ROOT)/scripts/run-ftp-test.sh

# Opt-in only. This pilot drives the shipped launcher in a fresh DOS guest.
AUTOMATION_DIR := $(ROOT)/build/automation
export PILOT_RUNS ?= 10
.PHONY: bootstrap-automation test-editor-pilot
bootstrap-automation:
	@test "$$(uname -sm)" = "Linux x86_64" || { echo "Pilot requires Linux x86_64"; exit 1; }
	$(ROOT)/scripts/fetch.sh $(AUTOMATION_DIR)/emulator.tar.xz $$($(ROOT)/scripts/pin-lookup.sh dosbox-automation)
	tar -xJf $(AUTOMATION_DIR)/emulator.tar.xz -C $(AUTOMATION_DIR)
	$(PYTHON) -m venv $(AUTOMATION_DIR)/venv
	$(AUTOMATION_DIR)/venv/bin/python -m pip install dosbox-mcp==0.2.4 mcp==2.3.0 Pillow==12.3.0

test-editor-pilot: dos-runtime
	@test -x $(AUTOMATION_DIR)/venv/bin/dosbox-mcp || { echo "Run make bootstrap-automation first"; exit 1; }
	$(AUTOMATION_DIR)/venv/bin/python tests/editor_pilot.py \
	    --emulator $(AUTOMATION_DIR)/dosbox-automation-0.85.1-7567ec4-linux-x86_64/dosbox-automation \
	    --runs "$$PILOT_RUNS"

.PHONY: test-smoke test-workflows test-ui-regression
test-smoke: dos-runtime
test-workflows: dos-runtime
test-ui-regression: dos-runtime
test-smoke test-workflows test-ui-regression:
	@test -x $(AUTOMATION_DIR)/venv/bin/dosbox-mcp || { echo "Run make bootstrap-automation first"; exit 1; }
	$(AUTOMATION_DIR)/venv/bin/python tests/smoke.py $@ \
	    --emulator $(AUTOMATION_DIR)/dosbox-automation-0.85.1-7567ec4-linux-x86_64/dosbox-automation

INI_TEST_SRCS := $(ROOT)/tests/ini_test.c $(ROOT)/src/fs/ini.c
INI_TEST_WRAP := -Wl,--wrap=fclose,--wrap=rename

.PHONY: test-ini test-ini-dos
test-ini: bin
	$(CC) $(CFLAGS) $(INI_TEST_WRAP) -o $(ROOT)/bin/ini_test $(INI_TEST_SRCS)
	@dir=$$(mktemp -d) && trap 'rm -rf "$$dir"' EXIT && \
		cd "$$dir" && $(ROOT)/bin/ini_test

test-ini-dos: $(CWSDPMI) bin
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) $(INI_TEST_WRAP) \
		-o $(ROOT)/bin/INITEST.EXE $(INI_TEST_SRCS)
	DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh INITEST.EXE INI.OUT

# Independent hash probes use the same pinned libraries as Video Player.
VIDEO_PROBE_BIN := $(ROOT)/bin/video_decode_probe

$(VIDEO_PROBE_BIN): $(ROOT)/tests/video/decode_probe.c $(ROOT)/tests/video/decode_core.c $(ROOT)/tests/video/probe_api.h $(ROOT)/tests/video/probe_alloc.c $(ROOT)/tests/video/probe_alloc.h $(VIDEO_PROBE_FFMPEG)/.ready | bin
	$(CC) -std=gnu11 -O2 -Wall -Wextra -Wshadow -Wmissing-prototypes -Wstrict-prototypes -Werror=implicit-function-declaration \
		-I$(ROOT)/third_party/ffmpeg-5.1.4 -I$(VIDEO_PROBE_FFMPEG) \
		$(ROOT)/tests/video/decode_probe.c $(ROOT)/tests/video/decode_core.c $(ROOT)/tests/video/probe_alloc.c \
		-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=posix_memalign \
		$(VIDEO_PROBE_FFMPEG)/libavformat/libavformat.a \
		$(VIDEO_PROBE_FFMPEG)/libavcodec/libavcodec.a \
		$(VIDEO_PROBE_FFMPEG)/libavutil/libavutil.a -lm -o $@

.PHONY: test-video
test-video: $(VIDEO_PROBE_BIN)
	$(PYTHON) $(ROOT)/tests/video/run_probe.py $(VIDEO_PROBE_BIN)

VIDEO_SRC := $(ROOT)/tests/video

$(VIDEO_DOS)/FFMPEG.DXE: $(VIDEO_AV)/.ready tests/video/decode_core.c tests/video/probe_api.h src/host/video_exports.h scripts/dxe_unres.py tests/tests.mk
	mkdir -p $(VIDEO_DOS)/link
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -fdata-sections -I$(ROOT)/third_party/ffmpeg-5.1.4 -I$(VIDEO_AV) -c $(VIDEO_SRC)/decode_core.c -o $(VIDEO_DOS)/decode_core.o
	cd $(VIDEO_DOS)/link && $(DXE_ENV) $(DXE3GEN) -o trial.DXE -U -E _video_probe_api \
		../decode_core.o ../ffmpeg/libavformat/libavformat.a ../ffmpeg/libavcodec/libavcodec.a ../ffmpeg/libavutil/libavutil.a
	$(DXE_ENV) $(PYTHON) scripts/dxe_unres.py --dxe3gen $(DXE3GEN) --dxe $(VIDEO_DOS)/link/trial.DXE --export _video_probe_api --host-exports $(ROOT)/src/host/video_exports.h
	cd $(VIDEO_DOS)/link && $(DXE_ENV) $(DXE3GEN) --show-unres trial.DXE > ../imports.txt
	mv $(VIDEO_DOS)/link/trial.DXE $@

.PHONY: test-video-dos
test-video-dos: $(VIDEO_DOS)/FFMPEG.DXE
	$(DJGPP_CC) $(CFLAGS) -ffunction-sections -fdata-sections -Wl,--gc-sections \
		-o $(VIDEO_DOS)/VIDTEST.EXE tests/video/dos_probe.c \
		src/platform/dxe_dos.c src/platform/plat_memory.c src/platform/plat_common.c src/platform/plat_dos.c -lm
	sh scripts/run-video-dos.sh

VIDEO_CARD_WRAP := --wrap=plat_audio_position_ms,--wrap=plat_audio_open,--wrap=plat_audio_close,--wrap=plat_audio_ready,--wrap=plat_audio_write,--wrap=plat_audio_drain,--wrap=plat_audio_pause,--wrap=plat_audio_resume
.PHONY: test-video-app
test-video-app: $(HELP_ZIP) $(MGRX_X11_LIB) $(LINUX_OBJS) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) $(GM_LINUX_OBJ) $(NUKED_OBJ) $(IBXM_LINUX_OBJ) $(JPEG_LINUX_A) $(TIFF_LINUX_A) $(CPUID_LINUX_A)
	$(CC) $(CFLAGS) -D__XWIN__ -Wl,--wrap=read,--wrap=plat_msec,$(VIDEO_CARD_WRAP),--wrap=GrCreateFrameContext,--wrap=GrSleep,--wrap=XSetSelectionOwner \
		-o $(ROOT)/bin/video_app_test tests/video_app_test.c \
		$(filter-out $(ROOT)/build/linux/shell/main.o,$(LINUX_OBJS)) $(PC8X14T_LINUX_O) $(ZIP_LINUX_OBJS) \
		$(GM_LINUX_OBJ) $(NUKED_OBJ) $(IBXM_LINUX_OBJ) $(JPEG_LINUX_A) $(TIFF_LINUX_A) $(CPUID_LINUX_A) \
		-L$(MGRX)/lib/unix -lmgrxX -lX11 -lasound $(call ftp_libs,linux) -lpthread -lm
	dir=$$(mktemp -d $(ROOT)/build/video-app-XXXXXX) && $(PYTHON) -B tests/video/stage_app.py "$$dir/dosroot/C" "$$dir/dosroot/D" && timeout 45 $(ROOT)/bin/video_app_test "$$dir"


VIDEO_STAGE := $(ROOT)/build/dos/video-app-test
.PHONY: test-video-app-dos
test-video-app-dos: $(VIDEO_BUNDLE) $(VIDEO_DXE) $(CWSDPMI) $(MGRX_DJ_LIB) $(CALC_TEST_DOS_OBJS) $(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A)
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -Wl,--gc-sections,--wrap=plat_msec,$(VIDEO_CARD_WRAP),--wrap=__dpmi_int,--wrap=__dpmi_yield \
		-o $(ROOT)/bin/VIDAPP.EXE tests/video_app_test.c $(CALC_TEST_DOS_OBJS) \
		$(PC8X14T_DOS_O) $(ZIP_DOS_OBJS) $(CPUID_DOS_A) -L$(MGRX)/lib/dj2 -lmgrx -lm
	mkdir -p $(VIDEO_STAGE)/APPS/VIDEO.APP $(VIDEO_STAGE)/MODULES/VID
	cp $(VIDEO_BUNDLE) $(VIDEO_STAGE)/APPS/VIDEO.APP/
	cp $(VIDEO_DXE) $(VIDEO_STAGE)/MODULES/VID/
	$(PYTHON) -B tests/video/stage_app.py $(VIDEO_STAGE) $(VIDEO_STAGE)/CDROM
	DOS_TEST_MOUNT_CD=directory DOS_TEST_TARGET=$@ $(ROOT)/scripts/run-platform-test.sh VIDAPP.EXE VIDAPP.OUT "" "" $(VIDEO_STAGE)/*

# Audio experiments have their own FFmpeg configuration. Keep the player silent.
VIDEO_AUDIO_LINUX := $(VIDEO_PROBE_FFMPEG)-audio
VIDEO_AUDIO_DOS := $(VIDEO_AV)-audio
VIDEO_AUDIO_SRC := tests/video/audio_probe.c tests/video/probe_alloc.c
VIDEO_AUDIO_DEPS := $(VIDEO_AUDIO_SRC) tests/video/probe_alloc.h tests/tests.mk
VIDEO_AUDIO_WRAP := -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free
VIDEO_AUDIO_BIN := $(VIDEO_PROBE_BUILD)/audio_probe
VIDEO_AUDIO_EXE := $(VIDEO_DOS)/AUDPROBE.EXE

$(VIDEO_AUDIO_LINUX)/.ready: scripts/build-video-probe-libs.sh scripts/pins.txt
	CC="$(CC)" scripts/build-video-probe-libs.sh linux audio

$(VIDEO_AUDIO_DOS)/.ready: scripts/build-video-probe-libs.sh scripts/pins.txt | $(CWSDPMI)
	scripts/build-video-probe-libs.sh dos audio

$(VIDEO_AUDIO_BIN): $(VIDEO_AUDIO_DEPS) $(VIDEO_AUDIO_LINUX)/.ready
	$(CC) $(CFLAGS) -I$(ROOT)/third_party/ffmpeg-5.1.4 -I$(VIDEO_AUDIO_LINUX) \
		-o $@ $(VIDEO_AUDIO_SRC) $(VIDEO_AUDIO_WRAP) -Wl,--wrap=posix_memalign \
		$(call VIDEO_LIBS,$(VIDEO_AUDIO_LINUX)) -lm

$(VIDEO_AUDIO_EXE): $(VIDEO_AUDIO_DEPS) $(VIDEO_AUDIO_DOS)/.ready
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -I$(ROOT)/third_party/ffmpeg-5.1.4 \
		-I$(VIDEO_AUDIO_DOS) -nostdlib -r -o $(VIDEO_DOS)/audio.o \
		tests/video/audio_probe.c $(call VIDEO_LIBS,$(VIDEO_AUDIO_DOS))
	$(DJGPP_OBJCOPY) --redefine-sym _malloc=___wrap_malloc --redefine-sym _free=___wrap_free \
		--redefine-sym _calloc=___wrap_calloc --redefine-sym _realloc=___wrap_realloc $(VIDEO_DOS)/audio.o
	$(DJGPP_CC) $(call dos_cflags,$(CFLAGS)) -Wl,--gc-sections -o $@ \
		$(VIDEO_DOS)/audio.o tests/video/probe_alloc.c -lm

.PHONY: test-video-audio test-video-audio-dos
test-video-audio: $(VIDEO_AUDIO_BIN)
	$(PYTHON) -B tests/video/audio_cases.py $(VIDEO_PROBE_BUILD)/audio-cases
	cd $(VIDEO_PROBE_BUILD)/audio-cases && $(VIDEO_AUDIO_BIN) --check > AUDIO.OUT || { cat AUDIO.OUT; exit 1; }
	cat $(VIDEO_PROBE_BUILD)/audio-cases/AUDIO.OUT

test-video-audio-dos: $(VIDEO_AUDIO_EXE)
	sh scripts/run-video-audio-dos.sh
