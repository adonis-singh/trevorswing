CXX := x86_64-w64-mingw32-g++
SDK := $(HOME)/Games/tools/scripthookv/sdk
NATIVEDB := $(HOME)/Games/tools/nativedb/natives.json
# src/ first so our nativeCaller.h replaces the SDK's; types.h comes from the SDK.
CXXFLAGS := -std=c++20 -O2 -Wall -Wno-unused-function -ffp-contract=off -Isrc -Ibuild -I$(SDK)/inc
LDFLAGS := -s -shared -static -static-libgcc -static-libstdc++ -Wl,--kill-at

# TrevorSwing.asi is the ScriptHookV-registered stub; TrevorSwingCore.dll holds all logic and is hot-reloaded
# by the "reload" control command.
STUB := build/TrevorSwing.asi
CORE := build/TrevorSwingCore.dll
CORE_OBJ := build/main.o build/shv.o build/native_table.o

all: $(STUB) $(CORE)

$(STUB): build/stub.o build/shv.o
	$(CXX) $^ -o $@ $(LDFLAGS)

$(CORE): $(CORE_OBJ)
	$(CXX) $^ -o $@ $(LDFLAGS)

build/stub.o: src/stub.cpp src/shv.h | build/natives.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/main.o: src/main.cpp src/shv.h src/nativeCaller.h src/native_table.h build/natives.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/shv.o: src/shv.cpp src/shv.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/native_table.o: build/native_table.cpp src/native_table.h
	$(CXX) $(CXXFLAGS) -O0 -c $< -o $@

build/natives.h build/native_table.cpp &: gen_natives.py $(NATIVEDB)
	mkdir -p build
	python3 gen_natives.py $(NATIVEDB) build/natives.h

$(NATIVEDB):
	mkdir -p $(dir $@)
	curl -sSL -o $@ https://raw.githubusercontent.com/alloc8or/gta5-nativedb-data/master/natives.json

clean:
	rm -rf build

.PHONY: all clean
