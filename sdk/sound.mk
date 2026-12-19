SDK_DIR ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
ROOT_DIR := $(abspath $(SDK_DIR)/..)
APP_ID := SOUND
APP_SOURCES := $(addprefix $(ROOT_DIR)/src/apps/sound/,sound.c menu.c)
APP_MANIFEST := $(ROOT_DIR)/src/apps/sound/manifest.ini
APP_CPPFLAGS := -DFINDER_APP_ALLOC_OWNER=sound_alloc_owner -DFINDER_APP_ALLOC_BINDING -include $(ROOT_DIR)/src/host/app_alloc.h -DFINDER_APP_DXE -I$(ROOT_DIR)/src -I$(ROOT_DIR)/third_party/mgrx-1.5.1/include
SDK_IMPORTS := $(ROOT_DIR)/src/host/native_imports.h
include $(SDK_DIR)/app.mk

$(SDK_OBJS): $(ROOT_DIR)/src/host/app_alloc.h $(ROOT_DIR)/sdk/sound.mk
