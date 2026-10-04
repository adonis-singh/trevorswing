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
bool useServer=false;
uint32_t (*nativeDirectory)(uint64_t,uint32_t,uint64_t)=nullptr;
uint64_t* directoryOutput=nullptr;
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
    if(useServer){directoryOutput=reinterpret_cast<uint64_t*>(output);return nativeDirectory(output,access,object);}
    const auto name=read<uint64_t>(object,0x10);
    InputDirectoryAttributes attributes{{read<uint64_t>(name,8),read<uint16_t>(name)},read<uint16_t>(name,2),
        read<uint32_t>(object),read<uint32_t>(object,0x18),read<uint64_t>(object,8),read<uint64_t>(object,0x20),read<uint64_t>(object,0x28)};
    directory(access,attributes);std::memcpy(reinterpret_cast<void*>(output),&handle,8);
    return trial%3==0?0:trial%3==1?0xc0000034u:0x40000000u;
}
struct ServerEvent {
    std::array<uint8_t,64> packet;
    std::vector<uint8_t> name;
    uint64_t output;
    bool operator==(const ServerEvent&)const=default;
};
std::vector<ServerEvent> serverEvents;
uint32_t serverRequest(std::array<uint8_t,64>& packet,std::span<const uint8_t> name){
    serverEvents.push_back({packet,{name.begin(),name.end()},*directoryOutput});
    const uint32_t reply=trial%4==0?0u:trial%4==1?0x80000000u:trial%4==2?UINT32_MAX:uint32_t(handle);
    std::memcpy(packet.data()+8,&reply,4);
    return trial%3==0?0:trial%3==1?0xc0000034u:0x40000000u;
}
uint32_t nativeServer(uint64_t info){
    std::array<uint8_t,64> packet;std::memcpy(packet.data(),reinterpret_cast<void*>(info),packet.size());
    const auto count=read<uint32_t>(info,0x40);
    if(count>1)throw std::runtime_error("native directory request data count");
    const auto bytes=count?read<uint32_t>(info,0x58):0u;
    if(read<uint32_t>(info,4)!=bytes)throw std::runtime_error("native directory request size");
    const std::span<const uint8_t> name{count?reinterpret_cast<const uint8_t*>(read<uint64_t>(info,0x50)):nullptr,bytes};
    const auto status=serverRequest(packet,name);
    std::memcpy(reinterpret_cast<void*>(info+8),packet.data()+8,4);return status;
}
InputDirectoryResult portDirectory(uint32_t access,const InputDirectoryAttributes& attributes,InputDirectoryServerServices& services){
    std::array<uint8_t,0x30> object{};std::array<uint8_t,16> name{};
    auto write=[]<class T>(auto& bytes,unsigned off,T value){std::memcpy(bytes.data()+off,&value,sizeof value);};
    write(name,0,uint16_t(attributes.name.bytes));write(name,2,attributes.maximumBytes);write(name,8,attributes.name.data);
    write(object,0,attributes.length);write(object,8,attributes.root);write(object,0x10,reinterpret_cast<uint64_t>(name.data()));
    write(object,0x18,attributes.attributes);write(object,0x20,attributes.securityDescriptor);write(object,0x28,attributes.securityQualityOfService);
    uint64_t result=UINT64_MAX;directoryOutput=&result;
    const auto status=openInputDirectoryObject(result,access,reinterpret_cast<uint64_t>(object.data()),services);
    return {status,result};
}
}
int main(int argc,char** argv)try{
    if(argc!=3)throw std::runtime_error("installed win32u and ntdll required");NativeElf image(argv[1]);NativeElf ntdll(argv[2]);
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
    if(ntdll.symbol("NtOpenDirectoryObject")!=0x5a190||ntdll.symbol("validate_open_object_attributes")!=0x56970||
       ntdll.symbol("wine_server_call")!=0x457f0)throw std::runtime_error("native NT directory source changed");
    const std::array<std::pair<unsigned,unsigned>,2> sources{{{0x5a190,226},{0x56970,79}}};
    std::array<std::vector<uint8_t>,2> originals;
    for(unsigned i=0;i<sources.size();++i)originals[i]={ntdll.memory+sources[i].first,ntdll.memory+sources[i].first+sources[i].second};
    const uint8_t jump[]{0xff,0x25,0,0,0,0};const auto callback=reinterpret_cast<uint64_t>(&nativeServer);
    auto* leaf=ntdll.memory+0x457f0;std::memcpy(leaf,jump,6);std::memcpy(leaf+6,&callback,8);
    nativeDirectory=reinterpret_cast<uint32_t(*)(uint64_t,uint32_t,uint64_t)>(ntdll.memory+0x5a190);
    InputDirectoryServerServices server{serverRequest};std::mt19937_64 newRng(0x5a19056970ULL);
    uint64_t newChecks=0,valid=0,rejected=0,composed=0;
    for(trial=0;trial<20000;++trial){
        alignas(8) std::array<uint8_t,0x30> object;alignas(8) std::array<uint8_t,16> name;
        alignas(8) std::array<uint8_t,128> text;
        for(auto& b:object)b=uint8_t(newRng());for(auto& b:name)b=uint8_t(newRng());for(auto& b:text)b=uint8_t(newRng());
        auto write=[]<class T>(auto& bytes,unsigned off,T value){std::memcpy(bytes.data()+off,&value,sizeof value);};
        const auto root=std::array<uint64_t,8>{0,4,UINT32_MAX,UINT64_MAX,UINT64_MAX-15,0x123456780ULL,0x80000000ULL,0xffffffff80000000ULL}[trial%8];
        write(object,0,uint32_t(trial%9==1?0x28:0x30));write(object,8,root);
        write(object,0x10,trial%9==2?uint64_t(0):reinterpret_cast<uint64_t>(name.data()));
        write(name,0,uint16_t((newRng()%64)*2+(trial%9==3)));
        write(name,8,reinterpret_cast<uint64_t>(text.data())+(trial%9==4));
        const auto attrs=trial%9==0?uint64_t(0):reinterpret_cast<uint64_t>(object.data());const auto access=uint32_t(newRng());handle=newRng();
        const auto beforeObject=object;const auto beforeName=name;const auto beforeText=text;
        uint64_t output=newRng();directoryOutput=&output;serverEvents.clear();
        const auto expected=nativeDirectory(reinterpret_cast<uint64_t>(&output),access,attrs);
        const auto expectedOutput=output;const auto expectedEvents=serverEvents;
        output=newRng();serverEvents.clear();const auto actual=openInputDirectoryObject(output,access,attrs,server);
        auto check=[&](bool value,const char* label){++newChecks;if(!value){std::fprintf(stderr,"NT trial%u %s\n",trial,label);throw std::runtime_error("native NT directory differential mismatch");}};
        check(actual==expected&&output==expectedOutput,"status/output");check(serverEvents==expectedEvents,"request/payload/order/output-before-call");
        check(object==beforeObject&&name==beforeName&&text==beforeText,"all input memory unchanged");
        valid+=!expectedEvents.empty();rejected+=expectedEvents.empty();
    }
    useServer=true;
    InputNamespaceServices composedServices{services.sessionId,[&](uint32_t access,const InputDirectoryAttributes& a){return portDirectory(access,a,server);}};
    for(trial=0;trial<4000;++trial){
        session=uint32_t(newRng());handle=newRng();std::memcpy(peb.data()+0x2c0,&session,4);
        // The complete win32u parent owns its output slot. Server snapshots omit
        // that stack address; its defined value is still read at each call.
        uint64_t output=0;directoryOutput=&output;serverEvents.clear();order.clear();
        const auto expected=native();const auto expectedEvents=serverEvents;const auto expectedOrder=order;
        serverEvents.clear();order.clear();const auto actual=openInputWindowStationDirectory(composedServices);
        ++newChecks;if(actual!=expected||serverEvents!=expectedEvents||order!=expectedOrder)throw std::runtime_error("complete client→NT directory composition mismatch");
        composed+=expected!=0;
    }
    for(unsigned i=0;i<sources.size();++i){++newChecks;if(std::memcmp(ntdll.memory+sources[i].first,originals[i].data(),originals[i].size()))
        throw std::runtime_error("original NT directory parent modified");}
    std::printf("input_directory:20000 NT roots+4000 full client chains/%llu new state-request-name-order checks0; valid%llu/rejected%llu/positive%llu; original226+79B and prior12000 roots intact, actual namespace server controlled\n",
        (unsigned long long)newChecks,(unsigned long long)valid,(unsigned long long)rejected,(unsigned long long)composed);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"input_namespace:%s\n",e.what());return 2;}
