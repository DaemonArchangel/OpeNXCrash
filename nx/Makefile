.DEFAULT_GOAL := all
include $(DEVKITPRO)/libnx/switch_rules

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
TARGET := build/OpeNXCrash

.PHONY: all
all: $(TARGET).nro

$(TARGET).elf: main.cpp inspect.cpp bulk.cpp inspect.hpp bulk.hpp decode.hpp ../src/cook/pack.cpp ../src/render/mesh_vertex.hpp $(wildcard ../src/cook/*.hpp ../src/assets/*.hpp) Makefile
	mkdir -p build
	$(CXX) $(ARCH) -O2 -ffunction-sections -fdata-sections -std=gnu++20 -ffp-contract=off -Wall -Wextra -D__SWITCH__ \
	    -I../src -isystem $(DEVKITPRO)/libnx/include main.cpp inspect.cpp bulk.cpp ../src/cook/pack.cpp \
	    -specs=$(DEVKITPRO)/libnx/switch.specs -L$(DEVKITPRO)/libnx/lib -lnx -Wl,--gc-sections -o $@

$(TARGET).nacp: Makefile
	mkdir -p build
	nacptool --create OpeNXCrash "DaemonArchangel / OpenPCrash" 0.1.2 $@

$(TARGET).nro: $(TARGET).elf $(TARGET).nacp
	elf2nro $< $@ --nacp=$(TARGET).nacp
