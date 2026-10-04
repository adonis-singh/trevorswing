// Replay the original user32 probe's actual MSG/time/point outputs, not a clock substitute.
#include "boot.h"
#include "host.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <chrono>

int main(int argc,char** argv) {
    if(argc<2||argc>4)return 2;
    std::ifstream input(argv[1]);if(!input)return 2;
    std::array<std::array<uint8_t,48>,4> native{};
    unsigned found=0;bool completed=false,waited=false;
    for(std::string line;std::getline(input,line);) {
        if(line=="COMPLETE")completed=true;
        if(line.starts_with("MessageWait afterpeek result1 error3735928559 elapsed")) {
            waited=std::stoull(line.substr(line.find("elapsed")+7))>=40;
        }
        if(!line.starts_with("MessagePeek "))continue;
        if(found==native.size())return 2;
        const auto at=line.find("bytes ");if(at==std::string::npos)return 2;
        std::istringstream bytes(line.substr(at+6));unsigned byte=0;
        for(auto& value:native[found]){if(!(bytes>>std::hex>>byte)||byte>255)return 2;value=uint8_t(byte);}
        ++found;
    }
    if(found!=4||!completed||!waited||native[0]!=native[1])return 2;
    tse::boot::WindowMessage first,second;
    std::memcpy(&first,native[0].data(),48);std::memcpy(&second,native[2].data(),48);
    if(first.window||second.window||first.message!=0x8011||second.message!=0x8012)return 2;
    unsigned checks=0;
    auto check=[&](bool value){++checks;if(!value){std::fprintf(stderr,"message contract%u\n",checks);std::exit(1);}};
    std::array<uint8_t,80> output;output.fill(0xcd);
    const auto guard=output;

    // Production import + actual serialized guest wait. The original MSG time and
    // point are the controlled source inputs; this does not invent a platform clock.
    struct Counter final:tse::timer::TimerHost {uint64_t counter()override{return 0;}} counter;
    tse::boot::host::init(argc>=3?argv[2]:"data/scratch/engine-ambient/boot/message-cache","",counter,10000000);
    const auto owner=uint32_t(tse::boot::host::hostGetCurrentThreadId());
    std::mutex mutex;std::condition_variable ready;
    std::vector<tse::boot::PostedMessage> pending{{owner,first}};
    bool activeRejected=false,replacementRejected=false;
    unsigned timedPolls=0;
    tse::boot::setMessageSource([&](uint32_t timeout){
        try{tse::boot::setMessageSource({});}catch(const std::logic_error&){activeRejected=true;}
        try{tse::boot::setMessageSource([](uint32_t){return std::vector<tse::boot::PostedMessage>{};});}
        catch(const std::logic_error&){replacementRejected=true;}
        check(timeout<=50);
        std::unique_lock lock(mutex);
        if(timeout){++timedPolls;ready.wait_for(lock,std::chrono::milliseconds(timeout),[&]{return !pending.empty();});}
        auto messages=std::move(pending);pending.clear();return messages;
    });
    alignas(16)std::array<uint8_t,4096> stack;stack.fill(0xab);
    const auto rsp=(uint64_t)stack.data()+stack.size()-256+8;
    auto import=[&](uint64_t slot,uint64_t out=0,uint32_t remove=0){
        tse::boot::CallbackRegisters registers;
        for(unsigned i=0;i<16;++i){registers.gpr[i]=0xa5a5a5a500000000ull+i;
            for(unsigned lane=0;lane<4;++lane)registers.xmm[i][lane]=0xabab0000+i*4+lane;}
        registers.gpr[1]=out;registers.gpr[2]=0;registers.gpr[8]=0;registers.gpr[9]=0;registers.gpr[4]=rsp;
        // Entry RSP includes the return slot; the native fifth argument is+28.
        std::memcpy((void*)(rsp+0x28),&remove,4);
        const auto before=registers;const auto beforeStack=stack;
        tse::boot::runImportCallback(rsp,slot,registers);
        auto expected=before;expected.gpr[0]=registers.gpr[0];
        check(registers.gpr==expected.gpr&&registers.xmm==expected.xmm&&stack==beforeStack);
        check(registers.gpr[0]<=UINT32_MAX);return registers.gpr[0];
    };
    tse::boot::host::hostSetLastError(0xdeadbeef);
    check(import(0x51219cc)==1&&tse::boot::host::hostGetLastError()==0xdeadbeef);
    auto importPeek=[&](unsigned ref,uint32_t remove,bool expected){
        output=guard;tse::boot::host::hostSetLastError(0xdeadbeef);
        check(import(0x512191c,(uint64_t)(output.data()+17),remove)==expected);
        auto wanted=guard;std::memcpy(wanted.data()+17,native[ref].data(),48);check(output==wanted);
        check(tse::boot::host::hostGetLastError()==(expected?1400u:0xdeadbeefu));
    };
    importPeek(0,0,true);
    std::thread poster([&]{
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        {std::lock_guard lock(mutex);pending.push_back({owner,second});}ready.notify_one();
    });
    tse::boot::host::hostSetLastError(0xdeadbeef);
    check(import(0x51219cc)==1&&tse::boot::host::hostGetLastError()==0xdeadbeef);
    poster.join();check(timedPolls&&activeRejected&&replacementRejected);
    importPeek(1,1,true);importPeek(2,1,true);importPeek(3,1,false);
    bool flagsRejected=false;try{import(0x512191c,(uint64_t)(output.data()+17),2);}
    catch(const std::invalid_argument&){flagsRejected=true;}check(flagsRejected&&output==guard);
    // Invalid source owners fail before queue writes; retained bindings survive exceptions.
    tse::boot::setMessageSource([&](uint32_t){return std::vector<tse::boot::PostedMessage>{{UINT32_MAX,first}};});
    bool badOwner=false;try{import(0x51219cc);}catch(const std::invalid_argument&){badOwner=true;}check(badOwner);
    tse::boot::setMessageSource({});
    bool missing=false;try{import(0x51219cc);}catch(const std::logic_error&){missing=true;}check(missing);
    if(argc==4){
        std::ifstream keys(argv[3]);unsigned chars=0,returns=0;bool complete=false;
        for(std::string line;std::getline(keys,line);){
            if(line=="COMPLETE")complete=true;
            if(line.starts_with("CharTranslate index")){
                unsigned index=0,result=0,error=0;
                check(std::sscanf(line.c_str(),"CharTranslate index%u result%u error%u",&index,&result,&error)==3&&index==returns++&&result==1&&error==0xdeadbeef);
            }
            if(!line.starts_with("CharMessage index"))continue;
            unsigned index=0,foundChar=0,error=0,same=0;
            check(std::sscanf(line.c_str(),"CharMessage index%u found%u error%u sameWindow%u",&index,&foundChar,&error,&same)==4&&index==chars++&&foundChar==1&&error==0xdeadbeef&&same==1);
            std::istringstream data(line.substr(line.find("bytes ")+6));std::array<uint8_t,48> message{};unsigned byte=0;
            for(auto& value:message){if(!(data>>std::hex>>byte)||byte>255)return 2;value=uint8_t(byte);}
            auto expected=guard;std::memcpy(expected.data()+17,message.data(),message.size());output=expected;
            // Deliberately retain actual native padding/time/point; translation
            // has no provider/window/keyboard-state prerequisite on this edge.
            tse::boot::host::hostSetLastError(0xdeadbeef);
            check(import(0x51219b4,(uint64_t)(output.data()+17))==1);
            check(output==expected&&tse::boot::host::hostGetLastError()==0xdeadbeef);
        }
        check(complete&&chars==4&&returns==4);
    }
    std::printf("boot_messages_test:original posted/wake/peek/remove capture,%u whole48B+guard+newness+productionGPR/XMM/stack/error/lifetime checks0; source clock/service not substituted\n",checks);
}
