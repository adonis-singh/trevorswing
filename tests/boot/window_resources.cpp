// Native user32 --window-icon probe: group32512 selects32-bit4/8/12/16/20 at these exact sizes.
#include "window_resources.h"
#include <fstream>
#include <cstdio>
#include <iterator>
int main(int argc,char** argv) {
    if(argc!=2&&argc!=3)return 2;
    unsigned checks=0;
    for(uint32_t size:{16,24,32,48,64}) {
        auto icon=tse::boot::loadWindowIcon(argv[1],size);
        ++checks;if(icon.width!=size||icon.height!=size||icon.rgba.size()!=size_t(size)*size*4)return 1;
        if(size==32&&argc==3) {
            std::ifstream input(argv[2],std::ios::binary);
            const std::vector<uint8_t> native{std::istreambuf_iterator<char>(input),{}};
            if(native.size()!=icon.rgba.size())return 1;
            for(size_t i=0;i<native.size();++i){++checks;if(native[i]!=icon.rgba[i])return 1;}
        }
    }
    std::printf("boot_window_resources_test:5 installed icon sizes/%u checks/0\n",checks);
}
