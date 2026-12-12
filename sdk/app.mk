# Public DJGPP app rules. Set APP_ID, APP_SOURCES and APP_MANIFEST first.
.DEFAULT_GOAL := all
SDK_DIR ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
BUILD_DIR ?= build
DIST_DIR ?= dist
BUNDLE_DIR ?= $(BUILD_DIR)/$(APP_ID).APP
PYTHON ?= python3
APP_EXPORT ?= _finder_app_v1
APP_CPPFLAGS ?=
APP_FILES ?=
SDK_ROOT := $(abspath $(SDK_DIR))
DJGPP_DIR := $(abspath $(DJGPP_ROOT))
DJGPP_CC := $(DJGPP_DIR)/bin/i586-pc-msdosdjgpp-gcc
SDK_DJDIR := $(DJGPP_DIR)/i586-pc-msdosdjgpp
DXE3GEN := $(SDK_DJDIR)/bin/dxe3gen
DXE_ENV = DJDIR="$(SDK_DJDIR)" PATH="$(SDK_DJDIR)/bin:$(DJGPP_DIR)/bin:$$PATH"
SDK_CHECKER := $(firstword $(wildcard $(SDK_ROOT)/dxe_unres.py $(SDK_ROOT)/../scripts/dxe_unres.py))
SDK_IMPORTS ?= $(firstword $(wildcard $(SDK_ROOT)/imports.h $(SDK_ROOT)/../src/host/app_imports.h))
SDK_DXE := $(abspath $(BUILD_DIR))/$(APP_ID).DXE
SDK_OBJS := $(addprefix $(abspath $(BUILD_DIR))/,$(notdir $(APP_SOURCES:.c=.o)))
vpath %.c $(sort $(dir $(APP_SOURCES)))

.PHONY: all check package
all: $(BUNDLE_DIR)/MAIN.APP $(BUNDLE_DIR)/MANIFEST.INI
	$(PYTHON) "$(SDK_ROOT)/package.py" stage "$(BUNDLE_DIR)" $(APP_FILES)

$(abspath $(BUILD_DIR))/%.o: %.c $(SDK_ROOT)/finder_app.h
	mkdir -p "$(@D)"
	"$(DJGPP_CC)" -std=gnu11 -Os -Wall -Wextra -fno-common -MMD -MP -I"$(SDK_ROOT)" $(APP_CPPFLAGS) -c "$<" -o "$@"

$(SDK_DXE): $(SDK_OBJS) $(SDK_IMPORTS) $(SDK_CHECKER) $(SDK_ROOT)/app.mk
	mkdir -p "$(abspath $(BUILD_DIR))/dxe-work"
	cd "$(abspath $(BUILD_DIR))/dxe-work" && $(DXE_ENV) "$(DXE3GEN)" -o "$(abspath $(BUILD_DIR))/tmp-$(APP_ID).DXE" -U -E $(APP_EXPORT) $(SDK_OBJS)
	$(DXE_ENV) $(PYTHON) "$(SDK_CHECKER)" --dxe3gen "$(DXE3GEN)" --dxe "$(abspath $(BUILD_DIR))/tmp-$(APP_ID).DXE" --export $(APP_EXPORT) --host-exports "$(SDK_IMPORTS)" --app
	mv "$(abspath $(BUILD_DIR))/tmp-$(APP_ID).DXE" "$@"

$(BUNDLE_DIR)/MAIN.APP: $(SDK_DXE)
	mkdir -p "$(@D)"
	cp "$<" "$@"

$(BUNDLE_DIR)/MANIFEST.INI: $(APP_MANIFEST)
	mkdir -p "$(@D)"
	cp "$<" "$@"

check: all
	cp "$(BUNDLE_DIR)/MAIN.APP" "$(abspath $(BUILD_DIR))/check.DXE"
	$(DXE_ENV) $(PYTHON) "$(SDK_CHECKER)" --dxe3gen "$(DXE3GEN)" --dxe "$(abspath $(BUILD_DIR))/check.DXE" --export $(APP_EXPORT) --host-exports "$(SDK_IMPORTS)" --app

package: check
	$(PYTHON) "$(SDK_ROOT)/package.py" package "$(BUNDLE_DIR)" "$(DIST_DIR)/$(APP_ID).ZIP" $(APP_FILES)

-include $(SDK_OBJS:.o=.d)
