SDK_DIR ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
ROOT_DIR := $(abspath $(SDK_DIR)/..)
APP_ID := MIXER
APP_SOURCES := $(ROOT_DIR)/src/apps/mixer/mixer.c
APP_MANIFEST := $(ROOT_DIR)/src/apps/mixer/manifest.ini
APP_CPPFLAGS := -DFINDER_APP_DXE
include $(SDK_DIR)/app.mk
