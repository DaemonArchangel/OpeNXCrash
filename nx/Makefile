.DEFAULT_GOAL := all
include $(DEVKITPRO)/libnx/switch_rules

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
TARGET := build/OpeNXCrash

.PHONY: all
all: $(TARGET).nro

$(TARGET).elf: main.cpp inspect.cpp inspect.hpp ../src/cook/pack_format.hpp Makefile
	mkdir -p build
	$(CXX) $(ARCH) -O2 -std=gnu++20 -ffp-contract=off -Wall -Wextra -D__SWITCH__ \
	    -I../src -I$(DEVKITPRO)/libnx/include main.cpp inspect.cpp \
	    -specs=$(DEVKITPRO)/libnx/switch.specs -L$(DEVKITPRO)/libnx/lib -lnx -o $@

$(TARGET).nacp: Makefile
	mkdir -p build
	nacptool --create OpeNXCrash "DaemonArchangel / OpenPCrash" 0.1.0 $@

$(TARGET).nro: $(TARGET).elf $(TARGET).nacp
	elf2nro $< $@ --nacp=$(TARGET).nacp
