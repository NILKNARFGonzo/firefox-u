TARGET := firefox-u
INCLUDES := source
DEPSDIR := .
OFILES := source/main.o source/platform/wiiu/frontend.o \
	source/firefoxu/browser_core.o source/transport.o

CXXFLAGS += -std=gnu++17 -O2 -Wall -Wextra $(MACHDEP) \
	-I$(DEVKITPRO)/wut/include -Isource -DFIREFOXU_WIIU
LDFLAGS += $(RPXSPECS) $(MACHDEP)
LD = $(CXX)
LIBPATHS += -L$(DEVKITPRO)/wut/lib
LIBS += -lwut

.PHONY: all clean gecko-js-wiiu
all: $(TARGET).rpx

$(TARGET).elf: $(OFILES)

gecko-js-wiiu:
	@test -n "$(GECKO_SRC)" || (echo "Set GECKO_SRC to the pinned Firefox source checkout." >&2; exit 2)
	GECKO_SRC="$(GECKO_SRC)" DEVKITPRO="$(DEVKITPRO)" DEVKITPPC="$(DEVKITPPC)" \
		./tools/build-gecko-js-wiiu.sh

-include $(OFILES:.o=.d)

clean:
	rm -f $(OFILES) $(OFILES:.o=.d) $(TARGET).elf $(TARGET).rpx

include $(DEVKITPRO)/wut/share/wut_rules
