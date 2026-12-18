.DEFAULT_GOAL := all
include $(DEVKITPRO)/libnx/switch_rules

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
TARGET := build/PhantomCrash-NX-probe

.PHONY: all
all: $(TARGET).nro

$(TARGET).elf: main.cpp inspect.cpp bulk.cpp inspect.hpp bulk.hpp decode.hpp ../src/cook/pack.cpp ../src/render/mesh_vertex.hpp $(wildcard ../src/cook/*.hpp ../src/assets/*.hpp) Makefile
	mkdir -p build
	$(CXX) $(ARCH) -O2 -ffunction-sections -fdata-sections -std=gnu++20 -ffp-contract=off -Wall -Wextra -D__SWITCH__ \
	    -I../src -isystem $(DEVKITPRO)/libnx/include main.cpp inspect.cpp bulk.cpp ../src/cook/pack.cpp \
	    -specs=$(DEVKITPRO)/libnx/switch.specs -L$(DEVKITPRO)/libnx/lib -lnx -Wl,--gc-sections -o $@

$(TARGET).nacp: Makefile
	mkdir -p build
	nacptool --create "PhantomCrash-NX Probe" "DaemonArchangel / OpenPCrash" 0.1.2 $@

$(TARGET).nro: $(TARGET).elf $(TARGET).nacp
	elf2nro $< $@ --nacp=$(TARGET).nacp

# Native reference path; no assets or SDL dependencies.
GRAPHICS := build/PhantomCrash-NX-graphics
PORTLIBS := $(DEVKITPRO)/portlibs/switch

.PHONY: graphics
graphics: $(GRAPHICS).nro

$(GRAPHICS).elf: graphics.cpp egl_host.cpp egl_host.hpp gl_resources.cpp gl_resources.hpp Makefile
	mkdir -p build
	$(CXX) $(ARCH) -O2 -ffunction-sections -fdata-sections -std=gnu++20 -Wall -Wextra -D__SWITCH__ \
	    -isystem $(DEVKITPRO)/libnx/include -isystem $(PORTLIBS)/include graphics.cpp egl_host.cpp gl_resources.cpp \
	    -specs=$(DEVKITPRO)/libnx/switch.specs -L$(PORTLIBS)/lib -L$(DEVKITPRO)/libnx/lib \
	    -Wl,--gc-sections -lglad -lEGL -lglapi -ldrm_nouveau -lnx -o $@

$(GRAPHICS).nacp: Makefile
	mkdir -p build
	nacptool --create "PhantomCrash-NX Graphics" "DaemonArchangel" 0.3.3 $@

$(GRAPHICS).nro: $(GRAPHICS).elf $(GRAPHICS).nacp
	elf2nro $< $@ --nacp=$(GRAPHICS).nacp
