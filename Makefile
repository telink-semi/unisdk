.PHONY: cmake reconfigure config config-chip config-build pinmux build merged build-clean clean clean-config clean-full

# SDK to build against (this checkout). CMake finds it through CMAKE_PREFIX_PATH. A project's Makefile
# (scripts/tlkpkg/new_project.py) runs this one in the project's directory and gives SDK_DIR.
SDK_DIR := $(CURDIR)

# One build directory for every sample
BUILD_DIR ?= build

# A variable of the CMake cache: $(call CACHED,NAME)
CACHED = $(shell sed -n 's/^$(1):[^=]*=//p' "$(BUILD_DIR)/CMakeCache.txt" 2>/dev/null | tr -d '\r' | tr ';' ' ')

# Samples: APP=samples/<sample> runs on every CPU, APP_<CPU>=samples/<sample> on one CPU
# (e.g. APP_D25=... APP_N22=...). APP_<CPU>=none: the CPU is on without a sample, it runs the service
# (system/multicore/service), which only sleeps. make cmake takes any, make reconfigure only one not set
# yet (CMake keeps them as APPLICATION_SOURCE_DIR and APPLICATION_SOURCE_DIR_<CPU>), other targets none.
APP_VARS := $(foreach v,$(filter APP APP_%,$(.VARIABLES)),$(if $(filter command line,$(origin $(v))),$(if $($(v)),$(v))))
APP_FLAGS := $(foreach v,$(APP_VARS),-D$(v)='$(if $(filter none,$($(v))),none,$(abspath $($(v))))')

# Chip selection, applied to chip.config on configure (empty: keep chip.config)
SOC_SERIES ?=
SOC ?=
BOARD ?=

# The CPU for build, clean and pinmux (e.g. N22; empty: all CPUs, pinmux: the master)
CPU ?=
CACHED_CPUS := $(call CACHED,TLK_CPUS_BUILT)
BUILD_CPU := $(or $(CPU),$(firstword $(CACHED_CPUS)))

EXTRA_CMAKE_FLAGS ?=

# The build is configured through the orchestrator: its own project in $(BUILD_DIR), then one
# application project per CPU in $(BUILD_DIR)/<CPU>
CMAKE := cmake
CMAKE_FLAGS := -S '$(SDK_DIR)/cmake/orchestrator' -B $(BUILD_DIR) -G Ninja -DCMAKE_PREFIX_PATH='$(SDK_DIR)' $(EXTRA_CMAKE_FLAGS)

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

# Configuration files, in $(BUILD_DIR) and in every $(BUILD_DIR)/<CPU>
CONFIG_FILES := CMakeCache.txt CMakeFiles _cpus chip.config build.config kconfig.env autoconf.h pinmux.h *.pinmux

# Checks
REQUIRE_APP = @test -n "$(APP_VARS)" || { echo "Error: no sample, run make cmake APP=samples/<sample> (or APP_<CPU>=samples/<sample>)"; exit 1; }
REQUIRE_CMAKE = @test -f "$(BUILD_DIR)/CMakeCache.txt" || { echo "Error: $(BUILD_DIR) is not configured, run make cmake APP=samples/<sample>"; exit 1; }
REFUSE_APP = @test -z "$(APP_VARS)" || { echo "Error: $(APP_VARS): a sample is taken only by make cmake and make reconfigure"; exit 1; }
# The service isn't a sample: one given later replaces it
SET_APP_VARS = $(foreach v,$(APP_VARS),$(if $(filter-out %/system/multicore/service,$(call CACHED,$(patsubst APP%,APPLICATION_SOURCE_DIR%,$(v)))),$(v)))
REFUSE_SET_APP = @test -z "$(SET_APP_VARS)" || { echo "Error: $(SET_APP_VARS) already set in $(BUILD_DIR), another sample: make cmake"; exit 1; }
REQUIRE_CPU = @test -z "$(CPU)" || echo " $(CACHED_CPUS) " | grep -q " $(CPU) " || { echo "Error: $(CPU) is not configured in $(BUILD_DIR), only: $(CACHED_CPUS)"; exit 1; }

# Targets

# Configure from zero:
# 1. Drop the previous configuration (generated/ is kept)
# 2. The orchestrator, no CPU is configured yet
# 3. The default build.config, from the samples' prj.conf
# 4. The application projects. CMake sees the new build.config and first runs the orchestrator again by itself
cmake:
	$(REQUIRE_APP)
	@$(MAKE) --no-print-directory -f '$(SDK_DIR)/Makefile' clean-config
	$(CMAKE) $(CMAKE_FLAGS) $(APP_FLAGS)
	$(CMAKE) --build $(BUILD_DIR) --target config_build_default
	$(CMAKE) --build $(BUILD_DIR) --target configure_cpus

# Configure again, keeping the configs
reconfigure:
	$(REQUIRE_CMAKE)
	$(REFUSE_SET_APP)
	$(CMAKE) $(CMAKE_FLAGS) $(APP_FLAGS)
	$(CMAKE) --build $(BUILD_DIR) --target configure_cpus

config:
	$(REQUIRE_CMAKE)
	$(REFUSE_APP)
	$(CMAKE) --build $(BUILD_DIR) --target config_chip
	$(CMAKE) --build $(BUILD_DIR) --target config_build
	$(CMAKE) --build $(BUILD_DIR) --target configure_cpus
	$(CMAKE) --build $(BUILD_DIR) --target update_dotpinmux

config-chip:
	$(REQUIRE_CMAKE)
	$(REFUSE_APP)
	$(CMAKE) --build $(BUILD_DIR) --target config_chip

# The menu can turn a CPU on or off: configure the CPUs right away, make build CPU= checks them
config-build:
	$(REQUIRE_CMAKE)
	$(REFUSE_APP)
	$(CMAKE) --build $(BUILD_DIR) --target config_build
	$(CMAKE) --build $(BUILD_DIR) --target configure_cpus

pinmux:
	$(REQUIRE_CMAKE)
	$(REFUSE_APP)
	$(REQUIRE_CPU)
	$(CMAKE) --build $(BUILD_DIR) --target configure_cpus
	$(CMAKE) --build $(BUILD_DIR)/$(BUILD_CPU) --target generate_dotpinmux

build:
	$(REQUIRE_CMAKE)
	$(REFUSE_APP)
	$(REQUIRE_CPU)
	@$(CMAKE) --build $(BUILD_DIR) $(if $(CPU),--target cpu_$(CPU))

# One image of all the CPUs, $(BUILD_DIR)/merged.bin: each CPU's image at its place in the flash
merged: build
	@"$(call CACHED,Python3_EXECUTABLE)" "$(SDK_DIR)/scripts/tlkpkg/multicore.py" merge --build-dir "$(BUILD_DIR)"

build-clean: clean build

# Remove everything the build and targets made, keep the configuration
clean:
	$(REQUIRE_CMAKE)
	$(REFUSE_APP)
	$(REQUIRE_CPU)
	@for cpu in $(or $(CPU),$(CACHED_CPUS)); do \
		test ! -f "$(BUILD_DIR)/$$cpu/CMakeCache.txt" || $(CMAKE) --build "$(BUILD_DIR)/$$cpu" --target clean; \
	done

# Remove the configuration: CMake cache and the configs
clean-config:
	@test ! -d "$(BUILD_DIR)" || { cd "$(BUILD_DIR)" && rm -rf $(CONFIG_FILES) $(addprefix */,$(CONFIG_FILES)); }
	@echo "Removed the configuration from $(BUILD_DIR)"

# Remove the whole build directory
clean-full:
	@rm -rf "$(BUILD_DIR)"
	@echo "Removed $(BUILD_DIR)"
