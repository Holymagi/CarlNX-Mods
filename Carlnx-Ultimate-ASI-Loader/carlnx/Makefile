#   make           the loader (CarlNX-ASI.nro) and the sample, with devkitPro
#   make linux     the PC test host and the sample, with aarch64-linux-gnu-gcc
#   make log       log.asi, the optional detailed log (FOR=linux: for the test host)
#   make test      the unit tests, under qemu-aarch64
VERSION := 0.1.0
LOADER := elf.c hook.c nro.c menu.cpp overrides.cpp runtime.c symbols.c

ifeq ($(MAKECMDGOALS),)
TARGET := switch
else
TARGET := linux
endif
OUT := build/$(TARGET)
ASI := example
ASI_SRC := example/example.cpp

.PHONY: switch linux test autoplay log clean
.DEFAULT_GOAL := switch
include sdk/asi.mk

SWITCH := $(ARCH) -fPIE -O2 -g -Wall -Wextra -Wno-format -ffunction-sections -fdata-sections -DVERSION='"$(VERSION)"'
switch: $(OUT)/CarlNX-ASI.nro $(OUT)/example.asi
	mkdir -p dist/switch/CarlNX-ASI
	cp $< dist/switch/CarlNX-ASI/
$(OUT)/CarlNX-ASI.nro: $(addprefix $(OUT)/loader/,$(LOADER:=.o) lend.c.o main_switch.c.o launch_switch.s.o) loader/icon.jpg
	$(CROSS)g++ -specs=$(DEVKITPRO)/libnx/switch.specs $(SWITCH) -o $(@:.nro=.elf) $(filter %.o,$^) -L$(DEVKITPRO)/libnx/lib -lnx
	$(DEVKITPRO)/tools/bin/nacptool --create "CarlNX (mods)" "FuraHan" $(VERSION) $(@:.nro=.nacp)
	$(DEVKITPRO)/tools/bin/elf2nro $(@:.nro=.elf) $@ --nacp=$(@:.nro=.nacp) --icon=loader/icon.jpg
$(OUT)/loader/%.c.o: loader/%.c loader/loader.h sdk/carlnx_asi.h
	@mkdir -p $(@D)
	$(CROSS)gcc $(if $(filter switch,$(TARGET)),$(SWITCH),-fPIC -O2 -g -Wall -Wextra) -std=gnu11 -c -o $@ $<
$(OUT)/loader/%.cpp.o: loader/%.cpp loader/loader.h sdk/carlnx_asi.h
	@mkdir -p $(@D)
	$(CROSS)g++ $(if $(filter switch,$(TARGET)),$(SWITCH),-fPIC -O2 -g -Wall -Wextra) -std=gnu++17 -fno-exceptions -fno-rtti -c -o $@ $<
$(OUT)/loader/%.s.o: loader/%.s
	$(CROSS)gcc -c -o $@ $<

# the optional detailed log
log:
	$(MAKE) -f log/log.mk TARGET=$(or $(FOR),switch)

# a test run with no hands: it starts a new game by itself and says how it goes in the log
autoplay:
	$(MAKE) -f tests/autoplay.mk TARGET=$(or $(FOR),switch)

linux: $(OUT)/asi_host.so $(OUT)/example.asi
$(OUT)/asi_host.so: $(addprefix $(OUT)/loader/,$(LOADER:=.o) host_linux.c.o)
	$(CROSS)gcc -shared -o $@ $^ -ldl

test: $(OUT)/test $(OUT)/plugin.asi $(OUT)/log_test
	qemu-aarch64 -L /usr/aarch64-linux-gnu $(OUT)/test $(OUT)/plugin.asi
	qemu-aarch64 -L /usr/aarch64-linux-gnu $(OUT)/log_test
$(OUT)/log_test: tests/log_test.cpp log/watch.h
	$(CROSS)g++ -std=gnu++98 -Wall -Wextra -o $@ $<
$(OUT)/plugin.asi: tests/plugin.c
	$(CROSS)gcc $(ASI_CFLAGS) $(ASI_LDFLAGS) -o $@ $<
$(OUT)/test: tests/test.c tests/hooks.s $(addprefix $(OUT)/loader/,$(filter-out overrides.cpp.o,$(LOADER:=.o)))
	$(CROSS)gcc -O1 -g -Wall -o $@ $^
clean:
	rm -rf build dist
