SDK_DIR ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
ROOT_DIR := $(abspath $(SDK_DIR)/..)
APP_ID := KYUSHIKI
APP_SOURCES := $(addprefix $(ROOT_DIR)/src/apps/kyushiki/,kyushiki.c menu.c bookmarks.c bookmark_ui.c kyu_profiles.c kyu_debug.c kyu_common.c wrp_proto.c wrp_session.c wrp_download.c wrp_picfmt.c wrp_http.c \
    prp_proto.c prp_swap.c prp_download.c prp_session.c prp_transport.c)
APP_MANIFEST := $(ROOT_DIR)/src/apps/kyushiki/manifest.ini
APP_CPPFLAGS := -DFINDER_APP_ALLOC_OWNER=kyushiki_alloc_owner -DFINDER_APP_ALLOC_BINDING \
	-include $(ROOT_DIR)/src/host/app_alloc.h -DFINDER_APP_DXE \
	-I$(ROOT_DIR)/src -I$(ROOT_DIR)/third_party/mgrx-1.5.1/include \
	-I$(ROOT_DIR)/third_party/curl-8.23.0/include \
	-isystem $(ROOT_DIR)/third_party/watt32/inc
SDK_IMPORTS := $(ROOT_DIR)/src/host/native_imports.h
include $(SDK_DIR)/app.mk

$(SDK_OBJS): $(ROOT_DIR)/src/host/app_alloc.h $(ROOT_DIR)/sdk/kyushiki.mk $(ROOT_DIR)/build/ftp-dos/ready
