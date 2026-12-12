SDK_DIR ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
ROOT_DIR := $(abspath $(SDK_DIR)/..)
APP_ID := EDITOR
APP_SOURCES := $(addprefix $(ROOT_DIR)/src/apps/editor/,editor.c buffer.c commands.c fileio.c find.c state.c view.c)
APP_MANIFEST := $(ROOT_DIR)/src/apps/editor/manifest.ini
APP_EXPORT := _finder_editor_v1
APP_CPPFLAGS := -DFINDER_APP_ALLOC_OWNER=editor_alloc_owner -DFINDER_APP_ALLOC_BINDING -include $(ROOT_DIR)/src/host/app_alloc.h -DFINDER_APP_DXE -I$(ROOT_DIR)/src -I$(ROOT_DIR)/third_party/mgrx-1.5.1/include
SDK_IMPORTS := $(ROOT_DIR)/src/host/editor_imports.h
include $(SDK_DIR)/app.mk

$(SDK_OBJS): $(ROOT_DIR)/src/host/app_alloc.h $(ROOT_DIR)/sdk/editor.mk
