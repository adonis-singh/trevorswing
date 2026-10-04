// Original create_window plus canonical allocation/free parents, real table semantics.
#include "input_server.h"
#include "native_elf.h"
#include <cstdio>
#include <random>
#include <tuple>

namespace {
using namespace tse::boot;
uint8_t* imageBase;
std::array<uint8_t,0x1400> arena{};
std::vector<InputUserHandleEntry> entries(32);
std::span<uint64_t> objects;
uint64_t pointer(unsigned off){return (uint64_t)arena.data()+off;}
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,(void*)(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy((void*)(p+off),&v,sizeof v);}
uint64_t& current(){return *reinterpret_cast<uint64_t*>(imageBase+0xb8b18);}
uint32_t& error(){return *reinterpret_cast<uint32_t*>(imageBase+0xb8b10);}
struct Event {
    unsigned kind;
    std::array<uint64_t,4> args;
    decltype(arena) memory;
    uint32_t error;
    bool operator==(const Event&)const=default;
};
std::vector<Event> order;
bool desktopMissing,classMissing,objectMissing,sharedMissing,memoryMissing,queueMissing,attachMissing;
unsigned classKind;
int32_t extraBytes;
std::array<uint8_t,16> classDescriptor;
std::array<uint64_t,2> locator;
void event(unsigned kind,std::array<uint64_t,4> args={}){order.push_back({kind,args,arena,error()});}
uint64_t desktop(uint64_t thread,uint32_t access){event(0,{thread,access});return desktopMissing?0:pointer(0x500);}
uint64_t grabClass(uint64_t process,uint32_t atom,uint64_t instance,int32_t* bytes,void* descriptor){
    event(1,{process,atom,instance});if(classMissing)return 0;
    *bytes=extraBytes;std::memcpy(descriptor,classDescriptor.data(),16);return pointer(0xc00);
}
uint64_t allocateObject(uint64_t ops){
    if(ops!=(uint64_t)imageBase+0xb6ba0)throw std::runtime_error("native window object kind");
    event(2);if(objectMissing)return 0;std::memset((void*)pointer(0xe00),0x55,0x170);return pointer(0xe00);
}
uint64_t grabObject(uint64_t object){event(3,{object});write(object,0,read<uint64_t>(object)+1);return object;}
void releaseObject(uint64_t object){event(4,{object});write(object,0,read<uint64_t>(object)-1);}
void releaseClass(uint64_t type){event(5,{type});write(type,0,read<uint64_t>(type)-1);}
uint64_t allocateShared(uint32_t bytes){
    if(bytes!=24)throw std::runtime_error("native window shared allocation size");
    event(6,{bytes});return sharedMissing?0:pointer(0xfc0);
}
uint64_t allocateMemory(int64_t bytes){event(7,{uint64_t(bytes)});return memoryMissing?0:pointer(0x1200);}
uint32_t desktopClass(uint64_t type){event(8,{type});return classKind==1;}
uint32_t messageClass(uint64_t type){event(9,{type});return classKind==2;}
uint32_t initializeQueue(uint64_t thread){event(10,{thread});if(queueMissing)return 0;write(thread,0xc0,pointer(0xa00));return 1;}
uint32_t attach(uint64_t thread,uint64_t parent){event(11,{thread,parent});return attachMissing?0:1;}
void defaultDesktop(uint64_t process,uint64_t desktop,uint32_t handle){event(12,{process,desktop,handle});write(process,0xa0,desktop);}
std::array<uint64_t,2> sharedLocator(uint64_t shared){event(13,{shared});return locator;}
void bindLeaf(NativeElf& image,const char* name,uint64_t target){
    const uint8_t jump[6]={0xff,0x25,0,0,0,0};auto* address=image.memory+image.symbol(name);
    std::memcpy(address,jump,6);std::memcpy(address+6,&target,8);
}
InputUserHandleState bank(){return {
    *reinterpret_cast<int32_t*>(imageBase+0xb8b80),*reinterpret_cast<uint64_t*>(imageBase+0xb7ce0),
    entries,objects,current(),error()};}
struct Globals {
    int32_t count;
    uint32_t error;
    uint64_t freeList,current;
    bool operator==(const Globals&)const=default;
};
Globals globals(){auto state=bank();return {state.count,state.error,state.freeList,state.currentThread};}
void globals(Globals value){auto state=bank();state.count=value.count;state.error=value.error;state.freeList=value.freeList;current()=value.current;}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);imageBase=image.memory;
    if(image.symbol("create_window")!=0x7f9b0||image.symbol("window_ops")!=0xb6ba0||
       read<uint64_t>((uint64_t)imageBase,0xb6ba0)!=0x170||image.symbol("empty_rect")!=0x96f20||
       read<std::array<uint32_t,4>>((uint64_t)imageBase,0x96f20)!=std::array<uint32_t,4>{})
        throw std::runtime_error("installed server window source changed");
    const std::array<std::pair<uint64_t,size_t>,6> sources{{
        {0x7f9b0,0x4fa},{0x18fbf,0x7c},{0x7eb30,0xf3},{0x7ec30,0x66},{0x7eca0,0x44},{0x7ed80,0x9a}}};
    std::array<std::vector<uint8_t>,6> bodies;
    for(unsigned i=0;i<sources.size();++i)bodies[i]={image.memory+sources[i].first,image.memory+sources[i].first+sources[i].second};
    const std::pair<const char*,uint64_t> leaves[]={
        {"get_thread_desktop",(uint64_t)&desktop},{"grab_class",(uint64_t)&grabClass},
        {"alloc_object",(uint64_t)&allocateObject},{"grab_object",(uint64_t)&grabObject},
        {"release_object",(uint64_t)&releaseObject},{"release_class",(uint64_t)&releaseClass},
        {"alloc_shared_object",(uint64_t)&allocateShared},{"mem_alloc",(uint64_t)&allocateMemory},
        {"is_desktop_class",(uint64_t)&desktopClass},{"is_message_class",(uint64_t)&messageClass},
        {"init_thread_queue",(uint64_t)&initializeQueue},{"attach_thread_input",(uint64_t)&attach},
        {"set_process_default_desktop",(uint64_t)&defaultDesktop},{"get_shared_object_locator",(uint64_t)&sharedLocator}};
    for(const auto& [name,target]:leaves)bindLeaf(image,name,target);
    image.bind("memset",&std::memset);
    using Native=uint64_t(*)(uint64_t,uint64_t,uint32_t,uint64_t,uint64_t);
    auto native=reinterpret_cast<Native>(image.memory+0x7f9b0);
    objects=std::span<uint64_t>(reinterpret_cast<uint64_t*>(image.memory+0xb8ba0),32);
    write((uint64_t)imageBase,0xb83b0,(uint64_t)entries.data());
    InputWindowServices services{desktop,
        [](auto process,auto atom,auto instance,int32_t& bytes,std::array<uint8_t,16>& descriptor){return grabClass(process,atom,instance,&bytes,descriptor.data());},
        []{return allocateObject((uint64_t)imageBase+0xb6ba0);},grabObject,releaseObject,releaseClass,
        allocateShared,allocateMemory,desktopClass,messageClass,initializeQueue,attach,defaultDesktop};
    InputUserHandleServices handleServices{sharedLocator};
    std::mt19937_64 rng(0x7f9b07eb30);
    uint64_t checks=0,bad=0,created=0,failed=0,queues=0,attachments=0,defaults=0;
    auto check=[&](bool condition){++checks;if(!condition)++bad;};
    constexpr unsigned trials=10000;
    for(unsigned trial=0;trial<trials;++trial){
        for(auto& b:arena)b=uint8_t(rng());for(auto& row:entries)for(auto& b:row)b=uint8_t(rng());
        std::fill(objects.begin(),objects.end(),0);globals({0,uint32_t(rng()),~uint64_t(0),pointer(0)});
        write(pointer(0),0x88,pointer(0x300));write(pointer(0),0x90,uint32_t(rng()));write(pointer(0x300),0x98,uint32_t(rng()));
        write(pointer(0),0xc0,trial%3?pointer(0xa00):uint64_t(0));write(pointer(0),0x240,uint32_t(rng()));
        write(pointer(0),0x250,trial%17?uint32_t(rng()):UINT32_MAX);
        write(pointer(0x700),0x68,std::array<uint64_t,2>{pointer(0x768),pointer(0x768)});
        write(pointer(0x700),0x98,trial%11?pointer(0x500):pointer(0x600));
        write(pointer(0x700),0x90,trial%4?pointer(0):pointer(0x900));
        write(pointer(0x700),0x48,trial%7?pointer(0x600):uint64_t(0));
        write(pointer(0xfc0)-16,0,uint64_t(rng()&~uint64_t(1)));
        desktopMissing=trial%31==0;classMissing=trial%29==0;objectMissing=trial%23==0;
        sharedMissing=trial%19==0;memoryMissing=trial%17==0;queueMissing=trial%13==0;attachMissing=trial%11==0;
        classKind=trial%3;extraBytes=trial%5?int32_t(rng()%64):0;
        for(auto& b:classDescriptor)b=uint8_t(rng());locator={rng(),rng()};
        // Existing/null desktop parents exercise ordinary/class-created roots.
        // Never supply an inconsistent message class with no desktop window.
        const auto existingParent=trial%5||classKind==2?pointer(0x700):uint64_t(0);
        write(pointer(0x500),0x78,existingParent);write(pointer(0x500),0x80,trial%5&&classKind==2?pointer(0x700):uint64_t(0));
        const uint64_t parent=trial%4?pointer(0x700):0,owner=trial%7?pointer(0x700):0;
        const uint32_t atom=uint32_t(rng());const uint64_t instance=rng(),client=rng();
        const auto beforeArena=arena;const auto beforeGlobals=globals();
        const auto beforeEntries=entries;const auto beforeObjects=std::vector<uint64_t>(objects.begin(),objects.end());
        order.clear();const auto expected=native(parent,owner,atom,instance,client);
        const auto expectedArena=arena;const auto expectedGlobals=globals();const auto expectedEntries=entries;
        const auto expectedObjects=std::vector<uint64_t>(objects.begin(),objects.end());const auto expectedOrder=order;
        created+=expected!=0;failed+=expected==0;
        for(const auto& e:order){queues+=e.kind==10;attachments+=e.kind==11;defaults+=e.kind==12;}
        arena=beforeArena;globals(beforeGlobals);entries=beforeEntries;std::copy(beforeObjects.begin(),beforeObjects.end(),objects.begin());
        write((uint64_t)imageBase,0xb83b0,(uint64_t)entries.data());order.clear();
        auto handles=bank();const auto actual=createInputWindow(parent,owner,atom,instance,client,current(),handles,handleServices,services);
        check(actual==expected);check(arena==expectedArena);check(globals()==expectedGlobals);check(entries==expectedEntries);
        check(std::equal(objects.begin(),objects.end(),expectedObjects.begin()));check(order==expectedOrder);
        if(bad){std::fprintf(stderr,"input_window difference trial%u class%u return%llx/%llx arena%d globals%d bank%d objects%d order%d\n",
            trial,classKind,(unsigned long long)expected,(unsigned long long)actual,arena==expectedArena,globals()==expectedGlobals,
            entries==expectedEntries,std::equal(objects.begin(),objects.end(),expectedObjects.begin()),order==expectedOrder);return 1;}
    }
    for(unsigned i=0;i<sources.size();++i)check(!std::memcmp(bodies[i].data(),image.memory+sources[i].first,sources[i].second));
    std::printf("input_window: %u original creation/handle parents/%llu live records/%llu failed/%llu queues/%llu attachments/%llu default desktops;%llu whole-window+arena+shared+bank+globals+order checks/%llu differences; record/class/ref providers controlled\n",
        trials,(unsigned long long)created,(unsigned long long)failed,(unsigned long long)queues,(unsigned long long)attachments,
        (unsigned long long)defaults,(unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}catch(const std::exception& e){std::fprintf(stderr,"input_window:%s\n",e.what());return 2;}
