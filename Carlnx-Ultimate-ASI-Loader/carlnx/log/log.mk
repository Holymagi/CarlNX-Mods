TARGET ?= switch
OUT := build/$(TARGET)
ASI := log
ASI_SRC := log/log.cpp
all: $(OUT)/log.asi
include sdk/asi.mk
FLAGS_log.cpp := $(GAME) -fno-access-control
