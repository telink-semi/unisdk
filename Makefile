.PHONY: cmake reconfigure config config-chip config-build pinmux build build-clean clean clean-config clean-full

# SDK to build against (this checkout). CMake finds it through CMAKE_PREFIX_PATH.
SDK_DIR := $(CURDIR)

# One build directory for every sample
BUILD_DIR ?= build

# Sample: chosen only by `make cmake APP=samples/<sample>`, every other target
# takes the one the build directory is configured for (from the CMake cache)
APP ?=
CACHED_APP := $(shell sed -n 's/^APPLICATION_SOURCE_DIR:[^=]*=//p' "$(BUILD_DIR)/CMakeCache.txt" 2>/dev/null | tr -d '\r')

# Chip selection, applied to chip.config on configure (empty: keep chip.config)
SOC_SERIES ?=
SOC ?=
BOARD ?=

EXTRA_CMAKE_FLAGS ?=

CMAKE := cmake
CMAKE_FLAGS := -B $(BUILD_DIR) -G Ninja -DCMAKE_PREFIX_PATH='$(SDK_DIR)' $(EXTRA_CMAKE_FLAGS)

ifneq ($(SOC_SERIES),)
CMAKE_FLAGS += -DSOC_SERIES=$(SOC_SERIES)
endif

ifneq ($(SOC),)
CMAKE_FLAGS += -DSOC=$(SOC)
endif

ifneq ($(BOARD),)
CMAKE_FLAGS += -DBOARD=$(BOARD)
endif

# Use this checkout's venv Python even when the shell has no venv activated
ifeq ($(OS),Windows_NT)
PYTHON_IN_VENV := $(SDK_DIR)/.venv/Scripts/python.exe
else
PYTHON_IN_VENV := $(SDK_DIR)/.venv/bin/python
endif

ifneq ($(wildcard $(PYTHON_IN_VENV)),)
CMAKE_FLAGS += -DPython3_EXECUTABLE='$(PYTHON_IN_VENV)'
endif

# Checks
REQUIRE_APP = @test -n "$(APP)" || { echo "Error: APP is not set, run make cmake APP=samples/<sample>"; exit 1; }
REQUIRE_CMAKE = @test -n "$(CACHED_APP)" || { echo "Error: $(BUILD_DIR) is not configured, run make cmake APP=samples/<sample>"; exit 1; }
# Another sample is chosen only by make cmake
REQUIRE_SAME_APP = @test -z "$(APP)" || test "$$(echo '$(abspath $(APP))' | tr A-Z a-z)" = "$$(echo '$(CACHED_APP)' | tr A-Z a-z)" || { echo "Error: $(BUILD_DIR) is configured for $(CACHED_APP), switch with make cmake APP=$(APP)"; exit 1; }

# Targets

# Configure from zero for APP and create its default build.config (from prj.conf).
# The previous sample's configuration is dropped, generated/ is kept.
cmake:
	$(REQUIRE_APP)
	@$(MAKE) --no-print-directory clean-config
	$(CMAKE) $(CMAKE_FLAGS) -S $(APP)
	$(CMAKE) --build $(BUILD_DIR) --target config_build_default

# Configure the current sample again, keeping the configs
reconfigure:
	$(REQUIRE_CMAKE)
	$(REQUIRE_SAME_APP)
	$(CMAKE) $(CMAKE_FLAGS) -S "$(CACHED_APP)"

config:
	$(REQUIRE_CMAKE)
	$(REQUIRE_SAME_APP)
	$(CMAKE) --build $(BUILD_DIR) --target config_chip
	$(CMAKE) --build $(BUILD_DIR) --target config_build
	$(CMAKE) --build $(BUILD_DIR) --target generate_autoconf
	$(CMAKE) --build $(BUILD_DIR) --target update_dotpinmux

config-chip config-build:
	$(REQUIRE_CMAKE)
	$(REQUIRE_SAME_APP)
	$(CMAKE) --build $(BUILD_DIR) --target $(subst -,_,$@)

pinmux:
	$(REQUIRE_CMAKE)
	$(REQUIRE_SAME_APP)
	$(CMAKE) --build $(BUILD_DIR) --target generate_dotpinmux

build:
	$(REQUIRE_CMAKE)
	$(REQUIRE_SAME_APP)
	@$(CMAKE) --build $(BUILD_DIR)

build-clean: clean build

# Remove everything the build and targets made, keep the configuration
clean:
	$(REQUIRE_CMAKE)
	$(REQUIRE_SAME_APP)
	@$(CMAKE) --build $(BUILD_DIR) --target clean

# Remove the configuration: CMake cache and the configs
clean-config:
	@rm -rf "$(BUILD_DIR)/CMakeCache.txt" "$(BUILD_DIR)/CMakeFiles" \
		"$(BUILD_DIR)/chip.config" "$(BUILD_DIR)/build.config" "$(BUILD_DIR)/autoconf.h" \
		"$(BUILD_DIR)/pinmux.h" "$(BUILD_DIR)/"*.pinmux
	@echo "Removed the configuration from $(BUILD_DIR)"

# Remove the whole build directory
clean-full:
	@rm -rf "$(BUILD_DIR)"
	@echo "Removed $(BUILD_DIR)"
