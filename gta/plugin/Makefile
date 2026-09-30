CXX := x86_64-w64-mingw32-g++
SDK := $(HOME)/Games/tools/scripthookv/sdk
NATIVEDB := $(HOME)/Games/tools/nativedb/natives.json
# src/ first so our nativeCaller.h replaces the SDK's; types.h comes from the SDK.
CXXFLAGS := -std=c++20 -O2 -Wall -Wno-unused-function -ffp-contract=off -Isrc -Ibuild -I$(SDK)/inc
LDFLAGS := -s -shared -static -static-libgcc -static-libstdc++ -Wl,--kill-at

OBJ := build/main.o build/shv.o build/native_table.o
OUT := build/TrevorSwing.asi

$(OUT): $(OBJ)
	$(CXX) $(OBJ) -o $@ $(LDFLAGS)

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

.PHONY: clean
