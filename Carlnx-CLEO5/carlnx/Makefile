# CLEO for CarlNX.
#   make           cleo.asi for the Switch, with devkitPro
#   make linux     the same for CarlNX's Linux version, with aarch64-linux-gnu-gcc
#   make test      the unit tests
# Needs Carlnx-Ultimate-ASI-Loader next to this repository, for its sdk/
HOSTCXX ?= g++
UAL ?= ../../Carlnx-Ultimate-ASI-Loader/carlnx
TARGET := $(if $(MAKECMDGOALS),linux,switch)
OUT := build/$(TARGET)
ASI := cleo
ASI_SRC := src/args.cpp src/core.cpp src/data.cpp src/engine.cpp src/files.cpp src/game.cpp src/memory.cpp src/pc.cpp src/screen.cpp

.PHONY: switch linux test clean
.DEFAULT_GOAL := switch
include $(UAL)/sdk/asi.mk
# the game's flags, but C++20 as the rest of the plugin; and its private members
$(foreach f,args core data engine files game pc screen,$(eval FLAGS_$(f).cpp := $(filter-out -std=gnu++98,$(GAME)) -fno-access-control -Wno-invalid-offsetof))

switch: $(OUT)/cleo.asi
	mkdir -p dist/switch/CarlNX/cleo
	cp $< dist/switch/CarlNX/
linux: $(OUT)/cleo.asi
test:
	@mkdir -p build
	$(HOSTCXX) -std=gnu++20 -g -Wall -Wextra -fsanitize=address,undefined -Isrc -o build/test tests/test.cpp src/memory.cpp
	build/test
	$(HOSTCXX) -std=gnu++20 -g -Wall -Wextra -fsanitize=address,undefined -Isrc -o build/sandbox_test tests/sandbox_test.cpp
	build/sandbox_test
clean:
	rm -rf build dist
