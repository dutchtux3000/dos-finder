SDK_DIR ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
ROOT_DIR := $(abspath $(SDK_DIR)/..)
APP_ID := KYUSHIKI
APP_SOURCES := $(addprefix $(ROOT_DIR)/src/apps/kyushiki/,kyushiki.c menu.c proto.c picfmt.c http.c)
APP_MANIFEST := $(ROOT_DIR)/src/apps/kyushiki/manifest.ini
APP_CPPFLAGS := -DFINDER_APP_ALLOC_OWNER=kyushiki_alloc_owner -DFINDER_APP_ALLOC_BINDING \
	-include $(ROOT_DIR)/src/host/app_alloc.h -DFINDER_APP_DXE \
	-I$(ROOT_DIR)/src -I$(ROOT_DIR)/third_party/mgrx-1.5.1/include \
	-I$(ROOT_DIR)/third_party/curl-8.23.0/include \
	-isystem $(ROOT_DIR)/third_party/watt32/inc
SDK_IMPORTS := $(ROOT_DIR)/src/host/native_imports.h
include $(SDK_DIR)/app.mk

$(SDK_OBJS): $(ROOT_DIR)/src/host/app_alloc.h $(ROOT_DIR)/sdk/kyushiki.mk $(ROOT_DIR)/build/ftp-dos/ready
