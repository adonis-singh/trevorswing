CXX = x86_64-w64-mingw32-g++
CC = x86_64-w64-mingw32-gcc
MH = ../../harness/hook/third_party/minhook
CFLAGS = -O2 -I$(MH)/include -Isrc
CXXFLAGS = $(CFLAGS) -std=c++20 -Wall -Wno-unused-function
LDFLAGS = -shared -static -static-libgcc -static-libstdc++ -s
OUT = ../../build/gta-re
# The GTA_INSTANCE's game folder and TrevorSwingRE directory (gta/harness/gtalock.py).
PATHS := $(shell python3 ../../gta/harness/gtalock.py paths)
GTA = $(patsubst GTA_GAME='%',%,$(filter GTA_GAME=%,$(PATHS)))
RE_DIR = $(patsubst GTA_RE='%',%,$(filter GTA_RE=%,$(PATHS)))
win = Z:$(subst /,\,$(1))

SRCS = src/main.cpp src/hooks.cpp src/recorder.cpp src/pad.cpp src/ctl.cpp src/tools.cpp
MHSRCS = $(MH)/src/buffer.c $(MH)/src/hook.c $(MH)/src/trampoline.c $(MH)/src/hde/hde64.c
OBJS = $(SRCS:src/%.cpp=$(OUT)/%.o) $(MHSRCS:$(MH)/src/%.c=$(OUT)/mh/%.o) $(OUT)/stubs.o

$(OUT)/TrevorSwingRE.asi: $(OBJS)
	$(CXX) $(LDFLAGS) -o $@ $(OBJS)

$(OUT)/read_memory.exe: tests/read_memory.cpp $(filter-out $(OUT)/main.o $(OUT)/pad.o $(OUT)/ctl.o,$(OBJS))
	$(CXX) $(CXXFLAGS) -static -static-libgcc -static-libstdc++ -o $@ $^

# Includes production pad/control sources to call the actual XInput and command entries.
$(OUT)/pad_clock.exe: tests/pad_clock.cpp src/pad.cpp src/ctl.cpp $(filter-out $(OUT)/main.o $(OUT)/pad.o $(OUT)/ctl.o,$(OBJS))
	$(CXX) $(CXXFLAGS) -static -static-libgcc -static-libstdc++ -o $@ $< $(filter %.o,$^)

$(OUT)/%.o: src/%.cpp src/common.h
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/stubs.o: src/stubs.S
	@mkdir -p $(dir $@)
	$(CC) -c $< -o $@

$(OUT)/mh/%.o: $(MH)/src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

# The Enhanced ASI loader loads every *.asi in the game folder; the .ini sits next to the .asi.
install: $(OUT)/TrevorSwingRE.asi
	mkdir -p $(RE_DIR)
	cp $(OUT)/TrevorSwingRE.asi $(GTA)/TrevorSwingRE.asi
	printf 'repo=%s\r\ndir=%s\r\n' '$(call win,$(abspath ../..))' '$(call win,$(RE_DIR))' > $(GTA)/TrevorSwingRE.ini

clean:
	rm -rf $(OUT)

check: $(OUT)/read_memory.exe $(OUT)/pad_clock.exe
	python3 tests/read_memory.py
	python3 tests/pad_clock.py

.PHONY: install clean check
