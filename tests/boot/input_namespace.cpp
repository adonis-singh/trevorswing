// Complete original1683a0; compare every source-defined NT attribute/name/result and provider order.
#include "input_namespace.h"
#include "native_elf.h"
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
std::array<uint8_t,0x80> teb{};
std::array<uint8_t,0x300> peb{};
uint32_t trial,session;
uint64_t handle;
std::vector<unsigned> order;
std::vector<std::array<uint64_t,8>> calls;
std::vector<std::vector<uint16_t>> names;
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,(void*)(p+off),sizeof v);return v;}
uint64_t currentTeb(){order.push_back(0);return reinterpret_cast<uint64_t>(teb.data());}
void directory(uint32_t access,const InputDirectoryAttributes& attributes){
    order.push_back(1);
    calls.push_back({access,attributes.length,attributes.root,attributes.attributes,attributes.securityDescriptor,
        attributes.securityQualityOfService,attributes.name.bytes,attributes.maximumBytes});
    if(attributes.name.bytes+2!=attributes.maximumBytes||attributes.maximumBytes>128)throw std::runtime_error("native directory string extent");
    const auto* text=reinterpret_cast<const uint16_t*>(attributes.name.data);
    names.emplace_back(text,text+attributes.maximumBytes/2);
}
uint32_t openDirectory(uint64_t output,uint32_t access,uint64_t object){
    const auto name=read<uint64_t>(object,0x10);
    InputDirectoryAttributes attributes{{read<uint64_t>(name,8),read<uint16_t>(name)},read<uint16_t>(name,2),
        read<uint32_t>(object),read<uint32_t>(object,0x18),read<uint64_t>(object,8),read<uint64_t>(object,0x20),read<uint64_t>(object,0x28)};
    directory(access,attributes);std::memcpy(reinterpret_cast<void*>(output),&handle,8);
    return trial%3==0?0:trial%3==1?0xc0000034u:0x40000000u;
}
}
int main(int argc,char** argv)try{
    if(argc!=2)throw std::runtime_error("installed win32u required");NativeElf image(argv[1]);
    if(image.symbol("get_winstations_dir_handle")!=0x1683a0)throw std::runtime_error("native directory source changed");
    const auto address=image.memory+0x1683a0;const std::vector<uint8_t> original(address,address+0xed);
    if(std::strcmp(reinterpret_cast<const char*>(image.memory+0x194068),"\\Sessions\\%u\\Windows\\WindowStations"))
        throw std::runtime_error("native directory format changed");
    image.bind("NtCurrentTeb",&currentTeb);image.bind("snprintf",&std::snprintf);image.bind("NtOpenDirectoryObject",&openDirectory);
    const auto pebAddress=reinterpret_cast<uint64_t>(peb.data());std::memcpy(teb.data()+0x60,&pebAddress,8);
    InputNamespaceServices services{[]{order.push_back(0);return read<uint32_t>(reinterpret_cast<uint64_t>(peb.data()),0x2c0);},
        [](uint32_t access,const InputDirectoryAttributes& attributes){directory(access,attributes);
            return InputDirectoryResult{trial%3==0?0:trial%3==1?0xc0000034u:0x40000000u,handle};}};
    const auto native=reinterpret_cast<uint64_t(*)()>(address);std::mt19937_64 rng(0x1683a0194068ULL);
    uint64_t checks=0,positives=0;
    for(trial=0;trial<12000;++trial){
        session=trial<4?std::array<uint32_t,4>{0,1,UINT32_MAX,0x80000000u}[trial]:uint32_t(rng());handle=rng();
        std::memcpy(peb.data()+0x2c0,&session,4);order.clear();calls.clear();names.clear();
        const auto expected=native();const auto expectedOrder=order;const auto expectedCalls=calls;const auto expectedNames=names;
        order.clear();calls.clear();names.clear();const auto actual=openInputWindowStationDirectory(services);
        auto check=[&](bool value,const char* label){++checks;if(!value){std::fprintf(stderr,"trial%u %s\n",trial,label);
            throw std::runtime_error("native namespace protocol difference");}};
        check(actual==expected,"return/status");check(order==expectedOrder,"provider order");
        check(calls==expectedCalls,"all defined NT attributes");check(names==expectedNames,"whole defined UTF16 buffer including terminator");positives+=expected!=0;
    }
    ++checks;if(std::memcmp(address,original.data(),original.size()))throw std::runtime_error("original namespace parent modified");
    std::printf("input_namespace:12000 original roots/%llu request/name/result/order checks/0;%llu nonzero handles; original237B intact, actual session/directory providers controlled\n",
        (unsigned long long)checks,(unsigned long long)positives);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"input_namespace:%s\n",e.what());return 2;}
