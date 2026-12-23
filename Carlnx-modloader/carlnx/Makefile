#   make           modloader.asi for the Switch, with devkitPro
#   make linux     the same for CarlNX's Linux version, with aarch64-linux-gnu-gcc
#   make test      the unit tests
# Needs Carlnx-Ultimate-ASI-Loader next to this repository, for its sdk/
HOSTCXX ?= g++
UAL ?= ../../Carlnx-Ultimate-ASI-Loader/carlnx
TARGET := $(if $(MAKECMDGOALS),linux,switch)
OUT := build/$(TARGET)
ASI := modloader
ASI_SRC := src/index.cpp src/merge.cpp src/modloader.cpp

.PHONY: switch linux test clean
.DEFAULT_GOAL := switch
include $(UAL)/sdk/asi.mk

switch: $(OUT)/modloader.asi
	mkdir -p dist/switch/CarlNX/modloader
	cp $< dist/switch/CarlNX/
	cp ../doc/config/modloader.ini.0 dist/switch/CarlNX/modloader/modloader.ini
linux: $(OUT)/modloader.asi
test:
	@mkdir -p build
	$(HOSTCXX) -std=gnu++20 -g -Wall -Wextra -fsanitize=address,undefined -Isrc -o build/test tests/test.cpp src/index.cpp src/merge.cpp
	build/test
clean:
	rm -rf build dist
