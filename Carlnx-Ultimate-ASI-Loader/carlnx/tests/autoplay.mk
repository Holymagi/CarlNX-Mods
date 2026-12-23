TARGET ?= switch
OUT := build/$(TARGET)
ASI := autoplay
ASI_SRC := tests/autoplay.cpp
all: $(OUT)/autoplay.asi
include sdk/asi.mk
FLAGS_autoplay.cpp := $(GAME)
