# Builds an .asi. Set, then include:
#   ASI      its name, without .asi        ASI_SRC  its .c and .cpp files
#   ASI_FLAGS  more compiler flags         OUT      the output folder
#   TARGET   switch (the real thing), or linux (for the PC test host)
SDK := $(dir $(lastword $(MAKEFILE_LIST)))
TARGET ?= switch
ifeq ($(TARGET),switch)
  CROSS := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-
  ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -D__SWITCH__ -isystem $(DEVKITPRO)/libnx/include
else
  CROSS := aarch64-linux-gnu-
  ARCH := -mno-outline-atomics -fno-stack-protector -U_FORTIFY_SOURCE
endif
# For files that include the game's headers: FLAGS_<file name> := $(GAME). The flags CarlNX compiles its own files with,
# which its classes' layout depends on
CARLNX ?= $(SDK)../../../CarlNX
GAME := -DNDEBUG -DNOASM -DPLATFORM_LINUX -DGTASA_PORT_IJG_JPEGLIB -I$(CARLNX)/src -isystem $(CARLNX)/src/RenderWare/include \
  -include algorithm -ffp-contract=off -fno-strict-aliasing -isystem $(CARLNX)/port/linux/include \
  -include $(CARLNX)/port/linux/include/gtasa_linux_compat.h -std=gnu++98 -Wno-narrowing -Wno-template-body \
  -Wno-format-security -Wno-write-strings -w -funsigned-char -include $(CARLNX)/src/Game/precompiled.h
ASI_CFLAGS := $(ARCH) -O2 -g -Wall -fPIC -fvisibility=hidden -ffunction-sections -fdata-sections -I$(SDK)
# From C++20 on, std::string's code goes in the plugin: the game has only the parts it uses
ASI_CXXFLAGS := -std=gnu++20 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fvisibility-inlines-hidden
# nothing of the compiler's or the C library's: all of it comes from the game
ASI_LDFLAGS := $(ARCH) -shared -nostdlib -Wl,--hash-style=sysv,-Bsymbolic,--gc-sections,--defsym=__dso_handle=0 \
  -Wl,-z,max-page-size=4096,-z,norelro,-z,noseparate-code,--build-id=none
ASI_OBJ := $(addprefix $(OUT)/$(ASI).o/,$(subst ../,up/,$(addsuffix .o,$(ASI_SRC))))

$(OUT)/$(ASI).asi: $(ASI_OBJ)
	$(CROSS)g++ $(ASI_LDFLAGS) -o $@.debug $^
	$(CROSS)strip --strip-unneeded -o $@ $@.debug

define asi_rule
$(OUT)/$(ASI).o/$(subst ../,up/,$(1)).o: $(1)
	@mkdir -p $$(@D)
	$(CROSS)$(if $(filter %.c,$(1)),gcc,g++) $(ASI_CFLAGS) $(if $(filter %.c,$(1)),,$(ASI_CXXFLAGS)) $(ASI_FLAGS) $$(FLAGS_$(notdir $(1))) -MMD -MP -c -o $$@ $$<
endef
$(foreach source,$(ASI_SRC),$(eval $(call asi_rule,$(source))))
-include $(ASI_OBJ:.o=.d)
