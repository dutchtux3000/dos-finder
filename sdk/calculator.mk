SDK_DIR ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
ROOT_DIR := $(abspath $(SDK_DIR)/..)
APP_ID := CALC
APP_SOURCES := $(ROOT_DIR)/src/apps/calc/calc.c $(ROOT_DIR)/src/apps/calc/menu.c
APP_MANIFEST := $(ROOT_DIR)/src/apps/calc/manifest.ini
include $(SDK_DIR)/app.mk
