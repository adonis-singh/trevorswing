CXX = x86_64-w64-mingw32-g++
CC = x86_64-w64-mingw32-gcc
MH = third_party/minhook
CFLAGS = -O2 -I$(MH)/include -Isrc
CXXFLAGS = $(CFLAGS) -std=c++20 -Wall -Wno-unused-function
LDFLAGS = -shared -static -static-libgcc -static-libstdc++ -s
OUT = ../../build/hook
HOSTCC = cc

SRCS = src/main.cpp src/hooks.cpp src/recorder.cpp src/pad.cpp src/ctl.cpp src/scan.cpp src/watch.cpp src/readback.cpp
MHSRCS = $(MH)/src/buffer.c $(MH)/src/hook.c $(MH)/src/trampoline.c $(MH)/src/hde/hde64.c
OBJS = $(SRCS:src/%.cpp=$(OUT)/%.o) $(MHSRCS:$(MH)/src/%.c=$(OUT)/mh/%.o) $(OUT)/stubs.o

$(OUT)/version.dll: $(OBJS) src/version.def
	$(CXX) $(LDFLAGS) -o $@ $(OBJS) src/version.def -lws2_32

# Native Linux observer for the owned gamescope producer; never loaded into the Wine game.
$(OUT)/capture_clock.so: ../capture_clock.c
	@mkdir -p $(dir $@)
	$(HOSTCC) -shared -fPIC -O2 -Wall -Wextra -Werror $$(pkg-config --cflags libpipewire-0.3) $< -ldl -pthread -lpipewire-0.3 -o $@

$(OUT)/post_address.exe: tests/post_address.cpp $(OUT)/hooks.o $(OUT)/recorder.o $(OUT)/readback.o $(OUT)/stubs.o $(MHSRCS:$(MH)/src/%.c=$(OUT)/mh/%.o)
	$(CXX) $(CXXFLAGS) -static -static-libgcc -static-libstdc++ -o $@ $^

$(OUT)/%.o: src/%.cpp src/common.h
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/stubs.o: src/stubs.S
	@mkdir -p $(dir $@)
	$(CC) -c $< -o $@

$(OUT)/mh/%.o: $(MH)/src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

install: $(OUT)/version.dll
	cp $(OUT)/version.dll $(HOME)/Games/MSM2/version.dll.new
	mv -f $(HOME)/Games/MSM2/version.dll.new $(HOME)/Games/MSM2/version.dll

clean:
	rm -rf $(OUT)

check: $(OUT)/post_address.exe
	python3 tests/post_address.py

.PHONY: install clean check
