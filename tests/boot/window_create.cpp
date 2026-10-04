// Wine create protocol fields/rejection and actual SDL ownership, across the UI executor.
#include "boot.h"
#include "host.h"
#include "tse/platform_window.h"
#include "tse/render_device.h"
#include "tse/gta_image.h"
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <thread>
#include <fstream>
#include <sstream>
#include <vector>
struct Counter : tse::timer::TimerHost {uint64_t counter()override{return 0;}};
struct GeometryNotification {
    uint32_t message;uint64_t wparam,lparam,result;
    bool operator==(const GeometryNotification&)const=default;
};
struct GeometryPosition {
    uint32_t flags;uint64_t result=~0ull;uint32_t error=0;
    std::vector<GeometryNotification> notifications;
};
struct GeometryPoint {
    int32_t x,y;uint32_t result,error;std::array<uint8_t,16> bytes;
};
struct GeometryMonitor {uint32_t flags;bool valid,primary;uint32_t error;};
struct GeometryCase {
    uint32_t style;int x,y,width,height,clientWidth=0,clientHeight=0,clientX=0,clientY=0;
    std::vector<GeometryNotification> creation;
    std::vector<GeometryPosition> positions;
    std::vector<GeometryPoint> points;
    std::vector<GeometryMonitor> monitors;
};
struct GeometryReference {std::vector<GeometryCase> cases;GeometryPoint invalid{};};
GeometryReference readGeometry(const char* path){
    std::ifstream input(path);GeometryReference reference;auto& cases=reference.cases;GeometryCase* current=nullptr;bool complete=false,haveInvalid=false;
    for(std::string line;std::getline(input,line);){
        unsigned index=0,style=0,flags=0,message=0,error=0,pointResult=0,valid=0,primary=0;int x=0,y=0,width=0,height=0;
        unsigned long long wparam=0,lparam=0;long long result=0;char phase[16]{};
        if(std::sscanf(line.c_str(),"GeometryBegin index%u style%x x%d y%d width%d height%d",&index,&style,&x,&y,&width,&height)==6){
            if(current||index!=cases.size())throw std::runtime_error("native geometry case order");
            cases.push_back({style,x,y,width,height});current=&cases.back();
        }else if(std::sscanf(line.c_str(),"GeometryBounds width%d height%d x%d y%d",&width,&height,&x,&y)==4){
            if(!current)throw std::runtime_error("native geometry bounds without case");
            current->clientWidth=width;current->clientHeight=height;current->clientX=x;current->clientY=y;
        }else if(std::sscanf(line.c_str(),"GeometryPosition flags%x",&flags)==1){
            if(!current)throw std::runtime_error("native geometry position without case");
            current->positions.push_back({flags});
        }else if(std::sscanf(line.c_str(),"GeometryMonitor flags%u valid%u primary%u error%u",&flags,&valid,&primary,&error)==4){
            if(!current)throw std::runtime_error("native geometry monitor without case");
            current->monitors.push_back({flags,bool(valid),bool(primary),error});
        }else if(std::sscanf(line.c_str(),"GeometryMessage %15s message%u w%llu l%llu result%lld",phase,&message,&wparam,&lparam,&result)==5){
            if(!current)throw std::runtime_error("native geometry notification without case");
            GeometryNotification notification{message,wparam,lparam,uint64_t(result)};
            if(!std::strcmp(phase,"create"))current->creation.push_back(notification);
            else if(!std::strcmp(phase,"position")&&!current->positions.empty())current->positions.back().notifications.push_back(notification);
            else if(std::strcmp(phase,"destroy"))throw std::runtime_error("native geometry notification phase");
        }else if(std::sscanf(line.c_str(),"GeometryResult result%lld error%u",&result,&error)==2){
            if(!current||current->positions.empty())throw std::runtime_error("native geometry result without position");
            current->positions.back().result=uint64_t(result);current->positions.back().error=error;
        }else if(std::sscanf(line.c_str(),"GeometryPoint x%d y%d result%u error%u",&x,&y,&pointResult,&error)==4||
                 std::sscanf(line.c_str(),"GeometryInvalidPoint result%u error%u",&pointResult,&error)==2){
            const bool invalid=line.starts_with("GeometryInvalidPoint ");
            GeometryPoint point{x,y,pointResult,error,{}};
            std::istringstream data(line.substr(line.find("bytes")+5));unsigned byte=0;
            for(auto& out:point.bytes){if(!(data>>std::hex>>byte)||byte>255)throw std::runtime_error("native geometry POINT bytes");out=uint8_t(byte);}
            if(invalid){point.x=-120;point.y=50;reference.invalid=point;haveInvalid=true;}
            else if(current)current->points.push_back(point);
            else throw std::runtime_error("native geometry point without case");
        }else if(line=="GeometryEnd")current=nullptr;
        else if(line=="COMPLETE")complete=true;
    }
    if(!complete||current||!haveInvalid||cases.size()!=16)throw std::runtime_error("incomplete native geometry probe");
    for(const auto& test:cases){
        if(test.positions.size()!=7||test.points.size()!=17||test.monitors.size()!=3||test.clientWidth<=0||test.clientHeight<=0)throw std::runtime_error("incomplete native geometry case");
        for(const auto& position:test.positions)if(position.result!=0||position.error!=0xdeadbeef)throw std::runtime_error("unexpected native geometry result");
    }
    return reference;
}
struct WindowDefaultReference {uint32_t style,message,error;uint64_t wparam,lparam,result;};
std::vector<WindowDefaultReference> readDefaults(const char* path){
    std::ifstream input(path);std::vector<WindowDefaultReference> cases;bool complete=false;
    for(std::string line;std::getline(input,line);){
        unsigned style=0,message=0,error=0,same=0;unsigned long long wparam=0,lparam=0;long long result=0;
        if(std::sscanf(line.c_str(),"WindowDefault style%x message%x w%llu l%llu result%lld error%u stateSame%u",
            &style,&message,&wparam,&lparam,&result,&error,&same)==7){
            if(!same)throw std::runtime_error("native default handler changed observable state");
            cases.push_back({style,message,error,wparam,lparam,uint64_t(result)});
        }else if(line=="COMPLETE")complete=true;
    }
    if(!complete||cases.size()!=10)throw std::runtime_error("incomplete native default-window probe");
    return cases;
}
struct CharacterReference {tse::boot::WindowMessage message{};uint64_t result=0;uint32_t error=0;};
struct MouseReference {
    tse::boot::WindowMessage message{};
    uint64_t dispatch,thread;
    uint32_t translate,translateError,dispatchError,threadError;
};
std::vector<MouseReference> readMouseMessages(const char* path){
    std::ifstream input(path);std::vector<MouseReference> cases;
    unsigned translations=0,dispatches=0,threads=0;bool complete=false,dead=false;
    for(std::string line;std::getline(input,line);){
        unsigned index=0,error=0,calls=0,same=0,translated=0,found=0;unsigned long long result=0;
        if(std::sscanf(line.c_str(),"MouseMessage index%u found%u error%u sameWindow%u bytes",&index,&found,&error,&same)==4){
            if(index!=cases.size()||found!=1||error!=0xdeadbeef||same!=1)throw std::runtime_error("native mouse MSG order/error/identity");
            MouseReference test{};std::istringstream bytes(line.substr(line.find("bytes ")+6));unsigned value=0;
            auto* out=reinterpret_cast<uint8_t*>(&test.message);
            for(unsigned i=0;i<sizeof test.message;++i){if(!(bytes>>std::hex>>value)||value>255)throw std::runtime_error("native mouse MSG bytes");out[i]=uint8_t(value);}
            if(!test.message.window||test.message.message!=0x200+index%15)throw std::runtime_error("native mouse MSG identity");
            cases.push_back(test);
        }else if(std::sscanf(line.c_str(),"MouseTranslate index%u result%u error%u inputSame%u",&index,&translated,&error,&same)==4){
            if(index!=translations++||index>=cases.size()||!same)throw std::runtime_error("native mouse translation order/input");
            cases[index].translate=translated;cases[index].translateError=error;
        }else if(std::sscanf(line.c_str(),"MouseDispatch index%u result%llu error%u calls%u inputSame%u",&index,&result,&error,&calls,&same)==5){
            if(index!=dispatches++||index>=cases.size()||calls!=index+1||!same)throw std::runtime_error("native mouse dispatch order/input");
            cases[index].dispatch=result;cases[index].dispatchError=error;
        }else if(std::sscanf(line.c_str(),"MouseThreadDispatch index%u result%llu error%u calls%u inputSame%u",&index,&result,&error,&calls,&same)==5){
            if(index!=threads++||index>=cases.size()||calls!=index+1||!same)throw std::runtime_error("native mouse thread dispatch order/input");
            cases[index].thread=result;cases[index].threadError=error;
        }else if(std::sscanf(line.c_str(),"DeadMouseDispatch result%llu error%u calls%u",&result,&error,&calls)==3){
            if(result||error!=1400||calls!=90)throw std::runtime_error("native mouse stale window dispatch");dead=true;
        }else if(line=="COMPLETE")complete=true;
    }
    if(!complete||!dead||cases.size()!=90||translations!=90||dispatches!=90||threads!=90)
        throw std::runtime_error("incomplete native mouse message probe");
    return cases;
}
std::vector<CharacterReference> readCharacters(const char* path){
    std::ifstream input(path);std::vector<CharacterReference> cases;unsigned dispatches=0;bool complete=false,dead=false;
    for(std::string line;std::getline(input,line);){
        unsigned index=0,error=0,calls=0;unsigned long long result=0;
        if(std::sscanf(line.c_str(),"CharMessage index%u found1 error3735928559 sameWindow1 bytes",&index)==1&&line.starts_with("CharMessage ")){
            if(index!=cases.size())throw std::runtime_error("native character message order");
            CharacterReference test;std::istringstream bytes(line.substr(line.find("bytes ")+6));unsigned value=0;
            auto* out=reinterpret_cast<uint8_t*>(&test.message);
            for(unsigned i=0;i<sizeof test.message;++i){if(!(bytes>>std::hex>>value)||value>255)throw std::runtime_error("native character MSG bytes");out[i]=uint8_t(value);}
            if(test.message.message!=0x102||!test.message.window)throw std::runtime_error("native character MSG identity");
            cases.push_back(test);
        }else if(std::sscanf(line.c_str(),"CharDispatch index%u result%llu error%u calls%u",&index,&result,&error,&calls)==4){
            if(index!=dispatches++||index>=cases.size()||calls!=index+1)throw std::runtime_error("native character dispatch order");
            cases[index].result=result;cases[index].error=error;
        }else if(std::sscanf(line.c_str(),"DeadCharDispatch result%llu error%u calls%u",&result,&error,&calls)==3){
            if(result||error!=1400||calls!=4)throw std::runtime_error("native stale character dispatch");dead=true;
        }else if(line=="COMPLETE")complete=true;
    }
    if(!complete||!dead||cases.size()!=4||dispatches!=4)throw std::runtime_error("incomplete native character dispatch probe");
    return cases;
}
int main(int argc,char** argv) try {
    if(argc<3||argc>8)return 2;
    const auto geometry=argc>=5?readGeometry(argv[4]):GeometryReference{};
    const auto defaults=argc>=6?readDefaults(argv[5]):std::vector<WindowDefaultReference>{};
    const auto characters=argc>=7?readCharacters(argv[6]):std::vector<CharacterReference>{};
    const auto mouse=argc==8?readMouseMessages(argv[7]):std::vector<MouseReference>{};
    tse::boot::WindowMessage postedReference{};bool havePostedReference=false;
    if(argc>=4){
        std::ifstream input(argv[3]);
        for(std::string line;std::getline(input,line);)if(line.starts_with("WindowPostedPeek found1 error3735928559 sameWindow1 bytes ")){
            std::istringstream bytes(line.substr(line.find("bytes ")+6));unsigned value=0;
            auto* out=reinterpret_cast<uint8_t*>(&postedReference);
            for(unsigned i=0;i<sizeof postedReference;++i){if(!(bytes>>std::hex>>value)||value>255)return 2;out[i]=uint8_t(value);}
            havePostedReference=true;
        }
        if(!havePostedReference||postedReference.message!=0x8017||!postedReference.window)return 2;
    }
    tse::PlatformVideo video;tse::PlatformExecutor executor;tse::GraphicsDevice owner(video.instanceExtensions());
    const auto device=owner.handle();const auto uiThread=std::this_thread::get_id();unsigned paints=0;
    tse::boot::setWindowServices(&video,[&](auto operation){executor.invoke(std::move(operation));},[&](auto& window,uint32_t color){
        if(std::this_thread::get_id()!=uiThread||color)throw std::runtime_error("native paint service context/colour");
        tse::paintWindow(window,device,{uint8_t(color),uint8_t(color>>8),uint8_t(color>>16)});++paints;
    });
    std::atomic<bool> done=false;std::exception_ptr failure;unsigned checks=0,creates=0,geometryCalls=0,pointCalls=0,monitorCalls=0,defaultCalls=0,characterCalls=0,mouseCalls=0;
    Counter counter;
    std::thread worker([&]{try {
        auto check=[&](bool ok){++checks;if(!ok)throw std::runtime_error("window-create check"+std::to_string(checks));};
        tse::mapGtaImage(argv[2]);tse::boot::host::init(argv[1],argv[2],counter,10000000);
        using namespace tse::boot::host;
        check(hostSetProcessDpiAwarenessContext(uint64_t(-4))==1);
        alignas(16)std::array<uint8_t,4096> stack{};
        const uint64_t rsp=(uint64_t)stack.data()+stack.size()-256+8;
        auto invoke=[&](uint64_t slot,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint64_t d=0){
            tse::boot::CallbackRegisters r{};r.gpr[1]=a;r.gpr[2]=b;r.gpr[8]=c;r.gpr[9]=d;
            tse::boot::runImportCallback(rsp,slot,r);check(r.gpr[4]==rsp);return r.gpr[0];
        };
        for(unsigned sample=0;sample<9;++sample){
            std::optional<uint32_t> before,after;
            executor.invoke([&]{before=video.nativeUptime();});
            const auto guarded=stack;hostSetLastError(0xdeadbeef);
            tse::boot::CallbackRegisters r{};
            for(unsigned i=0;i<16;++i){r.gpr[i]=0x1122334455667788ull+i;r.xmm[i].fill(0xaabbccdd+sample+i);}
            const auto input=r;
            tse::boot::runImportCallback(rsp,0x5121f0c,r);
            executor.invoke([&]{after=video.nativeUptime();});
            check(before&&after);
            check(r.gpr[0]<=UINT32_MAX&&uint32_t(r.gpr[0]-*before)<=uint32_t(*after-*before));
            r.gpr[0]=input.gpr[0];r.gpr[4]=input.gpr[4];
            check(r.gpr==input.gpr&&r.xmm==input.xmm&&stack==guarded&&hostGetLastError()==0xdeadbeef);
        }
        auto put=[]<class T>(void* pointer,unsigned offset,T value){std::memcpy((uint8_t*)pointer+offset,&value,sizeof value);};
        auto read=[]<class T>(uint64_t pointer,unsigned offset){T value;std::memcpy(&value,(void*)(pointer+offset),sizeof value);return value;};
        const auto icon=invoke(0x51218e4,tse::kGtaImageBase,32512),cursor=invoke(0x51218dc,0,32512),brush=invoke(0x5121f44,4);
        hostSetLastError(0xdeadbeef);
        check(invoke(0x5121884)==0x08090809&&hostGetLastError()==0xdeadbeef);
        check(invoke(0x5121884,hostGetCurrentThreadId())==0x08090809&&hostGetLastError()==0xdeadbeef);
        for(uint64_t capacity=0;capacity<=8;++capacity){
            std::array<uint64_t,10> layouts{};layouts.fill(0xcdcdcdcdcdcdcdcd);const auto before=layouts;
            hostSetLastError(0xdeadbeef);
            check(invoke(0x512188c,capacity,capacity?(uint64_t)(layouts.data()+1):0)==1);
            if(capacity){check(layouts[1]==0x08090809);layouts[1]=before[1];check(hostGetLastError()==0xdeadbeef);}
            else check(hostGetLastError()==0);
            check(layouts==before);
        }
        const char16_t name[]=u"TrevorSwingNativeCreateContract",title[]=u"Native Window CPU Probe";
        const auto callback=tse::gtaAddr(0xf02a30);uint32_t requested=0;unsigned reject=0;
        bool positioning=false;uint64_t expectedAfter=0;
        unsigned postedDispatches=0;
        std::vector<tse::boot::PostedMessage> posted;
        if(havePostedReference)tse::boot::setMessageSource([&](uint32_t timeout){
            check(timeout==0);auto ready=std::move(posted);posted.clear();return ready;
        });
        std::vector<uint32_t> messages;
        bool geometryMode=false;std::vector<GeometryNotification> geometryNotifications;
        const auto requestingThread=std::this_thread::get_id();
        tse::boot::setExternalCallback(callback,[&](auto& r){
            check(std::this_thread::get_id()==requestingThread);check((r.gpr[4]&15)==8);
            const auto handle=r.gpr[1],data=r.gpr[9];const auto message=uint32_t(r.gpr[2]);messages.push_back(message);
            if(geometryMode){
                r.gpr[0]=hostDefWindowProcW(handle,message,r.gpr[8],data);
                if(message==3||message==5)geometryNotifications.push_back({message,r.gpr[8],data,r.gpr[0]});
                return;
            }
            if(message==0x8017||message==0x102||(message>=0x200&&message<=0x20e)){
                ++postedDispatches;r.gpr[0]=r.gpr[8]^r.gpr[9];return;}
            if(message==0x81||message==1) {
                check(read.template operator()<uint32_t>(data,48)==requested);
                check(read.template operator()<uint32_t>(data,72)==((requested&0xc00000)?0x100u:0));
                check(read.template operator()<int32_t>(data,32)==360&&read.template operator()<int32_t>(data,36)==640);
                check(read.template operator()<int32_t>(data,40)==50&&read.template operator()<int32_t>(data,44)==40);
                check(read.template operator()<uint64_t>(data,8)==tse::kGtaImageBase);
                check(read.template operator()<uint64_t>(data,24)==0&&read.template operator()<uint64_t>(data,16)==0);
                check(read.template operator()<uint64_t>(data,56)==(uint64_t)title&&read.template operator()<uint64_t>(data,64)==(uint64_t)name);
                check(read.template operator()<uint64_t>(data,0)==0);
                std::array<int32_t,4> client{};check(hostGetClientRect(handle,(uint64_t)client.data())==1);
                check(client==std::array<int32_t,4>{0,0,640,360});
            }
            if(message==0x46||message==0x47){
                check(positioning&&r.gpr[8]==0);
                check(read.template operator()<uint64_t>(data,0)==handle);
                check(read.template operator()<uint64_t>(data,8)==expectedAfter);
                const std::array<int32_t,4> expected=message==0x46?std::array<int32_t,4>{0,0,0,0}:std::array<int32_t,4>{40,50,640,360};
                for(unsigned field=0;field<4;++field)check(read.template operator()<int32_t>(data,0x10+4*field)==expected[field]);
                check(read.template operator()<uint32_t>(data,0x20)==(message==0x46?3u:0x1803u));
                if(message==0x47)check(bool(hostGetWindowLongPtrA(handle,uint64_t(-20))&8)==(expectedAfter==uint64_t(-1)));
            }
            r.gpr[0]=((reject==1&&message==0x81)?0:(reject==2&&message==1)?uint64_t(-1):hostDefWindowProcW(handle,message,r.gpr[8],data));
        });
        std::array<uint8_t,72> definition{};
        put(definition.data(),0,uint32_t(8));put(definition.data(),8,callback);put(definition.data(),24,tse::kGtaImageBase);
        put(definition.data(),32,icon);put(definition.data(),40,cursor);put(definition.data(),48,brush);put(definition.data(),64,(uint64_t)name);
        check(invoke(0x512192c,(uint64_t)definition.data())!=0);
        for(unsigned i=0;i<4;++i) {
            requested=i==0?0x10cf0000:0x90000000;reject=i<2?0:i-1;messages.clear();
            put((void*)rsp,0x28,uint64_t(40));put((void*)rsp,0x30,uint64_t(50));
            put((void*)rsp,0x38,uint64_t(640));put((void*)rsp,0x40,uint64_t(360));
            put((void*)rsp,0x48,uint64_t(0));put((void*)rsp,0x50,uint64_t(0));
            put((void*)rsp,0x58,tse::kGtaImageBase);put((void*)rsp,0x60,uint64_t(0));
            const auto guarded=stack;
            hostSetLastError(0xdeadbeef);
            const auto handle=invoke(0x51217fc,0,(uint64_t)name,(uint64_t)title,requested);++creates;
            check(stack==guarded);
            if(reject) {
                check(!handle&&hostGetLastError()==1400);
                const std::vector<uint32_t> expected=reject==1?std::vector<uint32_t>{0x81,0x82}:std::vector<uint32_t>{0x81,0x83,1,0x82};
                check(messages==expected);continue;
            }
            check(handle!=0);check(messages==((i==0)?std::vector<uint32_t>{0x24,0x81,0x83,1,0x18,5,3}:std::vector<uint32_t>{0x81,0x83,1,5,3,0x18}));
            hostSetLastError(0xdeadbeef);std::array<int32_t,8> rect{};rect.fill(int32_t(0xcdcdcdcd));
            check(invoke(0x51218d4,handle,(uint64_t)(rect.data()+2))==1&&hostGetLastError()==0xdeadbeef);
            check(rect==std::array<int32_t,8>{int32_t(0xcdcdcdcd),int32_t(0xcdcdcdcd),40,50,680,410,int32_t(0xcdcdcdcd),int32_t(0xcdcdcdcd)});
            check(invoke(0x51218cc,handle,uint64_t(-16))==(requested|0x4000000));
            check(invoke(0x51218cc,handle,uint64_t(-20))==((requested&0xc00000)?0x100u:0));
            check(invoke(0x51218bc,handle)==18&&hostGetLastError()==0xdeadbeef);
            check(invoke(0x51218c4,handle)==0&&hostGetLastError()==0xdeadbeef);
            check(invoke(0x512181c,handle)==0&&hostGetLastError()==120);
            for(const auto& test:defaults)if(test.style==requested){
                const auto beforeMessages=messages;const auto beforeRect=rect;
                const auto guarded=stack;hostSetLastError(0xdeadbeef);
                check(invoke(0x5121804,handle,test.message,test.wparam,test.lparam)==test.result);++defaultCalls;
                check(hostGetLastError()==test.error&&stack==guarded&&messages==beforeMessages);
                check(invoke(0x51218d4,handle,(uint64_t)(rect.data()+2))==1&&rect==beforeRect);
            }
            // The native visible-normal no-op edge has no construction/focus/
            // size callbacks and preserves the previous thread error and bounds.
            const auto beforeShow=messages;
            for(const auto command:{uint64_t(9),uint64_t(1),uint64_t(9)}){
                hostSetLastError(0xdeadbeef);check(invoke(0x51219a4,handle,command)==1);
                check(hostGetLastError()==0xdeadbeef&&messages==beforeShow);
                const auto beforeRect=rect;check(invoke(0x51218d4,handle,(uint64_t)(rect.data()+2))==1);check(rect==beforeRect);
            }
            positioning=true;bool topmost=false;
            for(const auto after:{uint64_t(-1),uint64_t(-1),uint64_t(-2),uint64_t(-2)}){
                expectedAfter=after;const bool next=after==uint64_t(-1),changed=next!=topmost;
                const auto before=messages.size();
                put((void*)rsp,0x28,uint64_t(0));put((void*)rsp,0x30,uint64_t(0));put((void*)rsp,0x38,uint64_t(3));
                const auto guardedPosition=stack;
                check(invoke(0x512198c,handle,after)==1&&stack==guardedPosition);
                check(messages.size()==before+(changed?2u:1u)&&messages[before]==0x46);
                if(changed)check(messages.back()==0x47);
                check(invoke(0x51218cc,handle,uint64_t(-20))==(((requested&0xc00000)?0x100u:0u)|(next?8u:0u)));
                const auto beforeRect=rect;check(invoke(0x51218d4,handle,(uint64_t)(rect.data()+2))==1);check(rect==beforeRect);
                topmost=next;
            }
            positioning=false;
            const auto beforePaint=messages.size();const auto beforePaints=paints;
            check(invoke(0x51219c4,handle)==1);
            check(messages.size()==beforePaint+1&&messages.back()==0xf&&paints==beforePaints+1);
            const auto afterPaint=messages;check(invoke(0x51219c4,handle)==1&&messages==afterPaint&&paints==beforePaints+1);
            hostSetLastError(0xdeadbeef);const auto beforeFocus=messages;
            check(invoke(0x5121964,handle)==handle&&hostGetLastError()==0xdeadbeef&&messages==beforeFocus);
            bool refused=false;try{tse::boot::setWindowServices(nullptr);}catch(const std::logic_error&){refused=true;}check(refused);
            tse::boot::WindowMessage postedMessage{};
            if(havePostedReference){
                postedMessage=postedReference;postedMessage.window=handle;
                posted.push_back({uint32_t(hostGetCurrentThreadId()),postedMessage});
                put((void*)rsp,0x28,uint32_t(1));
                tse::boot::WindowMessage outputMessage{};const auto beforeDispatches=postedDispatches;
                hostSetLastError(0xdeadbeef);
                check(invoke(0x512191c,(uint64_t)&outputMessage)==1&&hostGetLastError()==0xdeadbeef);
                check(!std::memcmp(&outputMessage,&postedMessage,sizeof postedMessage)&&postedDispatches==beforeDispatches);
                check(invoke(0x51219b4,(uint64_t)&outputMessage)==0&&hostGetLastError()==0xdeadbeef);
                check(invoke(0x5121814,(uint64_t)&outputMessage)==(postedMessage.wparam^postedMessage.lparam));
                check(hostGetLastError()==0xdeadbeef&&postedDispatches==beforeDispatches+1&&messages.back()==0x8017);
                outputMessage.window=0;
                check(invoke(0x5121814,(uint64_t)&outputMessage)==0&&hostGetLastError()==0xdeadbeef&&postedDispatches==beforeDispatches+1);
            }
            for(const auto& test:characters){
                auto message=test.message;message.window=handle;const auto input=message;
                const auto guarded=stack;const auto beforeDispatches=postedDispatches;
                hostSetLastError(0xdeadbeef);
                check(invoke(0x5121814,(uint64_t)&message)==test.result);++characterCalls;
                check(hostGetLastError()==test.error&&postedDispatches==beforeDispatches+1&&stack==guarded);
                check(!std::memcmp(&message,&input,sizeof message));
            }
            const auto mouseImport=[&](uint64_t slot,tse::boot::WindowMessage message,uint64_t result,uint32_t error){
                std::array<uint8_t,80> output;output.fill(0xcd);std::memcpy(output.data()+17,&message,sizeof message);
                const auto expected=output;const auto guarded=stack;
                tse::boot::CallbackRegisters r;
                for(unsigned i=0;i<16;++i){r.gpr[i]=0xa5a5a5a500000000ull+i;r.xmm[i].fill(0xabcd0000+i);}
                r.gpr[1]=(uint64_t)(output.data()+17);r.gpr[4]=rsp;const auto before=r;
                hostSetLastError(0xdeadbeef);tse::boot::runImportCallback(rsp,slot,r);++mouseCalls;
                auto wanted=before;wanted.gpr[0]=result;
                check(r.gpr==wanted.gpr&&r.xmm==wanted.xmm&&stack==guarded);
                check(output==expected&&hostGetLastError()==error);
            };
            for(const auto& test:mouse){
                auto message=test.message;message.window=handle;const auto beforeDispatches=postedDispatches;
                mouseImport(0x51219b4,message,test.translate,test.translateError);
                check(postedDispatches==beforeDispatches);
                mouseImport(0x5121814,message,test.dispatch,test.dispatchError);
                check(postedDispatches==beforeDispatches+1&&messages.back()==message.message);
                message.window=0;mouseImport(0x5121814,message,test.thread,test.threadError);
                check(postedDispatches==beforeDispatches+1);
            }
            check(invoke(0x512180c,handle)==1);check(messages[messages.size()-2]==2&&messages.back()==0x82);
            if(!mouse.empty()){
                auto message=mouse.back().message;message.window=handle;const auto beforeDispatches=postedDispatches;
                mouseImport(0x5121814,message,0,1400);check(postedDispatches==beforeDispatches);
            }
            if(!characters.empty()){
                auto message=characters.back().message;message.window=handle;const auto input=message;
                const auto guarded=stack;const auto beforeDispatches=postedDispatches;
                hostSetLastError(0xdeadbeef);
                check(invoke(0x5121814,(uint64_t)&message)==0&&hostGetLastError()==1400);++characterCalls;
                check(postedDispatches==beforeDispatches&&stack==guarded&&!std::memcmp(&message,&input,sizeof message));
            }
            if(havePostedReference){
                hostSetLastError(0xdeadbeef);const auto beforeDispatches=postedDispatches;
                check(invoke(0x5121814,(uint64_t)&postedMessage)==0&&hostGetLastError()==1400&&postedDispatches==beforeDispatches);
            }
            const auto afterDestroy=rect;check(invoke(0x51218d4,handle,(uint64_t)(rect.data()+2))==0&&hostGetLastError()==1400);check(rect==afterDestroy);
            check(invoke(0x51219a4,handle,9)==0&&hostGetLastError()==1400);
            check(invoke(0x5121964,handle)==0&&hostGetLastError()==1400);
            check(invoke(0x51219c4,handle)==0&&hostGetLastError()==1400);
        }
        geometryMode=true;reject=0;
        auto pointCheck=[&](uint64_t handle,const auto& point){
            alignas(16)std::array<uint8_t,16> storage{};
            put(storage.data(),0,uint32_t(0x11223344));put(storage.data(),4,point.x);put(storage.data(),8,point.y);put(storage.data(),12,uint32_t(0xaabbccdd));
            const auto guarded=stack;hostSetLastError(0xdeadbeef);
            check(invoke(0x51218f4,handle,(uint64_t)(storage.data()+4))==point.result);++pointCalls;
            check(storage==point.bytes&&hostGetLastError()==point.error&&stack==guarded);
        };
        for(const auto& test:geometry.cases){
            requested=test.style;geometryNotifications.clear();
            put((void*)rsp,0x28,int32_t(test.x));put((void*)rsp,0x30,int32_t(test.y));
            put((void*)rsp,0x38,int32_t(test.width));put((void*)rsp,0x40,int32_t(test.height));
            put((void*)rsp,0x48,uint64_t(0));put((void*)rsp,0x50,uint64_t(0));
            put((void*)rsp,0x58,tse::kGtaImageBase);put((void*)rsp,0x60,uint64_t(0));
            const auto guarded=stack;
            const auto handle=invoke(0x51217fc,0,(uint64_t)name,(uint64_t)title,requested);++creates;
            check(handle&&stack==guarded&&geometryNotifications==test.creation);
            std::array<int32_t,4> client{};
            check(hostGetClientRect(handle,(uint64_t)client.data())==1&&client==std::array<int32_t,4>{0,0,test.clientWidth,test.clientHeight});
            for(const auto& monitor:test.monitors){
                hostSetLastError(0xdeadbeef);const auto guarded=stack;
                const auto result=invoke(0x5121914,handle,monitor.flags);++monitorCalls;
                check(bool(result)==monitor.valid&&(result==1)==monitor.primary&&hostGetLastError()==monitor.error&&stack==guarded);
            }
            for(const auto& point:test.points)pointCheck(handle,point);
            // WINDOWPOS dimensions deliberately disagree with the real window.
            // Compare original notification order/full-width LPARAM and error,
            // while guarding the caller's whole input record and entry stack.
            for(const auto& position:test.positions){
                alignas(16)std::array<uint8_t,56> storage{};storage.fill(0xcd);
                auto* input=storage.data()+8;put(input,0,handle);put(input,8,uint64_t(0));
                put(input,16,int32_t(123));put(input,20,int32_t(456));put(input,24,int32_t(789));put(input,28,int32_t(1011));
                put(input,32,position.flags);const auto before=storage;geometryNotifications.clear();
                hostSetLastError(0xdeadbeef);
                check(invoke(0x5121804,handle,0x47,0,(uint64_t)input)==position.result);++geometryCalls;
                check(hostGetLastError()==position.error&&storage==before&&stack==guarded);
                check(geometryNotifications==position.notifications);
            }
            check(invoke(0x512180c,handle)==1);
        }
        if(!geometry.cases.empty())pointCheck(0,geometry.invalid);
        tse::boot::setExternalCallback(callback,{});
        if(havePostedReference)tse::boot::setMessageSource({});
    }catch(...){failure=std::current_exception();}done=true;});
    while(!done)executor.pump(10);
    worker.join();if(failure)std::rethrow_exception(failure);
    tse::boot::setWindowServices(nullptr);executor.close();
    bool clockRejected=false;
    try{tse::boot::host::hostTimeGetTime();}catch(const std::logic_error&){clockRejected=true;}
    ++checks;if(!clockRejected)throw std::runtime_error("unbound clock returned a fabricated uptime");
    std::printf("boot_window_create_test:%u actual creations/%u actual device paints/%u native geometry routes/%u native DPI point routes/%u native monitor routes/%u native default routes/%u native character routes/%u callback/rectangle/style/DPI/rejection/lifetime checks/0\n",creates,paints,geometryCalls,pointCalls,monitorCalls,defaultCalls,characterCalls,checks);
    if(!mouse.empty())std::printf("boot_window_create_test:%u native mouse MSG imports/0; all15 kinds,6 raw64-bit parameter pairs,whole80B guard/CPU/stack/LastError/thread/dead window contracts\n",mouseCalls);
}catch(const std::exception& e){std::fprintf(stderr,"boot_window_create_test:%s\n",e.what());return 1;}
