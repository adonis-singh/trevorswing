// Original settings bootstrap decoder, profile matcher, lexer, units and filters.
// Imported character/string operations use the installed Wine UCRT; its locale provider is controlled.
#include "msm2/settings.h"
#include "msm2/installed_image.h"
#include "msm2/settings_source.h"
#include "tse/simd.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <bit>
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <stdexcept>
#include <vector>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

using namespace msm2::settings;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) { T v; std::memcpy(&v,p,sizeof v); return v; }
template<class T> void Write(void* p,T v) { std::memcpy(p,&v,sizeof v); }
uint64_t state=0x5363656e65496e70;
uint64_t Random() { state^=state<<13; state^=state>>7; state^=state<<17; return state; }
void Dirty(void* p,size_t n) { auto* b=static_cast<uint8_t*>(p); while(n--) *b++=uint8_t(Random()); }
Reader reader,savedReader,expectedReader;
Token token,savedToken,expectedToken;
std::array<uint8_t,0x30> localeInfo{};
void* MSABI NativeLocale() { return localeInfo.data(); }
sigjmp_buf failureJump;
bool fatal;
volatile sig_atomic_t divisionFault;
std::string fatalText;
using NativeJumpFn=void(MSABI*)(void*,int32_t);
using NativeParseFn=void(MSABI*)(Reader*);
unsigned parserRunMode,parserUnwinds;
void* parserJumpBuffer;
NativeJumpFn parserNativeJump,parserNativeRestore;
NativeParseFn parserNativeBody;
struct Notice {
    std::string format;uint32_t length;const char* name;uint32_t type;
    bool operator==(const Notice&) const = default;
};
std::vector<Notice> notices;
void* structResult;
unsigned selectorMutation;
struct Env final : SelectorEnv {
    [[noreturn]] void Fatal(Reader&,const char* message) override {
        fatal=true;fatalText=message;
        if(parserRunMode) {
            tse::simd::setcsr(0x1f80^0x8040);
            if(parserRunMode==1) {parserNativeJump(parserJumpBuffer,1);std::abort();}
            throw ParseFailure{};
        }
        siglongjmp(failureJump,1);
    }
    [[noreturn]] void DivisionFault(Reader&) override { divisionFault=1; siglongjmp(failureJump,1); }
    [[noreturn]] void FatalName(Reader& r,const char* format,uint32_t length,const char* name) override {
        notices.push_back({format,length,name,0});Fatal(r,format);
    }
    void Warning(Reader& r,const char* format,uint32_t length,const char* name) override {
        notices.push_back({format,length,name,0});
        const int32_t depth=Read<int32_t>(r.b+0x144);
        if(selectorMutation==1)Write<int32_t>(r.b+0x144,-5);
        if(selectorMutation==2 && depth>=-1 && depth<64)Write<uint32_t>(r.b+int64_t(depth)*32+0x150,17);
    }
    void* StructType(uint32_t hash) override {
        notices.push_back({"struct",0,nullptr,hash});
        if(selectorMutation)reader.b[0xd89]^=0x5a;
        return structResult;
    }
} errors;
[[noreturn]] void MSABI NativeParserUnwind(void* frame,void* target,void*,int64_t result) {
    if(frame!=Read<void*>(parserJumpBuffer) || target!=Read<void*>(static_cast<uint8_t*>(parserJumpBuffer)+0x50) || result!=1)std::abort();
    ++parserUnwinds;parserNativeRestore(parserJumpBuffer,int32_t(result));std::abort();
}
void MSABI NativeRunBody(Reader* r) {parserNativeBody(r);}
void PortRunBody(Reader& r,void* context) {ParseAll(r,*static_cast<StatementEnv*>(context));}
void NativeDivisionFault(int) { divisionFault=1; siglongjmp(failureJump,1); }
[[noreturn]] void MSABI NativeFatal(Reader* r,const char* text,uint32_t length,const char* name) {
    if(std::strstr(text,"%.*s"))errors.FatalName(*r,text,length,name);
    errors.Fatal(*r,text);
}
void MSABI NativeWarning(Reader* r,const char* format,uint32_t length,const char* name) { errors.Warning(*r,format,length,name); }
void* MSABI NativeStruct(void*,uint32_t hash) { return errors.StructType(hash); }

struct MapCall {
    unsigned kind;void* heap;uint64_t bytes;const char* name;uint32_t alignment;void* allocation;
    bool operator==(const MapCall&) const = default;
};
std::vector<MapCall> mapCalls;
HashMap* growingMap;
std::array<uint8_t,8192> growthStorage;
unsigned mapMutation;
bool allocationFails;
struct MapServices final : MapEnv {
    [[noreturn]] void Fatal(Reader& r,const char* text) override { errors.Fatal(r,text); }
    [[noreturn]] void DivisionFault(Reader& r) override { errors.DivisionFault(r); }
    void* Allocate(void* heap,uint64_t bytes,const char* name,uint32_t alignment) override {
        mapCalls.push_back({0,heap,bytes,name,alignment,nullptr});
        if(mapMutation==1)Write<void*>(growingMap->b+0x28,nullptr);
        if(mapMutation==2)Write<uint32_t>(growingMap->b+0x1c,16);
        if(mapMutation==3)Write<uint32_t>(growingMap->b+0x10,29);
        if(bytes>growthStorage.size()) {std::printf("FAIL controlled map allocation extent\n");std::exit(1);}
        return allocationFails?nullptr:growthStorage.data();
    }
    void Free(void* heap,void* allocation) override {
        mapCalls.push_back({1,heap,0,nullptr,0,allocation});
        if(mapMutation==4)Write<int32_t>(growingMap->b+0x10,-1);
    }
} mapServices;
void* MSABI NativeMapAllocate(void* heap,uint64_t bytes,const char* name,uint32_t alignment) {
    return mapServices.Allocate(heap,bytes,name,alignment);
}
void MSABI NativeMapFree(void* heap,void* allocation) { mapServices.Free(heap,allocation); }

struct SystemCall {
    unsigned kind;void* first;void* second;uint64_t count;uint64_t stride;std::string name;
    uint32_t flags;uint64_t alignment;void* parent;uint32_t options;uint8_t initialized;
    bool operator==(const SystemCall&) const = default;
};
std::vector<SystemCall> systemCalls;
SystemState* initializingSystem;
std::array<ContainerEntry,32> systemTable,alternateSystemTable;
unsigned systemMutation,systemCallbacks;
bool originalSystemSorting;
using RawSort=void(MSABI*)(void*,int64_t,uint64_t,const void*,uint64_t);
using SceneDefaults=void(MSABI*)(void*,SceneSettings*);
RawSort originalSort;
SceneDefaults originalSceneDefaults;
void* sortContext;void* containerCompare;void* profileCompare;void* sceneResetCallback;
void SystemMutation() {
    if(systemCallbacks++)return;
    if(systemMutation==4)initializingSystem->table=alternateSystemTable.data();
    if(systemMutation==5)initializingSystem->containerCount=-3;
}
void SystemBody(void* object,bool initialize) {
    auto* b=static_cast<uint8_t*>(object);
    b[0]^=initialize?0x39:0x17;
    Write<uint32_t>(b+8,Read<uint32_t>(b+8)+(initialize?13:7));
    SystemMutation();
}
void MSABI NativeSystemInitialize(void* object,void* heap);
void MSABI NativeSystemReset(void* object);
void MSABI NativeSystemSceneReset(void* object);
struct SystemServices final : SystemEnv {
    void HeapInitialize(void* heap,void* memory,uint64_t bytes,const char* name,uint32_t flags,
                        uint64_t alignment,void* parent,uint32_t options) override {
        systemCalls.push_back({0,heap,memory,bytes,0,name,flags,alignment,parent,options,initializingSystem->initialized});
        std::memset(heap,0x5a,32);std::memset(memory,0xa5,128);
        if(systemMutation==1)++initializingSystem->containerCount;
    }
    void* Allocate(void* heap,uint64_t bytes,const char* name,uint32_t alignment) override {
        systemCalls.push_back({1,heap,nullptr,bytes,0,name,0,alignment,nullptr,0,initializingSystem->initialized});
        if(systemMutation==2 && initializingSystem->containerCount>0)--initializingSystem->containerCount;
        return initializingSystem->containerCount>0?systemTable.data():reinterpret_cast<void*>(1);
    }
    void Sort(void* data,int64_t count,uint64_t stride,SortKey key) override {
        systemCalls.push_back({key==SortKey::Container?2u:3u,data,nullptr,uint64_t(count),stride,"",0,0,nullptr,0,initializingSystem->initialized});
        //Original3080580's two context records, invoking unchanged307f6a0 and native comparator.
        if(!originalSystemSorting) SortHashes(data,count,key);
        else if(count>0) {
            const void* compare[2]={key==SortKey::Container?containerCompare:profileCompare,nullptr};
            const void* wrapper[2]={sortContext,compare};
            originalSort(data,count,stride,wrapper,0);
        }
        if(key==SortKey::Container && systemMutation==3)--initializingSystem->profileCount;
    }
    void Initialize(void* callback,void* object,void* heap) override {
        systemCalls.push_back({4,callback,object,0,0,"",0,0,heap,0,initializingSystem->initialized});
        SystemBody(object,true);
    }
    void Reset(void* callback,void* object) override {
        systemCalls.push_back({5,callback,object,0,0,"",0,0,nullptr,0,initializingSystem->initialized});
        if(callback==sceneResetCallback) {ResetSceneSettings(*static_cast<SceneSettings*>(object));SystemMutation();}
        else SystemBody(object,false);
    }
} systemServices;
void MSABI NativeSystemHeap(void* heap,void* memory,uint64_t bytes,const char* name,uint32_t flags,
                            uint64_t alignment,void* parent,uint32_t options) {
    systemServices.HeapInitialize(heap,memory,bytes,name,flags,alignment,parent,options);
}
void* MSABI NativeSystemAllocate(void* heap,uint64_t bytes,const char* name,uint32_t alignment) {
    return systemServices.Allocate(heap,bytes,name,alignment);
}
void MSABI NativeSystemSort(void* data,int64_t count,uint64_t stride,const void* compare) {
    systemServices.Sort(data,count,stride,Read<void*>(compare)==containerCompare?SortKey::Container:SortKey::Profile);
}
void MSABI NativeSystemInitialize(void* object,void* heap) {
    systemServices.Initialize(reinterpret_cast<void*>(&NativeSystemInitialize),object,heap);
}
void MSABI NativeSystemReset(void* object) {systemServices.Reset(reinterpret_cast<void*>(&NativeSystemReset),object);}
void MSABI NativeSystemSceneReset(void* object) {
    systemCalls.push_back({5,sceneResetCallback,object,0,0,"",0,0,nullptr,0,initializingSystem->initialized});
    originalSceneDefaults(nullptr,static_cast<SceneSettings*>(object));SystemMutation();
}

using Lex=bool(MSABI*)(Reader*,void*);
using StringLex=bool(MSABI*)(Reader*,void*,uint32_t);
using Unit=bool(MSABI*)(Reader*,void*);
using Filter=bool(MSABI*)(Reader*);
using Active=bool(MSABI*)(const char*,uint32_t);
Lex nativeLex,nativeNumber;
StringLex nativeString;
Unit nativeUnit;
Filter nativeFilter;
Active nativeActive;
//3151dc0 is original throughout. Selector/assignment/alias-heap services are explicit
//controlled boundaries; lexer,filters,alias hash/copy,map lookup/insertion stay original.
struct StatementCall {
    unsigned kind;uint32_t token,depth,hash;uint8_t skip;void* heap;uint64_t bytes;
    std::string path;
    bool operator==(const StatementCall&) const = default;
};
std::vector<StatementCall> statementCalls;
alignas(8) std::array<uint8_t,8192> aliasHeap;
size_t aliasUsed;
unsigned statementMutation,aliasAllocations;
int32_t* statementProfileCount;
uint32_t* statementProfiles;
void LogStatement(Reader& r,unsigned kind,void* heap=nullptr,uint64_t bytes=0) {
    statementCalls.push_back({kind,Read<uint32_t>(r.b+0x118),Read<uint32_t>(r.b+0x144),
        Read<uint32_t>(r.b+0xd48),r.b[0x140],heap,bytes,reinterpret_cast<const char*>(r.b+0x948)});
}
struct StatementServices final : StatementEnv {
    [[noreturn]] void Fatal(Reader& r,const char* text) override {errors.Fatal(r,text);}
    [[noreturn]] void DivisionFault(Reader& r) override {errors.DivisionFault(r);}
    void* Allocate(void* heap,uint64_t bytes,const char* name,uint32_t alignment) override {
        return mapServices.Allocate(heap,bytes,name,alignment);
    }
    void Free(void* heap,void* allocation) override {mapServices.Free(heap,allocation);}
    bool IsProfileActive(const char* name,uint32_t length) override {
        return ProfileActive(name,length,{statementProfiles,size_t(*statementProfileCount)});
    }
    int32_t SelectExpression(Reader& r) override {
        LogStatement(r,0);
        auto* token=r.b+0x118;
        if(Read<uint32_t>(token)!=0) Fatal(r,"controlled selector token");
        int32_t selected=0;
        do {
            const uint32_t depth=Read<uint32_t>(r.b+0x144);
            auto* path=reinterpret_cast<char*>(r.b+0x948);
            const size_t prior=std::strlen(path);
            Write<int32_t>(r.b+uint64_t(depth)*32+0x150,int32_t(prior));
            const auto* name=Read<const char*>(token+0x10);
            const uint32_t length=Read<uint32_t>(token+0x18);
            if(prior)path[prior]='.';
            std::memcpy(path+prior+(prior!=0),name,length);
            path[prior+(prior!=0)+length]=0;
            Write(r.b+0x144,depth+1);++selected;
            nativeLex(&r,token);
            if(Read<uint32_t>(token)!=1)break;
            nativeLex(&r,token);
            if(Read<uint32_t>(token)!=0)Fatal(r,"controlled dotted selector token");
        } while(true);
        if(statementMutation==6)r.b[0x140]=0;
        return selected;
    }
    void Assignment(Reader& r) override {
        LogStatement(r,1);
        auto* token=r.b+0x118;
        while(true) {
            const uint32_t kind=Read<uint32_t>(token);
            if(kind==0 || kind==4 || kind==14 || kind==22 || kind==24)break;
            nativeLex(&r,token);
        }
        if(statementMutation==7)Write<uint32_t>(r.b+0x144,Read<uint32_t>(r.b+0x144)+1);
        if(statementMutation==8)Write<uint32_t>(r.b+0xd48,0);
    }
    void* AllocateAlias(void* heap,uint64_t bytes,uint32_t alignment,uint32_t options) override {
        if(alignment || options || bytes>aliasHeap.size()-aliasUsed) {
            std::puts("FAIL controlled alias allocation contract");std::exit(1);
        }
        LogStatement(reader,2,heap,bytes);
        void* out=aliasHeap.data()+aliasUsed;aliasUsed=(aliasUsed+size_t(bytes)+7)&~size_t(7);
        ++aliasAllocations;
        if(aliasAllocations==1) {
            if(statementMutation==1)std::strcpy(reinterpret_cast<char*>(reader.b+0x948),"record.allocation.path");
            if(statementMutation==3)Write<void*>(reader.b+0xd58,nullptr);
        }
        if(aliasAllocations==2) {
            if(statementMutation==2)std::strcpy(reinterpret_cast<char*>(reader.b+0x948),"string.allocation.longer.path");
            if(statementMutation==4)Write(reader.b+0xd50,reader.b+0x109);
            if(statementMutation==5)Write<uint32_t>(reader.b+0xd48,0x11223344);
        }
        return out;
    }
} statementServices;
int32_t MSABI NativeStatementSelect(Reader* r) {return statementServices.SelectExpression(*r);}
void MSABI NativeStatementAssignment(Reader* r) {statementServices.Assignment(*r);}
void* MSABI NativeAliasAllocate(void* heap,uint64_t bytes,uint32_t alignment,uint32_t options) {
    return statementServices.AllocateAlias(heap,bytes,alignment,options);
}
struct ExpressionCall {
    unsigned kind;uint32_t expected;Token index;
    bool operator==(const ExpressionCall& other) const {
        return kind==other.kind && expected==other.expected && !std::memcmp(&index,&other.index,sizeof index);
    }
};
std::vector<ExpressionCall> expressionCalls;
void* expressionType;void* expressionObject;
unsigned expressionMutation;
struct ExpressionServices final : ExpressionEnv {
    [[noreturn]] void Fatal(Reader& r,const char* text) override {errors.Fatal(r,text);}
    [[noreturn]] void DivisionFault(Reader& r) override {errors.DivisionFault(r);}
    [[noreturn]] void FatalName(Reader& r,const char* text,uint32_t n,const char* name) override {errors.FatalName(r,text,n,name);}
    void Warning(Reader& r,const char* text,uint32_t n,const char* name) override {errors.Warning(r,text,n,name);}
    void* StructType(uint32_t hash) override {return errors.StructType(hash);}
    [[noreturn]] void ExpectedToken(Reader& r,uint32_t kind) override {
        expressionCalls.push_back({0,kind,{}});Fatal(r,"controlled expected token");
    }
    void Index(Reader& r,const Token& index) override {
        expressionCalls.push_back({1,0,index});
        const int32_t depth=Read<int32_t>(r.b+0x144);
        if(depth==64)Fatal(r,"controlled index depth");
        auto* parent=r.b+int64_t(depth)*32+0x128;
        auto* child=parent+32;std::memcpy(child,parent,32);
        child[0]=13;child[1]=0;Write(child+0x10,expressionObject);Write(child+0x18,expressionType);
        Write<uint32_t>(r.b+0x144,uint32_t(depth)+1);
        auto* token=r.b+0x118;
        while(Read<uint32_t>(token)!=16 && Read<uint32_t>(token)!=24)nativeLex(&r,token);
        if(expressionMutation==1)std::strcpy(reinterpret_cast<char*>(r.b+0x948),"index.callback.path");
        if(expressionMutation==2)Write<int32_t>(r.b+0x144,depth);
    }
    void* Insert(HashMap& map,uint32_t hash,Reader& r) override {return InsertMap(map,hash,r,mapServices);}
} expressionServices;
void MSABI NativeExpressionIndex(Reader* r,const Token* index) {expressionServices.Index(*r,*index);}
[[noreturn]] void MSABI NativeExpectedToken(Reader* r,uint32_t kind) {expressionServices.ExpectedToken(*r,kind);}
struct IndexCall {
    unsigned kind;void* first;void* second;void* third;uint32_t count;uint32_t hash;bool raw;
    bool operator==(const IndexCall&) const = default;
};
std::vector<IndexCall> indexCalls;
unsigned indexMutation,indexContexts;
uint8_t* indexChild;
uint8_t* indexMetadata;
uint8_t* indexAlternateMetadata;
uint32_t* indexOffsets;
uint8_t* indexAlternateData;
void MSABI NativeIndexInitialize(void*,void*);
void MSABI NativeIndexAlternateInitialize(void*,void*);
struct IndexServices final : IndexEnv {
    [[noreturn]] void Fatal(Reader& r,const char* text) override {errors.Fatal(r,text);}
    [[noreturn]] void DivisionFault(Reader& r) override {errors.DivisionFault(r);}
    [[noreturn]] void FatalName(Reader& r,const char* text,uint32_t n,const char* name) override {errors.FatalName(r,text,n,name);}
    void Warning(Reader& r,const char* text,uint32_t n,const char* name) override {errors.Warning(r,text,n,name);}
    void* StructType(uint32_t hash) override {return errors.StructType(hash);}
    [[noreturn]] void ExpectedToken(Reader& r,uint32_t kind) override {expressionServices.ExpectedToken(r,kind);}
    void* StructContext(void* object,void* metadata) override {
        indexCalls.push_back({0,object,metadata,nullptr,0,0,false});++indexContexts;
        if(indexMutation==1 && indexContexts==1)indexOffsets[0]=16;
        if(indexMutation==5 && indexContexts==2)indexOffsets[0]=32;
        return indexContexts==1?indexMetadata:indexAlternateMetadata;
    }
    uint32_t Append(void* array,uint32_t* count,uint32_t* capacity,uint32_t stride,void* metadata,void* context) override {
        indexCalls.push_back({1,array,metadata,context,stride,0,false});
        const uint32_t index=*count;*count=index+1;*capacity+=7;
        if(indexMutation==2) {
            Write<uint32_t>(indexMetadata+0x14,80);Write(array,indexAlternateData);
        }
        if(indexMutation==8)Write(indexChild-32+0x18,indexAlternateMetadata);
        return indexMutation==6?UINT32_MAX:index;
    }
    void Construct(void* callback,void* object) override {
        indexCalls.push_back({2,callback,object,nullptr,0,0,false});
        std::memset(object,0x39,48);
        if(indexMutation==3)Write(indexChild+0x10,indexAlternateData+64);
        if(indexMutation==7)Write(indexMetadata+0x100,reinterpret_cast<void*>(&NativeIndexAlternateInitialize));
        if(indexMutation==9)Write<int32_t>(reader.b+0x144,-4);
    }
    void Initialize(void* callback,void* object,void* context) override {
        indexCalls.push_back({3,callback,object,context,0,0,false});
        static_cast<uint8_t*>(object)[3]^=callback==reinterpret_cast<void*>(&NativeIndexAlternateInitialize)?0x71:0x17;
        if(indexMutation==4)Write(indexChild+0x10,indexAlternateData+128);
    }
    void String(void* field,const char* text,uint32_t length,uint32_t hash,void* context,bool raw) override {
        indexCalls.push_back({4,field,const_cast<char*>(text),context,length,hash,raw});
        Write<uint32_t>(field,length);static_cast<uint8_t*>(field)[7]=raw;
        Write<uint32_t>(static_cast<uint8_t*>(field)+12,hash);
    }
} indexServices;
void* MSABI NativeIndexContext(void* object,void* metadata) {return indexServices.StructContext(object,metadata);}
uint32_t MSABI NativeIndexAppend(void* array,uint32_t* count,uint32_t* capacity,uint32_t stride,void* metadata,void* context) {
    return indexServices.Append(array,count,capacity,stride,metadata,context);
}
void MSABI NativeIndexConstruct(void* object) {indexServices.Construct(reinterpret_cast<void*>(&NativeIndexConstruct),object);}
void MSABI NativeIndexInitialize(void* object,void* context) {indexServices.Initialize(reinterpret_cast<void*>(&NativeIndexInitialize),object,context);}
void MSABI NativeIndexAlternateInitialize(void* object,void* context) {indexServices.Initialize(reinterpret_cast<void*>(&NativeIndexAlternateInitialize),object,context);}
void* indexRawCopy;
void MSABI NativeIndexString(void* field,const char* text,uint32_t length,uint32_t hash,void* context,void* copy) {
    indexServices.String(field,text,length,hash,context,copy==indexRawCopy);
}
ContextState* queryingContext;
uint32_t contextThread;
unsigned contextMutation,contextThreadCalls;
const uint64_t* contextAlternateIds;
const uint8_t* contextAlternateEntries;
uint8_t* contextObject;
struct ContextServices final : ContextEnv {
    uint32_t ThreadId() override {
        ++contextThreadCalls;
        if(contextMutation==1 && queryingContext->count>0)--const_cast<int32_t&>(queryingContext->count);
        if(contextMutation==2)const_cast<const uint64_t*&>(queryingContext->threadIds)=contextAlternateIds;
        if(contextMutation==3)const_cast<const uint8_t*&>(queryingContext->entries)=contextAlternateEntries;
        if(contextMutation==4)const_cast<void*&>(queryingContext->fallback)=contextObject+7;
        if(contextMutation==5)Write(contextObject,contextObject+24);
        if(contextMutation==6) {
            const_cast<int32_t&>(queryingContext->count)=0;
            const_cast<const uint64_t*&>(queryingContext->threadIds)=reinterpret_cast<const uint64_t*>(1);
        }
        return contextThread;
    }
} contextServices;
uint32_t MSABI NativeContextThreadId() {return contextServices.ThreadId();}

struct ContextLifeCall {
    unsigned kind;void* pointer;uint64_t first,second;uint32_t flags;std::string name;
    std::array<uint8_t,0x48> globals;
    bool operator==(const ContextLifeCall&) const = default;
};
std::vector<ContextLifeCall> contextLifeCalls;
ContextLifecycleState* contextLife;
uint8_t* contextLifeGlobals;
alignas(64) std::array<uint8_t,16*0xf8+16*8+64> contextLifeMemory;
alignas(64) std::array<uint8_t,512> contextLifeThread;
unsigned contextLifeMutation,contextLifeBegins;
bool contextLifeAlreadyInitialized;
void ContextLifeLog(unsigned kind,void* pointer=nullptr,uint64_t first=0,uint64_t second=0,
                    uint32_t flags=0,const char* name="") {
    ContextLifeCall call{kind,pointer,first,second,flags,name,{}};
    std::memcpy(call.globals.data(),contextLifeGlobals,call.globals.size());contextLifeCalls.push_back(call);
}
struct ContextLifeServices final : ContextLifecycleEnv {
    [[noreturn]] void DivisionFault() override {divisionFault=1;siglongjmp(failureJump,1);}
    void* AllocatePages(uint64_t pageBytes,uint64_t pages,uint32_t flags,const char* name) override {
        ContextLifeLog(0,nullptr,pageBytes,pages,flags,name);
        if(contextLifeMutation==1)const_cast<uint32_t&>(contextLife->capacity)^=7;
        if(contextLifeMutation==2)const_cast<uint64_t&>(contextLife->pageBytes)=8192;
        if(contextLifeMutation==3)contextLife->fallback=&contextLife->defaultHeap;
        if(contextLifeMutation==4)contextLife->owned^=1;
        if(contextLifeMutation==5)const_cast<uint8_t&>(contextLife->createFallback)^=1;
        return contextLifeMemory.data()+32;
    }
    void FreePages(void* allocation,uint64_t pageBytes,const char* name) override {
        ContextLifeLog(1,allocation,pageBytes,0,0,name);
        contextLife->count^=3;contextLife->threadIds=reinterpret_cast<uint64_t*>(contextLifeMemory.data()+40);
    }
    int32_t ThreadEpoch() override {return Read<int32_t>(contextLifeThread.data()+0x160);}
    void BeginStatic(int32_t& guard) override {
        ContextLifeLog(2,&guard,0,0,0);++contextLifeBegins;
        guard=contextLifeAlreadyInitialized?13:-1;
    }
    void EndStatic(int32_t& guard) override {ContextLifeLog(3,&guard);guard=7;}
    void RegisterDestructor(void* callback) override {ContextLifeLog(4,callback);}
    void ConstructHeap(Heap& heap) override {ContextLifeLog(5,&heap);std::memset(heap.b,0,sizeof heap.b);}
    void ConfigureHeap(Heap& heap,uint64_t bytes,const char* name,uint32_t flags,
                       uint64_t alignment,void* parent,int32_t mode) override {
        ContextLifeLog(6,&heap,bytes,alignment,flags,name);
        ContextLifeLog(7,parent,uint32_t(mode));
        Write<uint64_t>(heap.b+0x38,NameHash(name));Write(heap.b+0x60,mode);Write(heap.b+0x64,flags);Write(heap.b+0x70,parent);
        if(contextLifeMutation==7)contextLife->fallback=contextLifeMemory.data()+32;
    }
    void DestroyHeap(void* heap) override {
        ContextLifeLog(8,heap);std::memset(heap,0x69,16);
        if(contextLifeMutation==8)const_cast<uint64_t&>(contextLife->pageBytes)=1024;
        if(contextLifeMutation==9)contextLife->entries=contextLifeMemory.data()+40;
    }
} contextLifeServices;
void* MSABI NativeContextPages(uint64_t pageBytes,uint64_t pages,uint32_t flags,const char* name) {
    return contextLifeServices.AllocatePages(pageBytes,pages,flags,name);
}
bool MSABI NativeContextPagesFree(void* allocation,uint64_t pageBytes,const char* name) {
    contextLifeServices.FreePages(allocation,pageBytes,name);return true;
}
void MSABI NativeContextBegin(int32_t* guard) {contextLifeServices.BeginStatic(*guard);}
void MSABI NativeContextEnd(int32_t* guard) {contextLifeServices.EndStatic(*guard);}
int MSABI NativeContextRegister(void* callback) {contextLifeServices.RegisterDestructor(callback);return 0;}
Heap* MSABI NativeContextConstruct(Heap* heap) {contextLifeServices.ConstructHeap(*heap);return heap;}
void MSABI NativeContextConfigure(Heap* heap,uint64_t bytes,const char* name,uint32_t flags,
                                 uint64_t alignment,void* parent,int32_t mode) {
    contextLifeServices.ConfigureHeap(*heap,bytes,name,flags,alignment,parent,mode);
}
void MSABI NativeContextDestroy(void* heap) {contextLifeServices.DestroyHeap(heap);}

struct BootstrapCall {
    unsigned kind;int32_t value;uint64_t bytes;std::string name;uint8_t enabled,initialized,complete;
    bool operator==(const BootstrapCall&) const = default;
};
std::vector<BootstrapCall> bootstrapCalls;
BootstrapState* bootstrapping;
std::array<char,256> bootstrapModule;
std::array<const char*,16> bootstrapNames;
unsigned bootstrapMutation,bootstrapLowerCalls;
bool bootstrapFilenameAvailable;
using LowerCaseFn=int32_t(MSABI*)(int32_t);
LowerCaseFn originalBootstrapLower;
void BootstrapLog(unsigned kind,int32_t value=0,uint64_t bytes=0,const char* name="") {
    bootstrapCalls.push_back({kind,value,bytes,name,bootstrapping->enabled,bootstrapping->initialized,bootstrapping->complete});
}
struct BootstrapServices final : BootstrapEnv {
    uint32_t ModuleFilename(void* module,std::span<char,256> out) override {
        if(module)std::abort();BootstrapLog(0,0,out.size());
        std::memcpy(out.data(),bootstrapModule.data(),out.size());
        if(bootstrapMutation==1)const_cast<uint8_t&>(bootstrapping->enabled)^=1;
        if(bootstrapMutation==2)const_cast<uint8_t&>(bootstrapping->initialized)=1;
        if(bootstrapMutation==3)bootstrapping->profileCount=0;
        if(bootstrapMutation==4)bootstrapNames[3]=bootstrapNames[0];
        return bootstrapFilenameAvailable?uint32_t(std::strlen(out.data()))+1:0;
    }
    int32_t LowerCase(int32_t byte) override {
        BootstrapLog(1,byte);++bootstrapLowerCalls;
        if(bootstrapMutation==5 && bootstrapLowerCalls==1)const_cast<uint8_t&>(bootstrapping->enabled)=0;
        if(bootstrapMutation==6 && bootstrapLowerCalls==1)const_cast<uint8_t&>(bootstrapping->initialized)=1;
        return originalBootstrapLower(byte);
    }
    void InitializeSystem() override {
        BootstrapLog(2,bootstrapping->profileCount);
        SortHashes(bootstrapping->profiles,bootstrapping->profileCount,SortKey::Profile);
        const_cast<uint8_t&>(bootstrapping->initialized)=1;
    }
    int32_t LoadBuffer(const char* text,uint64_t bytes,const char* name,void* map,
                       void* heap,uint8_t mode,void* context) override {
        if(map || heap || context || mode!=1)std::abort();
        BootstrapLog(3,text?int32_t(uint8_t(*text)):-1,bytes,name);
        bootstrapping->complete=0x6b;
        return bootstrapMutation==7?-3:0;
    }
} bootstrapServices;
uint32_t MSABI NativeBootstrapModule(void* module,char* out,uint32_t bytes) {
    if(bytes!=256)std::abort();return bootstrapServices.ModuleFilename(module,std::span<char,256>(out,256));
}
int32_t MSABI NativeBootstrapLower(int32_t byte) {return bootstrapServices.LowerCase(byte);}
void MSABI NativeBootstrapSystem() {bootstrapServices.InitializeSystem();}
int32_t MSABI NativeBootstrapLoad(const char* text,uint64_t bytes,const char* name,void* map,
                                 void* heap,uint8_t mode,void* context) {
    return bootstrapServices.LoadBuffer(text,bytes,name,map,heap,mode,context);
}
struct AssignmentCall {
    uint32_t kind,operation,length;uint64_t value;const char* text;
    std::string copied;void* field{};void* context{};bool raw{};
    bool operator==(const AssignmentCall&) const = default;
};
std::vector<AssignmentCall> assignmentServiceCalls;
unsigned assignmentMutation,assignmentServiceCount;
uint8_t* assignmentDestination;
using AssetHashFn=uint64_t*(MSABI*)(uint64_t*,const char*);
AssetHashFn originalSettingsAssetHash;
void MutateAssignment(Reader& r) {
    ++assignmentServiceCount;
    if(assignmentMutation==1)Write<uint32_t>(r.b+0x144,1);
    if(assignmentMutation==2)Write<void*>(r.b+0x178,assignmentDestination+32);
    if(assignmentMutation==3)Write<uint32_t>(r.b+0x10,0xffffffff);
    if(assignmentMutation==4)Write<uint32_t>(r.b+0xd78,77);
    if(assignmentMutation==5)r.b[0x14]^=0x40;
    if(assignmentMutation==6)errors.Fatal(r,"controlled assignment service failure");
}
struct AssignmentServices final : AssignmentEnv {
    [[noreturn]] void Fatal(Reader& r,const char* message) override {errors.Fatal(r,message);}
    [[noreturn]] void DivisionFault(Reader& r) override {errors.DivisionFault(r);}
    [[noreturn]] void ExpectedToken(Reader& r,uint32_t kind) override {
        assignmentServiceCalls.push_back({0,kind,0,0,nullptr});Fatal(r,"controlled expected token");
    }
    [[noreturn]] void FatalName(Reader& r,const char* text,uint32_t length,const char* name) override {
        assignmentServiceCalls.push_back({6,0,length,0,name});Fatal(r,text);
    }
    [[noreturn]] void ArgumentError(Reader& r,int32_t index,const char* alias,int32_t count) override {
        assignmentServiceCalls.push_back({1,uint32_t(index),uint32_t(count),0,alias});
        Fatal(r,"Insufficient arguments provided to satisfy $%d when processing command alias \"--%s\". %d were provided.");
    }
    [[noreturn]] void UnexpectedArrayToken(Reader& r,uint32_t kind) override {
        assignmentServiceCalls.push_back({2,kind,0,0,nullptr});Fatal(r,"Unexpected %s token while skipping array");
    }
    void* StructContext(void* object,void* metadata) override {
        AssignmentCall call{7,0,0,0,nullptr};call.field=object;call.context=metadata;
        assignmentServiceCalls.push_back(call);MutateAssignment(reader);
        return assignmentDestination+48;
    }
    [[noreturn]] void StringArgumentError(Reader& r,int32_t index,int32_t count) override {
        assignmentServiceCalls.push_back({8,uint32_t(index),uint32_t(count),0,nullptr});
        Fatal(r,"There are not enough arguments to satisfy $%d - only %d are available");
    }
    void StringField(void* field,const char* text,uint32_t length,uint32_t hash,void* context,bool raw) override {
        AssignmentCall call{9,0,length,hash,text};call.field=field;call.context=context;call.raw=raw;
        assignmentServiceCalls.push_back(call);Write(field,hash);MutateAssignment(reader);
    }
    uint64_t AssetHash(const char* text) override {
        uint64_t hash;originalSettingsAssetHash(&hash,text);
        AssignmentCall call{10,0,0,hash,nullptr};call.copied=text;
        assignmentServiceCalls.push_back(call);MutateAssignment(reader);return hash;
    }
    void AssetField(void* field,const char* text,uint32_t bytes,uint64_t hash,void* context) override {
        AssignmentCall call{11,0,bytes,hash,nullptr};call.copied=text;call.field=field;call.context=context;
        assignmentServiceCalls.push_back(call);Write(field,hash);MutateAssignment(reader);
    }
    void Array(Reader& r,uint32_t op) override {
        assignmentServiceCalls.push_back({5,op,0,0,nullptr});
        while(Read<uint32_t>(r.b+0x118)!=16 && Read<uint32_t>(r.b+0x118)!=24)
            nativeLex(&r,r.b+0x118);
        if(Read<uint32_t>(r.b+0x118)!=16)ExpectedToken(r,16);
        nativeLex(&r,r.b+0x118);
        assignmentDestination[11]^=uint8_t(op+1);
        MutateAssignment(r);
    }
} assignmentServices;
void* MSABI NativeSettingsStringContext(void* object,void* metadata) {return assignmentServices.StructContext(object,metadata);}
void MSABI NativeSettingsStringField(void* field,const char* text,uint32_t length,uint32_t hash,void* context,void* copy) {
    assignmentServices.StringField(field,text,length,hash,context,copy==indexRawCopy);
}
uint64_t* MSABI NativeSettingsAssetHash(uint64_t* out,const char* text) {*out=assignmentServices.AssetHash(text);return out;}
void MSABI NativeSettingsAssetField(void* field,const char* text,uint32_t bytes,uint64_t hash,void* context) {
    assignmentServices.AssetField(field,text,bytes,hash,context);
}
void MSABI NativeAssignArray(Reader* r,uint32_t operation) {assignmentServices.Array(*r,operation);}

//Complete installed text, intentionally one registered native container; absent containers use native null selection.
struct SettingsParser final : ParserEnv {
    using ParserEnv::ParserEnv;
    const void* typeRegistry=nullptr;
    [[noreturn]] static void Unsupported() {throw std::logic_error("Settings parser requested an unsupported storage service");}
    [[noreturn]] void Fatal(Reader& r,const char* text) override {errors.Fatal(r,text);}
    [[noreturn]] void DivisionFault(Reader& r) override {errors.DivisionFault(r);}
    [[noreturn]] void FatalName(Reader& r,const char* text,uint32_t n,const char* name) override {errors.FatalName(r,text,n,name);}
    void Warning(Reader& r,const char* text,uint32_t n,const char* name) override {errors.Warning(r,text,n,name);}
    void* StructType(uint32_t hash) override {
        if(!typeRegistry)Unsupported();return LookupStruct(typeRegistry,hash,reader,errors);
    }
    [[noreturn]] void ExpectedToken(Reader& r,uint32_t kind) override {expressionServices.ExpectedToken(r,kind);}
    void* Allocate(void*,uint64_t,const char*,uint32_t) override {Unsupported();}
    void Free(void*,void*) override {Unsupported();}
    void* AllocateAlias(void*,uint64_t,uint32_t,uint32_t) override {Unsupported();}
    void* StructContext(void*,void*) override {Unsupported();}
    uint32_t Append(void*,uint32_t*,uint32_t*,uint32_t,void*,void*) override {Unsupported();}
    void Construct(void*,void*) override {Unsupported();}
    void Initialize(void*,void*,void*) override {Unsupported();}
    void String(void*,const char*,uint32_t,uint32_t,void*,bool) override {Unsupported();}
    void StringField(void*,const char*,uint32_t,uint32_t,void*,bool) override {Unsupported();}
    uint64_t AssetHash(const char*) override {Unsupported();}
    void AssetField(void*,const char*,uint32_t,uint64_t,void*) override {Unsupported();}
    void Array(Reader&,uint32_t) override {Unsupported();}
    [[noreturn]] void ArgumentError(Reader& r,int32_t i,const char* a,int32_t n) override {assignmentServices.ArgumentError(r,i,a,n);}
    [[noreturn]] void StringArgumentError(Reader& r,int32_t i,int32_t n) override {assignmentServices.StringArgumentError(r,i,n);}
    [[noreturn]] void UnexpectedArrayToken(Reader& r,uint32_t kind) override {assignmentServices.UnexpectedArrayToken(r,kind);}
};
[[noreturn]] void MSABI NativeAssignExpected(Reader* r,uint32_t kind) {assignmentServices.ExpectedToken(*r,kind);}
[[noreturn]] void MSABI NativeAssignFatal(Reader* r,const char* text,uint64_t first,const char* alias,uint32_t count) {
    if(std::strstr(text,"Insufficient arguments"))assignmentServices.ArgumentError(*r,int32_t(first),alias,int32_t(count));
    if(std::strstr(text,"There are not enough arguments"))assignmentServices.StringArgumentError(*r,int32_t(first),int32_t(uintptr_t(alias)));
    if(std::strstr(text,"%.*s"))assignmentServices.FatalName(*r,text,uint32_t(first),alias);
    if(std::strstr(text,"Unexpected %s token while skipping array"))
        assignmentServices.UnexpectedArrayToken(*r,Read<uint32_t>(r->b+0x118));
    assignmentServices.Fatal(*r,text);
}
struct ArrayCall {
    unsigned kind;uint8_t type;void* first;void* second;void* context;uint64_t value;uint64_t extra;std::string format;
    bool operator==(const ArrayCall&) const = default;
};
std::vector<ArrayCall> arrayCalls;
uint8_t* arrayCache;uint8_t* arrayAlternative;void* arrayContext;
unsigned arrayMutation;
struct ArrayServices final : ArrayEnv {
    [[noreturn]] void Fatal(Reader& r,const char* text) override {errors.Fatal(r,text);}
    [[noreturn]] void DivisionFault(Reader& r) override {errors.DivisionFault(r);}
    [[noreturn]] void ExpectedToken(Reader&,uint32_t) override {std::abort();}
    [[noreturn]] void FatalName(Reader&,const char*,uint32_t,const char*) override {std::abort();}
    [[noreturn]] void StringArgumentError(Reader&,int32_t,int32_t) override {std::abort();}
    uint64_t AssetHash(const char*) override {std::abort();}
    void AssetField(void*,const char*,uint32_t,uint64_t,void*) override {std::abort();}
    void* StructContext(void* object,void* metadata) override {
        arrayCalls.push_back({0,0,object,metadata,nullptr,0,0,""});
        if(arrayMutation==1)Write<uint32_t>(arrayCache+4,2);
        if(arrayMutation==2)arrayCache[0]=9;
        if(arrayMutation==3)Write<int32_t>(reader.b+0x144,1);
        return arrayContext;
    }
    void ResetArray(uint8_t type,void* storage,uint32_t* count,void* context) override {
        arrayCalls.push_back({1,type,storage,count,context,*count,0,""});
        if(*count>16)std::abort();std::memset(storage,0,uint64_t(*count)*16);*count=0;
        if(arrayMutation==4)Write(Read<uint8_t*>(arrayCache+0x10),arrayAlternative);
    }
    void ClearStrings(void* storage,uint32_t count,void* context) override {
        arrayCalls.push_back({3,10,storage,nullptr,context,count,0,""});
        if(count>16)std::abort();std::memset(storage,0,uint64_t(count)*16);
        if(arrayMutation==4)Write(arrayCache+0x10,arrayAlternative);
    }
    uint32_t AppendArray(uint8_t type,void* array,uint32_t* count,uint32_t* capacity,void* context) override {
        arrayCalls.push_back({2,type,array,count,context,*count,*capacity,""});
        const uint32_t index=(*count)++;++*capacity;
        if(arrayMutation==5)Write(array,arrayAlternative);
        if(arrayMutation==6)arrayCache[0]=0;
        if(arrayMutation==7)arrayCache[1]=0;
        return arrayMutation==8?UINT32_MAX:index;
    }
    void StringField(void* field,const char* text,uint32_t length,uint32_t hash,void* context,bool raw) override {
        arrayCalls.push_back({4,10,field,const_cast<char*>(text),context,length,hash,raw?"raw":"escaped"});
        Write(field,hash);if(arrayMutation==9)reader.b[0x14]^=0x20;
    }
    void ArrayWarning(Reader&,const char* format,uint64_t first,uint64_t second) override {
        arrayCalls.push_back({5,0,nullptr,nullptr,nullptr,first,second,format});
        if(arrayMutation==9)reader.b[0x14]^=0x20;
    }
    [[noreturn]] void ArrayArgumentError(Reader& r,int32_t index,const char* alias,int32_t count) override {
        arrayCalls.push_back({6,0,const_cast<char*>(alias),nullptr,nullptr,uint32_t(index),uint32_t(count),""});
        Fatal(r,"Insufficient arguments provided to satisfy $%d when processing command alias \"--%s\". %d were provided.");
    }
    [[noreturn]] void ArrayRangeError(Reader& r,uint64_t value,uint8_t type) override {
        arrayCalls.push_back({7,type,nullptr,nullptr,nullptr,value,0,""});Fatal(r,"Value %d is out of range for DDL::Type %d");
    }
    [[noreturn]] void ArrayLiteralError(Reader& r,uint32_t kind) override {
        arrayCalls.push_back({8,0,nullptr,nullptr,nullptr,kind,0,""});Fatal(r,"Literal of type %s was unexpected");
    }
} arrayServices;
void* MSABI NativeArrayContext(void* object,void* metadata) {return arrayServices.StructContext(object,metadata);}
template<uint8_t Type> void MSABI NativeArrayReset(void* storage,uint32_t* count,void* context) {
    arrayServices.ResetArray(Type,Type==15?storage:Read<void*>(storage),count,Type==10?context:nullptr);
}
template<uint8_t Type> uint32_t MSABI NativeArrayAppend(void* array,uint32_t* count,uint32_t* capacity,void* context) {
    return arrayServices.AppendArray(Type,array,count,capacity,context);
}
void MSABI NativeArrayClearStrings(void* storage,uint32_t count,void* context) {arrayServices.ClearStrings(storage,count,context);}
void MSABI NativeArrayString(void* field,const char* text,uint32_t length,uint32_t hash,void* context,void* copy) {
    arrayServices.StringField(field,text,length,hash,context,copy==indexRawCopy);
}
void MSABI NativeArrayWarning(Reader* r,const char* format,uint64_t first,uint64_t second) {arrayServices.ArrayWarning(*r,format,first,second);}
[[noreturn]] void MSABI NativeArrayFatal(Reader* r,const char* text,uint64_t first,uint64_t second,int32_t count) {
    if(std::strstr(text,"Insufficient arguments"))arrayServices.ArrayArgumentError(*r,int32_t(first),reinterpret_cast<const char*>(second),count);
    if(std::strstr(text,"out of range"))arrayServices.ArrayRangeError(*r,first,uint8_t(second));
    if(std::strstr(text,"Literal of type"))arrayServices.ArrayLiteralError(*r,Read<uint32_t>(r->b+0x118));
    arrayServices.Fatal(*r,text);
}
struct StringStorageCall {
    unsigned kind;void* heap;void* allocation;uint64_t bytes;uint32_t alignment;
    std::string name;uint64_t fieldPointer;uint32_t fieldLength,fieldHash;
    bool operator==(const StringStorageCall&) const = default;
};
std::vector<StringStorageCall> stringStorageCalls;
uint8_t* storingStringField;uint8_t* storingStringText;void* stringStorageAllocation;
unsigned stringStorageMutation;
struct StringStorageServices final : MapEnv {
    [[noreturn]] void Fatal(Reader& r,const char* message) override {errors.Fatal(r,message);}
    [[noreturn]] void DivisionFault(Reader& r) override {errors.DivisionFault(r);}
    void* Allocate(void* heap,uint64_t bytes,const char* name,uint32_t alignment) override {
        stringStorageCalls.push_back({0,heap,stringStorageAllocation,bytes,alignment,name,
            Read<uint64_t>(storingStringField),Read<uint32_t>(storingStringField+8),Read<uint32_t>(storingStringField+12)});
        if(stringStorageMutation==5)Write<uint64_t>(storingStringField,0x12345678);
        if(stringStorageMutation==6)Write<uint64_t>(storingStringField+8,0x567812349abcdef0);
        if(stringStorageMutation==7)storingStringText[1]='\\';
        return stringStorageAllocation;
    }
    void Free(void* heap,void* allocation) override {
        stringStorageCalls.push_back({1,heap,allocation,0,0,"",
            Read<uint64_t>(storingStringField),Read<uint32_t>(storingStringField+8),Read<uint32_t>(storingStringField+12)});
        if(stringStorageMutation==1)Write<uint64_t>(storingStringField,0x8000000000001234);
        if(stringStorageMutation==2)Write<uint64_t>(storingStringField+8,0x9876123456789abc);
        if(stringStorageMutation==3)storingStringText[0]^=1;
        if(stringStorageMutation==4)static_cast<uint8_t*>(stringStorageAllocation)[0]^=0x40;
    }
} stringStorageServices;
void* MSABI NativeStringStorageAllocate(void* heap,uint64_t bytes,const char* name,uint32_t alignment) {
    return stringStorageServices.Allocate(heap,bytes,name,alignment);
}
void MSABI NativeStringStorageFree(void* heap,void* allocation) {stringStorageServices.Free(heap,allocation);}
struct HeapCall {
    unsigned kind;void* callback;void* first;void* second;uint64_t bytes,reserve,alignment;
    uint32_t flags;std::string name;std::array<uint8_t,0x80> prefix;
    std::array<uint8_t,72> snapshot;
    bool operator==(const HeapCall&) const = default;
};
std::vector<HeapCall> heapCalls;
Heap* initializingHeap;
const uint8_t** heapTypes;uint32_t* heapLimit;
std::array<std::array<uint8_t,0x60>,7> heapMetadata;
uint64_t heapReserve,heapThreadValue;
unsigned heapReserveMutation,heapPlatformMutation,heapBackendMutation,heapSnapshotMutation;
bool heapBackendSuccess;
void* heapSnapshotBase;
HeapCall HeapEvent(unsigned kind,void* callback,void* first,void* second,
                   uint64_t bytes=0,uint64_t reserve=0,uint64_t alignment=0,uint32_t flags=0,
                   const char* name="") {
    HeapCall call{kind,callback,first,second,bytes,reserve,alignment,flags,name,{},{}};
    std::memcpy(call.prefix.data(),initializingHeap->b,call.prefix.size());return call;
}
struct HeapServices final : HeapEnv {
    uint64_t Reserve(void* callback,void* parent) override {
        heapCalls.push_back(HeapEvent(0,callback,parent,nullptr));
        if(heapReserveMutation==1)*heapLimit^=1;
        if(heapReserveMutation==2)for(unsigned i=0;i<5;++i)heapTypes[i]=heapMetadata[5].data();
        if(heapReserveMutation==3)Write<uint64_t>(initializingHeap->b+0x4d8,0x123456789abcdef0);
        if(heapReserveMutation==4)Write<uint64_t>(initializingHeap->b+0x48,heapReserve);
        return heapReserve;
    }
    void PlatformMutation() {
        if(heapPlatformMutation==1)Write(initializingHeap->b,heapMetadata[6].data());
        if(heapPlatformMutation==2)Write<uint32_t>(initializingHeap->b+0x64,0x5a5a5a5a);
        if(heapPlatformMutation==3)Write<uint64_t>(initializingHeap->b+0x4e0,~heapThreadValue);
    }
    void CriticalSection(void* section,uint32_t spin,const char* name,bool tracked) override {
        heapCalls.push_back(HeapEvent(1,nullptr,section,nullptr,spin,0,0,tracked,name));
        std::memset(section,0x35,32);PlatformMutation();
    }
    uint32_t ThreadId() override {
        heapCalls.push_back(HeapEvent(2,nullptr,nullptr,nullptr));PlatformMutation();return uint32_t(heapThreadValue);
    }
    bool Initialize(void* callback,Heap& heap,void* memory,uint64_t bytes,uint32_t flags,
                    uint64_t reserve,uint64_t alignment) override {
        heapCalls.push_back(HeapEvent(3,callback,&heap,memory,bytes,reserve,alignment,flags));
        heap.b[0x4d7]=0x63;
        if(heapBackendMutation==1)Write(heap.b,heapMetadata[5].data());
        if(heapBackendMutation==2)Write<const void*>(heap.b,nullptr);
        if(heapBackendMutation==3)Write(heap.b,heapMetadata[6].data());
        if(heapBackendMutation==4)Write<uint64_t>(heap.b+0x70,0x123456789abcdef0);
        if(heapBackendMutation==5)Write<uint64_t>(heap.b+0x78,0x9876543210abcdef);
        if(heapBackendMutation==6)*heapLimit^=0x80000000u;
        return heapBackendSuccess;
    }
    void Snapshot(void* callback,Heap& heap,std::span<uint8_t,72> out) override {
        auto call=HeapEvent(4,callback,&heap,nullptr);
        std::memcpy(call.snapshot.data(),out.data(),out.size());heapCalls.push_back(call);
        for(unsigned i=0;i<out.size();++i)out[i]=uint8_t(i*13+heapSnapshotMutation);
        Write(out.data(),heapSnapshotBase);
        if(heapSnapshotMutation&1)Write<uint64_t>(heap.b+0x70,0xaaaaaaaa55555555);
        if(heapSnapshotMutation&2)Write<uint64_t>(heap.b+0x78,0xbbbbbbbb77777777);
        if(heapSnapshotMutation&4)heap.b[0x4e7]^=0x17;
    }
} heapServices;
uint64_t MSABI NativeHeapReserve(void* parent) {
    return heapServices.Reserve(reinterpret_cast<void*>(&NativeHeapReserve),parent);
}
uint64_t MSABI NativeHeapThreadId() {
    heapServices.ThreadId();return heapThreadValue;  //original30836f0 zero-extends the returned DWORD
}
int MSABI NativeHeapCriticalSection(void* section,uint32_t spin,const char* name,bool tracked) {
    heapServices.CriticalSection(section,spin,name,tracked);return int(heapThreadValue&1);
}
bool MSABI NativeHeapInitialize(Heap* heap,void* memory,uint64_t bytes,uint32_t flags,uint64_t reserve,uint64_t alignment) {
    return heapServices.Initialize(reinterpret_cast<void*>(&NativeHeapInitialize),*heap,memory,bytes,flags,reserve,alignment);
}
bool MSABI NativeHeapAlternateInitialize(Heap* heap,void* memory,uint64_t bytes,uint32_t flags,uint64_t reserve,uint64_t alignment) {
    return heapServices.Initialize(reinterpret_cast<void*>(&NativeHeapAlternateInitialize),*heap,memory,bytes,flags,reserve,alignment);
}
void MSABI NativeHeapSnapshot(Heap* heap,uint8_t* out) {
    heapServices.Snapshot(reinterpret_cast<void*>(&NativeHeapSnapshot),*heap,std::span<uint8_t,72>(out,72));
}
void MSABI NativeHeapAlternateSnapshot(Heap* heap,uint8_t* out) {
    heapServices.Snapshot(reinterpret_cast<void*>(&NativeHeapAlternateSnapshot),*heap,std::span<uint8_t,72>(out,72));
}
struct ArenaNotice {
    std::string format;uint64_t first,second;
    bool operator==(const ArenaNotice&) const = default;
};
std::vector<ArenaNotice> arenaNotices;
struct ArenaServices final : ArenaEnv {
    void Diagnostic(const char* format,uint64_t first,uint64_t second) override {
        arenaNotices.push_back({format,first,second});
    }
} arenaServices;
void MSABI NativeArenaDiagnostic(const char* format,uint64_t first,uint64_t second) {
    arenaServices.Diagnostic(format,first,std::strstr(format,"Memory size")?second:0);
}
struct BackingCall {
    unsigned kind;Heap* heap;uint32_t flags;void* memory;uint64_t bytes,requested;
    std::string name;std::array<uint8_t,0x100> prefix;
    bool operator==(const BackingCall&) const = default;
};
std::vector<BackingCall> backingCalls;
void* backendMemory;uint64_t backendBytes;bool backendSucceeds;unsigned backendMutation;
struct BackingServices final : HeapBackingEnv {
    void Diagnostic(const char* text,uint64_t first,uint64_t second) override {arenaServices.Diagnostic(text,first,second);}
    bool Backing(Heap& heap,uint32_t flags,void*& memory,uint64_t& bytes,uint64_t requested,const char* name) override {
        BackingCall call{0,&heap,flags,memory,bytes,requested,name,{}};
        std::memcpy(call.prefix.data(),heap.b,call.prefix.size());backingCalls.push_back(call);
        memory=backendMemory;bytes=backendBytes;
        if(backendMutation==1)heap.b[0x140]^=0x55;
        if(backendMutation==2)Write<uint64_t>(heap.b+0xe0,0x1234);
        if(backendMutation==3)Write<uint64_t>(heap.b+0xf0,0x5678);
        return backendSucceeds;
    }
    void FreeBacking(uint32_t flags,void* memory) override {
        BackingCall call{1,initializingHeap,flags,memory,0,0,"",{}};
        std::memcpy(call.prefix.data(),initializingHeap->b,call.prefix.size());backingCalls.push_back(call);
        if(backendMutation==1)initializingHeap->b[0x141]^=0x33;
        if(backendMutation==2)Write<uint64_t>(initializingHeap->b+0xe8,0x9abc);
        if(backendMutation==3)Write<uint64_t>(initializingHeap->b+0xd8,0xdef0);
    }
} backingServices;
bool MSABI NativeBackendBacking(Heap* heap,uint32_t flags,void** memory,uint64_t* bytes,uint64_t requested,const char* name) {
    return backingServices.Backing(*heap,flags,*memory,*bytes,requested,name);
}
void MSABI NativeBackendFreeBacking(uint32_t flags,void* memory) {backingServices.FreeBacking(flags,memory);}
void* tlsfReserveCallback;void* tlsfInitializeCallback;void* tlsfSnapshotCallback;
struct TlsfServices final : HeapEnv {
    uint64_t Reserve(void* callback,void*) override {
        if(callback!=tlsfReserveCallback)std::abort();return 0;  //original3131310
    }
    void CriticalSection(void* section,uint32_t spin,const char* name,bool tracked) override {
        heapServices.CriticalSection(section,spin,name,tracked);
    }
    uint32_t ThreadId() override {return heapServices.ThreadId();}
    bool Initialize(void* callback,Heap& heap,void* memory,uint64_t bytes,uint32_t flags,uint64_t reserve,uint64_t) override {
        if(callback!=tlsfInitializeCallback || flags || reserve)std::abort();
        return InitializeTlsfHeap(heap,memory,bytes,backingServices);
    }
    void Snapshot(void* callback,Heap& heap,std::span<uint8_t,72> out) override {
        if(callback!=tlsfSnapshotCallback)std::abort();SnapshotTlsfHeap(heap,out);
    }
} tlsfServices;
struct AllocationCall {
    unsigned kind;Heap* heap;void* pointer;uint64_t bytes,alignment;const char* name;
    std::array<uint8_t,0x100> prefix;
    bool operator==(const AllocationCall&) const = default;
};
std::vector<AllocationCall> allocationCalls;
Heap* allocatingHeap;
bool actualAllocationBackend,allocationBackendFails,allocationPoolSucceeds,allocationMember;
bool reallocationMutate=false;
unsigned reallocationTrial=0;
void* allocationResult;uint64_t allocationSizeValue;uint32_t allocationRandomValue;
using ActualBackendAllocate=void*(MSABI*)(Heap*,uint64_t,const char*,uint64_t);
using ActualBackendFree=void(MSABI*)(Heap*,void*);
ActualBackendAllocate originalBackendAllocate;ActualBackendFree originalBackendFree;
AllocationCall AllocationEvent(unsigned kind,Heap* heap,void* pointer,uint64_t bytes=0,uint64_t alignment=0,const char* name=nullptr) {
    AllocationCall call{kind,heap,pointer,bytes,alignment,name,{}};
    std::memcpy(call.prefix.data(),heap->b,call.prefix.size());return call;
}
void* MSABI NativeAllocationBackend(Heap*,uint64_t,const char*,uint64_t);
void MSABI NativeFreeBackend(Heap*,void*);
uint64_t MSABI NativeSizeBackend(Heap*,void*);
bool MSABI NativeContainsBackend(Heap*,void*);
void* MSABI NativeReallocationBackend(Heap*,void*,uint64_t,const char*,uint64_t);
struct AllocationServices final : HeapReallocationEnv {
    void Lock(void* section) override {
        auto* heap=reinterpret_cast<Heap*>(static_cast<uint8_t*>(section)-8);
        allocationCalls.push_back(AllocationEvent(0,heap,section));
        if(reallocationMutate && reallocationTrial%3==0)Write(heap->b+0x64,Read<uint32_t>(heap->b+0x64)&~0x40u);
    }
    void Unlock(void* section) override {
        auto* heap=reinterpret_cast<Heap*>(static_cast<uint8_t*>(section)-8);
        allocationCalls.push_back(AllocationEvent(1,heap,section));
    }
    void* BackendAllocate(void* callback,Heap& heap,uint64_t bytes,const char* name,uint64_t alignment) override {
        if(callback!=reinterpret_cast<void*>(&NativeAllocationBackend))std::abort();
        allocationCalls.push_back(AllocationEvent(2,&heap,nullptr,bytes,alignment,name));
        return actualAllocationBackend?AllocateTlsfHeap(heap,bytes,alignment):allocationBackendFails?nullptr:allocationResult;
    }
    void BackendFree(void* callback,Heap& heap,void* allocation) override {
        if(callback!=reinterpret_cast<void*>(&NativeFreeBackend))std::abort();
        allocationCalls.push_back(AllocationEvent(3,&heap,allocation));
        if(actualAllocationBackend)FreeTlsfHeap(heap,allocation);
    }
    uint64_t BackendSize(void* callback,Heap& heap,void* allocation) override {
        if(callback!=reinterpret_cast<void*>(&NativeSizeBackend))std::abort();
        allocationCalls.push_back(AllocationEvent(4,&heap,allocation));
        return actualAllocationBackend?ArenaSize(allocation):allocationSizeValue;
    }
    bool BackendContains(void* callback,Heap& heap,void* allocation) override {
        if(callback!=reinterpret_cast<void*>(&NativeContainsBackend))std::abort();
        allocationCalls.push_back(AllocationEvent(5,&heap,allocation));
        return actualAllocationBackend?ContainsTlsfHeap(heap,allocation):allocationMember;
    }
    void* PoolAllocate(void* pool,uint64_t bytes) override {
        allocationCalls.push_back(AllocationEvent(6,allocatingHeap,pool,bytes));
        return allocationPoolSucceeds?allocationResult:nullptr;
    }
    bool PoolFree(void* pool,void* allocation) override {
        allocationCalls.push_back(AllocationEvent(7,allocatingHeap,pool,reinterpret_cast<uintptr_t>(allocation)));
        return allocationPoolSucceeds;
    }
    uint64_t PoolSize(void* pool,void* allocation) override {
        allocationCalls.push_back(AllocationEvent(8,allocatingHeap,pool,reinterpret_cast<uintptr_t>(allocation)));
        if(reallocationMutate)Write<void*>(allocatingHeap->b+0x50,nullptr);
        return allocationPoolSucceeds?allocationSizeValue:0;
    }
    uint32_t Random() override {
        allocationCalls.push_back(AllocationEvent(9,allocatingHeap,nullptr));return allocationRandomValue;
    }
    void Pattern(void* allocation,uint64_t bytes) override {
        allocationCalls.push_back(AllocationEvent(10,allocatingHeap,allocation,bytes));
        std::memset(allocation,0x73,size_t(bytes));  //required3133850 service,not its claimed implementation
    }
    void Failure(Heap& heap,uint32_t flags) override {
        allocationCalls.push_back(AllocationEvent(11,&heap,nullptr,flags));
    }
    void* BackendReallocate(void* callback,Heap& heap,void* allocation,uint64_t bytes,const char* name,uint64_t alignment) override {
        if(callback!=reinterpret_cast<void*>(&NativeReallocationBackend) || actualAllocationBackend)std::abort();
        allocationCalls.push_back(AllocationEvent(12,&heap,allocation,bytes,alignment,name));
        if(reallocationMutate)Write(heap.b+0x64,Read<uint32_t>(heap.b+0x64)^0x40u);
        return allocationBackendFails?nullptr:allocationResult;
    }
} allocationServices;
void* MSABI NativeReallocationBackend(Heap* heap,void* allocation,uint64_t bytes,const char* name,uint64_t alignment) {
    return allocationServices.BackendReallocate(reinterpret_cast<void*>(&NativeReallocationBackend),*heap,allocation,bytes,name,alignment);
}
void MSABI NativeAllocationLock(void* section) {allocationServices.Lock(section);}
void MSABI NativeAllocationUnlock(void* section) {allocationServices.Unlock(section);}
void* MSABI NativeAllocationBackend(Heap* heap,uint64_t bytes,const char* name,uint64_t alignment) {
    allocationCalls.push_back(AllocationEvent(2,heap,nullptr,bytes,alignment,name));
    return actualAllocationBackend?originalBackendAllocate(heap,bytes,name,alignment):allocationBackendFails?nullptr:allocationResult;
}
void MSABI NativeFreeBackend(Heap* heap,void* allocation) {
    allocationCalls.push_back(AllocationEvent(3,heap,allocation));
    if(actualAllocationBackend)originalBackendFree(heap,allocation);
}
uint64_t MSABI NativeSizeBackend(Heap* heap,void* allocation) {
    return allocationServices.BackendSize(reinterpret_cast<void*>(&NativeSizeBackend),*heap,allocation);
}
bool MSABI NativeContainsBackend(Heap* heap,void* allocation) {
    return allocationServices.BackendContains(reinterpret_cast<void*>(&NativeContainsBackend),*heap,allocation);
}
void* MSABI NativePoolAllocate(void* pool,uint64_t bytes) {return allocationServices.PoolAllocate(pool,bytes);}
bool MSABI NativePoolFree(void* pool,void* allocation) {return allocationServices.PoolFree(pool,allocation);}
uint64_t MSABI NativePoolSize(void* pool,void* allocation) {return allocationServices.PoolSize(pool,allocation);}
uint32_t MSABI NativeAllocationRandom() {return allocationServices.Random();}
void MSABI NativeAllocationPattern(void* allocation,uint64_t bytes) {allocationServices.Pattern(allocation,bytes);}
void MSABI NativeAllocationFailure(Heap* heap,uint32_t flags) {allocationServices.Failure(*heap,flags);}
uint64_t lexerCalls=0,stringCalls=0,numberCalls=0,checks=0,unitCalls=0,filterCalls=0;
std::array<uint64_t,25> kinds{};

size_t Difference(const uint8_t* a,const uint8_t* b,size_t n) { size_t i=0; while(i<n && a[i]==b[i])++i; return i; }
void Equal(bool got,bool want,unsigned caseId,const char* area) {
    checks+=3;
    if (got!=want || std::memcmp(&reader,&expectedReader,sizeof reader) || std::memcmp(&token,&expectedToken,sizeof token)) {
        std::printf("FAIL %s case%u return%d/%d reader+%zx token+%zx kinds%u/%u\n",area,caseId,got,want,
            Difference(reader.b,expectedReader.b,sizeof reader.b),Difference(token.b,expectedToken.b,sizeof token.b),
            Read<uint32_t>(reader.b+0x118),Read<uint32_t>(expectedReader.b+0x118));
        std::exit(1);
    }
}
void Prepare(const char* p,size_t n) {
    Dirty(&reader,sizeof reader); Dirty(&token,sizeof token);
    Write(reader.b,p); Write(reader.b+8,p+n); Write<uint32_t>(reader.b+0x10,uint32_t(Random()));
}
void LexerCase(const char* text,size_t length,unsigned c,bool alias) {
    Prepare(text,length);
    void* out=alias?reader.b+0x118:token.b;
    for (size_t step=0;step<length+2;++step) {
        savedReader=reader; savedToken=token;
        const bool expected=nativeLex(&reader,out);
        expectedReader=reader; expectedToken=token;
        reader=savedReader; token=savedToken;
        const bool got=NextToken(reader,out);
        Equal(got,expected,c,"lexer");
        ++lexerCalls;
        const unsigned kind=Read<uint32_t>(out);
        if (kind<kinds.size()) ++kinds[kind];
        if (!got || kind==24 || Read<const char*>(reader.b)>text+length) break;
        if (Read<const char*>(reader.b)==Read<const char*>(savedReader.b)) std::abort();
    }
}

// Slice322e077..322e0d0 has no calls. Its caller supplies RSI=0; the only patch returns the slice.
__attribute__((noinline)) void OriginalDecode(uint64_t entry) {
    asm volatile("xor %%esi,%%esi\n\tcall *%[entry]" : : [entry] "r"(entry)
        : "rax","rbx","rcx","rdx","rsi","rdi","r8","r9","r10","r11","memory","cc");
}
//322e066..322e0ea is a caller slice: its call shadow overwrites [rsp], so enter/leave by JMP.
__attribute__((noinline)) void OriginalEmbeddedBootstrap(uint64_t entry,const char* profile) {
    asm volatile("mov %%rdi,%%r12\n\tmov %%rsi,%%r14\n\tmov %%rsp,%%r13\n\t"
        "and $-16,%%rsp\n\tsub $0x90,%%rsp\n\txor %%esi,%%esi\n\t"
        "lea 1f(%%rip),%%r15\n\tjmp *%%r12\n\t1: mov %%r13,%%rsp"
        : "+D"(entry),"+S"(profile) :
        : "rax","rbx","rcx","rdx","r8","r9","r10","r11","r12","r13","r14","r15","memory","cc");
}
}

int main() {
    struct sigaction action{};action.sa_handler=NativeDivisionFault;sigemptyset(&action.sa_mask);
    if(sigaction(SIGFPE,&action,nullptr))return 1;
    const std::string home=std::getenv("HOME");
    auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    msm2::assets::InstalledImage sourceImage(home+"/Games/MSM2");
    msm2::assets::SettingsSource loadedSource(sourceImage);
    const void* retainedSourceMetadata=loadedSource.sceneSelectorMetadata();
    const uint8_t* retainedSourceText=loadedSource.text().data();
    msm2::assets::SettingsSource installedSettings(std::move(loadedSource));
    loadedSource=std::move(installedSettings);installedSettings=std::move(loadedSource);
    if(installedSettings.sceneSelectorMetadata()!=retainedSourceMetadata || installedSettings.text().data()!=retainedSourceText) {
        std::puts("FAIL installed Settings moved ownership");return 1;
    }
    constexpr std::pair<uint32_t,uint32_t> installedRanges[]={{0xa003090,0xb0},{0xa018890,512},{0x5d43fc0,64},
        {0xa0282f0,0x16481},{0xa0282d0,32},{0x37329f,16}};
    uint64_t installedRangeBytes=0;
    if(sourceImage.imageBase()!=exe.base) {std::puts("FAIL installed PE base");return 1;}
    for(const auto& [rva,bytes]:installedRanges) {
        const auto actual=sourceImage.bytes(rva,bytes);
        if(std::memcmp(actual.data(),exe.at(rva),bytes) || sourceImage.rva(exe.base+rva)!=rva) {
            std::printf("FAIL installed PE range%x/%u\n",rva,bytes);return 1;
        }
        installedRangeBytes+=bytes;
    }
    unsigned installedRangeRejects=0;
    for(uint64_t address:{exe.base-1,exe.base+uint64_t(UINT32_MAX)+1})
        try {sourceImage.rva(address);}catch(const std::runtime_error&) {++installedRangeRejects;}
    for(const auto& [rva,bytes]:{std::pair<uint32_t,uint32_t>{0xfffffff0,256},{0,1}})
        try {sourceImage.bytes(rva,bytes);}catch(const std::runtime_error&) {++installedRangeRejects;}
    if(installedRangeRejects!=4) {std::puts("FAIL installed PE section/address rejection");return 1;}
    const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    // Wine59660 obtains locinfo through a Windows TLS thread. Supply the C-locale provider only;
    // original_isctype_l and the installed classification table still calculate every answer.
    Write(localeInfo.data(),reinterpret_cast<const uint16_t*>(crt.export_va("_wctype"))+1);
    Write<uint32_t>(localeInfo.data()+8,1);
    crt.patch_jump(0x59660,reinterpret_cast<void*>(&NativeLocale));
    for (const char* name : {"isspace","isdigit"}) exe.set_import(std::string("api-ms-win-crt-string-l1-1-0.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
    for (const char* name : {"memcmp","memcpy","memchr","memset"}) exe.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
    exe.patch_jump(0x3151b60,reinterpret_cast<void*>(&NativeFatal));
    nativeLex=reinterpret_cast<Lex>(exe.at(0x314ff30)); nativeNumber=reinterpret_cast<Lex>(exe.at(0x31516f0));
    nativeString=reinterpret_cast<StringLex>(exe.at(0x31518f0)); nativeUnit=reinterpret_cast<Unit>(exe.at(0x314f7a0));
    nativeFilter=reinterpret_cast<Filter>(exe.at(0x31521f0)); nativeActive=reinterpret_cast<Active>(exe.at(0x3154650));

    // Check the imported classification domain actually passed by the lexer, including negative bytes.
    using Ctype=int(MSABI*)(int);
    const auto space=reinterpret_cast<Ctype>(crt.export_va("isspace"));
    const auto digit=reinterpret_cast<Ctype>(crt.export_va("isdigit"));
    for (int c=-128;c<128;++c) {
        checks+=2;
        if (bool(space(c))!=(c==' ' || (c>=9 && c<=13)) || bool(digit(c))!=(c>='0' && c<='9')) {std::printf("FAIL installed ctype %d\n",c);return 1;}
    }
    constexpr size_t embeddedSize=0x16481;
    const std::vector<uint8_t> installed(exe.at(0xa0282f0),exe.at(0xa0282f0)+embeddedSize);
    std::array<uint8_t,32> installedKey; std::memcpy(installedKey.data(),exe.at(0xa0282d0),32);
    *exe.at(0x322e0d0)=0xc3;
    std::vector<uint8_t> decoded,original;
    uint64_t decodedBytes=0;
    for (unsigned c=0;c<201;++c) {
        original=installed;
        auto key=installedKey;
        if (c) { Dirty(original.data(),original.size()); Dirty(key.data(),key.size()); }
        decoded=original;
        auto decodedKey=key;
        std::memcpy(exe.at(0xa0282f0),original.data(),original.size()); std::memcpy(exe.at(0xa0282d0),key.data(),32);
        OriginalDecode(exe.base+0x322e077); DecodeEmbedded(decoded,decodedKey);
        if (std::memcmp(decoded.data(),exe.at(0xa0282f0),embeddedSize) || std::memcmp(decodedKey.data(),exe.at(0xa0282d0),32)) {std::printf("FAIL decode %u\n",c);return 1;}
        decodedBytes+=embeddedSize+32;
    }
    decoded=installed; auto key=installedKey; DecodeEmbedded(decoded,key); decoded.resize(decoded.size()+32,0);
    if(installedSettings.text().size()!=embeddedSize || std::memcmp(installedSettings.text().data(),decoded.data(),embeddedSize)) {
        std::puts("FAIL installed Settings full decoded source");return 1;
    }
    // The installed text stays private; no token text or credentials are printed or committed.
    LexerCase(reinterpret_cast<const char*>(decoded.data()),embeddedSize,0,true);
    LexerCase(reinterpret_cast<const char*>(decoded.data()),embeddedSize,1,false);
    const char* samples[]={"", "  \r\n\v\f\t ", "ABC abc _ x1 123 true false True false_ true1", "!&(),.=?[]^{}| $1 $9 $0 -- *= += -= /= #comment\n//text\nx",
        "%file test.cfg\nScene ActorMax110K", "%file \n x\nY", "%file", "%filex", "%file x", "0x1f 0XABC -0xFFFFFFFFFFFFFFFF -18446744073709551615 18446744073709551615.25",
        ".0 -.1 -0.0 1. 1.234567890123456789012345 0x", "\"abc\" \"a\\\"b\\n\\t\\q\\\\c\" \"$1\" \"$9\" ||abc||", "||a|||b||||x||", "||", "||a", "\"", "\"$\"", "\"$0\"", "\"$1", "abc\x80\xff", "$1 \"$2\""};
    std::array<char,512> text{};
    for (unsigned c=0;c<24000;++c) {
        if (c<std::size(samples)*2) {
            const char* sample=samples[c/2]; const size_t n=std::strlen(sample);
            std::memcpy(text.data(),sample,n); std::memset(text.data()+n,0,text.size()-n);
            LexerCase(text.data(),n,c+2,c&1);
        } else {
            const size_t n=Random()%180;
            for (size_t i=0;i<n;++i) text[i]=char(Random());
            std::memset(text.data()+n,0,text.size()-n);
            LexerCase(text.data(),n,c+2,c&1);
        }
    }
    // Direct string modes exercise raw/quoted/reference paths and preserved upper value bytes.
    constexpr char stringBytes[]="abc\\nt|\"$0123456789\n\0";
    for (unsigned c=0;c<60000;++c) {
        const size_t n=Random()%200;
        for(size_t i=0;i<n;++i) text[i]=stringBytes[Random()%(sizeof stringBytes-1)];
        std::memset(text.data()+n,0,text.size()-n);
        Prepare(text.data(),n);
        const uint32_t mode=c%4; void* out=(c&1)?reader.b+0x118:token.b;
        savedReader=reader;savedToken=token;
        const bool expected=nativeString(&reader,out,mode);
        expectedReader=reader;expectedToken=token;reader=savedReader;token=savedToken;
        Equal(ReadString(reader,out,mode),expected,c,"string");++stringCalls;
    }
    for (unsigned c=0;c<60000;++c) {
        size_t n=0;
        if(c&1)text[n++]='-';
        if(c%3==0) {text[n++]='0';text[n++]=(c&2)?'X':'x';}
        const size_t digits=Random()%64;
        for(size_t i=0;i<digits;++i) text[n++]="0123456789abcdefABCDEF"[Random()%21];
        if(c%3) {text[n++]='.';const size_t fraction=Random()%30;for(size_t i=0;i<fraction;++i)text[n++]='0'+Random()%10;}
        text[n++]='Z';std::memset(text.data()+n,0,text.size()-n);
        Prepare(text.data(),n);void* out=(c&1)?reader.b+0x118:token.b;
        savedReader=reader;savedToken=token;
        const bool expected=nativeNumber(&reader,out);
        expectedReader=reader;expectedToken=token;reader=savedReader;token=savedToken;
        Equal(ReadNumber(reader,out),expected,c,"number");++numberCalls;
    }
    std::vector<uint32_t> profiles;
    using Hash=uint32_t(MSABI*)(const char*,uint32_t);
    const auto nativeHash=reinterpret_cast<Hash>(exe.at(0x307b5c0));
    uint64_t profileChecks=0;
    for (unsigned c=0;c<60000;++c) {
        const size_t n=c%27;
        for(size_t i=0;i<n;++i) text[i]=char(1+Random()%255);
        text[n]=0;
        const bool null=c%31==0;
        const uint32_t hash=nativeHash(null?nullptr:text.data(),0xedb88320);
        if(ProfileHash(null?nullptr:text.data(),uint32_t(n))!=hash) {std::printf("FAIL profile hash %u\n",c);return 1;}
        profiles.resize(c%63);
        for(auto& x:profiles)x=uint32_t(Random());
        if(!profiles.empty() && c&1) profiles[c%profiles.size()]=hash;
        std::sort(profiles.begin(),profiles.end());
        Write<uint32_t>(exe.at(0xc1c3f78),uint32_t(profiles.size()));std::memcpy(exe.at(0xc1c3f80),profiles.data(),profiles.size()*4);
        if(nativeActive(null?nullptr:text.data(),uint32_t(n))!=ProfileActive(null?nullptr:text.data(),uint32_t(n),profiles)) {std::printf("FAIL profile search %u\n",c);return 1;}
        profileChecks+=2;
    }
    std::array<uint8_t,0x28> value,savedValue,expectedValue;
    uint64_t nullUnits=0,aliasUnits=0,acceptedUnits=0;
    const char* units[]={"K","KB","M","MB","G","GB","k","kb","m","mb","g","gb","KiB","","KBx"};
    for(unsigned c=0;c<60000;++c) {
        const char* suffix=units[c%std::size(units)];
        const size_t length=std::strlen(suffix);
        std::memcpy(text.data(),suffix,length);std::memcpy(text.data()+length," NextName",10);
        Prepare(text.data()+length,length?9:0);
        Write<uint32_t>(reader.b+0x118,c%5?0:1);Write(reader.b+0x128,text.data());Write<uint64_t>(reader.b+0x130,length);
        Dirty(value.data(),value.size());void* out=c%7==0?nullptr:c%7==1?reader.b+0x108:value.data();
        savedReader=reader;savedToken=token;savedValue=value;
        const bool expected=nativeUnit(&reader,out);
        expectedReader=reader;expectedToken=token;expectedValue=value;reader=savedReader;token=savedToken;value=savedValue;
        Equal(ReadUnit(reader,out),expected,c,"unit");checks++;
        if(value!=expectedValue){std::printf("FAIL unit value %u\n",c);return 1;}
        ++unitCalls;acceptedUnits+=expected;nullUnits+=expected&&!out;aliasUnits+=expected&&out==reader.b+0x108;
    }
    uint64_t fatalFilters=0;
    profiles={ProfileHash("game",4),ProfileHash("final",5),ProfileHash("i30",3)};
    std::sort(profiles.begin(),profiles.end());Write<uint32_t>(exe.at(0xc1c3f78),uint32_t(profiles.size()));std::memcpy(exe.at(0xc1c3f80),profiles.data(),profiles.size()*4);
    const char* filters[]={"game Next", "!game Next", "!unknown X", "I30 X", "final {", "!!game X", "!23 X", "!\"bad\" X", "? X", " game X"};
    for(unsigned c=0;c<20000;++c) {
        const auto* filter=filters[c%std::size(filters)];const size_t n=std::strlen(filter);
        std::memcpy(text.data(),filter,n);std::memset(text.data()+n,0,text.size()-n);Prepare(text.data(),n);
        nativeLex(&reader,reader.b+0x118);savedReader=reader;savedToken=token;
        fatal=false;fatalText.clear();bool expected=false;
        if(!sigsetjmp(failureJump,1))expected=nativeFilter(&reader);
        const bool expectedFatal=fatal;const std::string expectedMessage=fatalText;
        expectedReader=reader;expectedToken=token;reader=savedReader;token=savedToken;
        fatal=false;fatalText.clear();bool got=false;
        if(!sigsetjmp(failureJump,1))got=ReadFilter(reader,profiles,errors);
        Equal(got,expected,c,"filter");checks++;
        if(fatal!=expectedFatal || fatalText!=expectedMessage) {std::printf("FAIL filter fatal %u\n",c);return 1;}
        fatalFilters+=fatal;++filterCalls;
    }
    using Init=bool(MSABI*)(Reader*,const char*,uint64_t,const char*,uint8_t,void*);
    const auto nativeInit=reinterpret_cast<Init>(exe.at(0x31514a0));
    uint64_t initializations=0,filenameAliases=0,inputAliases=0;
    std::array<char,600> filename{};
    for(unsigned c=0;c<16000;++c) {
        const char* sample=samples[c%std::size(samples)];const size_t n=std::strlen(sample);
        std::memcpy(text.data(),sample,n);std::memset(text.data()+n,0,text.size()-n);
        const size_t nameSize=Random()%599;
        for(size_t i=0;i<nameSize;++i)filename[i]='a'+Random()%26;
        filename[nameSize]=0;
        Dirty(&reader,sizeof reader);Dirty(&token,sizeof token);
        const char* input=c%13==0?reinterpret_cast<const char*>(reader.b+0x800):text.data();
        const char* name=c%17==0?reinterpret_cast<const char*>(reader.b+0x600):c%7==0?nullptr:filename.data();
        const uint8_t mode=uint8_t(Random());void* context=reinterpret_cast<void*>(Random());
        savedReader=reader;savedToken=token;
        const bool expected=nativeInit(&reader,input,n,name,mode,context);
        expectedReader=reader;expectedToken=token;reader=savedReader;token=savedToken;
        Equal(InitializeReader(reader,input,n,name,mode,context),expected,c,"initialize");
        ++initializations;filenameAliases+=name==reinterpret_cast<const char*>(reader.b+0x600);
        inputAliases+=input==reinterpret_cast<const char*>(reader.b+0x800);
    }
    using Add=void(MSABI*)(const char*);
    const auto nativeAdd=reinterpret_cast<Add>(exe.at(0x3154000));
    uint64_t profileAdds=0,gatedAdds=0,duplicateAdds=0;
    std::array<uint8_t,0x220> profileSaved,profileExpected;
    auto* profileBlock=exe.at(0xc1c3f60);
    auto* count=reinterpret_cast<int32_t*>(exe.at(0xc1c3f78));
    auto* hashes=reinterpret_cast<uint32_t*>(exe.at(0xc1c3f80));
    for(unsigned c=0;c<60000;++c) {
        const size_t n=Random()%100;for(size_t i=0;i<n;++i)text[i]=char(1+Random()%255);text[n]=0;
        const char* name=c%17==0?nullptr:text.data();
        const uint8_t enabled=c%7?uint8_t(1+Random()%255):0;
        const uint8_t initialized=c%13==0?uint8_t(1+Random()%255):0;
        Dirty(profileBlock,profileSaved.size());
        *count=c%61==0?-int32_t(c%3+1):int32_t(Random()%90);
        const int32_t initialCount=*count;
        if(initialCount>0 && c%3==0)hashes[c%uint32_t(initialCount)]=nativeHash(name,0xedb88320);
        exe.ref<uint8_t>(0xa022340)=enabled;exe.ref<uint8_t>(0xc1b3d58)=initialized;
        if(!enabled || initialized)name=reinterpret_cast<const char*>(1); //unreadable is legal behind these native gates
        std::memcpy(profileSaved.data(),profileBlock,profileSaved.size());
        nativeAdd(name);const int32_t expectedCount=*count;
        std::memcpy(profileExpected.data(),profileBlock,profileExpected.size());
        std::memcpy(profileBlock,profileSaved.data(),profileSaved.size());
        AddProfile(name,enabled,initialized,*count,hashes);checks++;
        if(std::memcmp(profileExpected.data(),profileBlock,profileExpected.size())){std::printf("FAIL profile append %u\n",c);return 1;}
        ++profileAdds;gatedAdds+=!enabled || initialized;
        duplicateAdds+=enabled && !initialized && expectedCount==initialCount;
    }
    using Lookup=Binding*(MSABI*)(Binding*,uint32_t);
    const auto nativeLookup=reinterpret_cast<Lookup>(exe.at(0x31546e0));
    std::array<Container,64> containers,containerSaved,containerExpected;
    std::array<ContainerEntry,64> entries,entriesSaved,entriesExpected;
    Binding binding,bindingSaved,bindingExpected;
    auto* registryCount=reinterpret_cast<int32_t*>(exe.at(0xc1c3d60));
    auto*& registryTable=exe.ref<const ContainerEntry*>(0xc1c3f70);
    std::array<uint8_t,32> countSaved,countExpected;
    uint64_t lookups=0,containerAliases=0,countAliases=0,hits=0;
    for(unsigned c=0;c<60000;++c) {
        const int32_t n=int32_t(Random()%65);
        Dirty(containers.data(),sizeof containers);Dirty(entries.data(),sizeof entries);Dirty(&binding,sizeof binding);
        for(unsigned i=0;i<entries.size();++i) {entries[i].hash=uint32_t(Random()%128);entries[i].container=&containers[i];}
        std::sort(entries.begin(),entries.begin()+n,[](const auto& a,const auto& b){return a.hash<b.hash;});
        uint32_t hash=uint32_t(Random()%256);if(n && c&1)hash=entries[c%uint32_t(n)].hash;
        Dirty(exe.at(0xc1c3d60),countSaved.size());*registryCount=n;registryTable=entries.data();
        Binding* out=c%7==0?reinterpret_cast<Binding*>(registryCount):c%7==1?reinterpret_cast<Binding*>(&containers[c%64].object):&binding;
        containerSaved=containers;entriesSaved=entries;bindingSaved=binding;
        std::memcpy(countSaved.data(),registryCount,countSaved.size());
        const auto* expected=nativeLookup(out,hash);
        containerExpected=containers;entriesExpected=entries;bindingExpected=binding;
        std::memcpy(countExpected.data(),registryCount,countExpected.size());
        const bool found=Read<void*>(out->b)!=nullptr;
        containers=containerSaved;entries=entriesSaved;binding=bindingSaved;
        std::memcpy(registryCount,countSaved.data(),countSaved.size());
        const auto* got=FindContainer(out,hash,*registryCount,registryTable);checks+=5;
        if(got!=expected || std::memcmp(&binding,&bindingExpected,sizeof binding) ||
           std::memcmp(containers.data(),containerExpected.data(),sizeof containers) ||
           std::memcmp(entries.data(),entriesExpected.data(),sizeof entries) ||
           std::memcmp(registryCount,countExpected.data(),countExpected.size())) {std::printf("FAIL container lookup %u\n",c);return 1;}
        ++lookups;containerAliases+=out==reinterpret_cast<Binding*>(&containers[c%64].object);
        countAliases+=out==reinterpret_cast<Binding*>(registryCount);hits+=found;
    }
    //Scene defaults are applied by the registered metadata callback, after the zero constructor.
    using SceneCtor=SceneSettings*(MSABI*)(SceneSettings*);
    using SceneDefault=bool(MSABI*)(SceneSettings*);
    const auto nativeSceneCtor=reinterpret_cast<SceneCtor>(exe.at(0x2ff7490));
    const auto nativeSceneDefault=reinterpret_cast<SceneDefault>(exe.at(0x2ff7460));
    SceneSettings scene,sceneSaved,sceneExpected;
    uint64_t sceneCalls=0;
    for(unsigned c=0;c<50000;++c) {
        Dirty(&scene,sizeof scene);sceneSaved=scene;
        const auto* expected=nativeSceneCtor(&scene);sceneExpected=scene;scene=sceneSaved;
        const auto* got=ConstructSceneSettings(scene);checks+=2;
        if(got!=expected || std::memcmp(&scene,&sceneExpected,sizeof scene)) {std::printf("FAIL Scene ctor%u\n",c);return 1;}
        Dirty(&scene,sizeof scene);sceneSaved=scene;
        const bool expectedDefault=nativeSceneDefault(&scene);sceneExpected=scene;scene=sceneSaved;
        checks+=2;
        if(ResetSceneSettings(scene)!=expectedDefault || std::memcmp(&scene,&sceneExpected,sizeof scene)) {std::printf("FAIL Scene defaults%u\n",c);return 1;}
        sceneCalls+=2;
    }
    //314f240 retains the current selector and its destination; count/type/target can alias.
    using Assign=void(MSABI*)(Reader*,uint32_t,uint64_t);
    const auto nativeAssign=reinterpret_cast<Assign>(exe.at(0x314f240));
    using DoubleAssign=void(MSABI*)(Reader*,uint32_t,double);
    const auto nativeDoubleAssign=reinterpret_cast<DoubleAssign>(exe.at(0x314ec70));
    std::array<uint8_t,64> destination,destinationSaved,destinationExpected;
    constexpr uint64_t operands[]={0,1,UINT64_MAX,0x80,0x8000,0x80000000,0x8000000000000000ULL,
        0x7fffffffffffffffULL,0xff,0xffff,0xffffffff,0x100,0x10000,0x100000000ULL,
        0x100000001ULL,0xffffffffffff0000ULL};
    constexpr uint64_t specialBits[]={0,0x8000000000000000ULL,0x7ff0000000000000ULL,
        0xfff0000000000000ULL,0x7ff8000000001234ULL,0x7ff0000000001234ULL,
        1,0x8000000000000001ULL,0x7fc12345,0x7f800123,0x7f800000,0xff800000};
    std::array<uint64_t,2> assignmentCalls{},assignmentFatals{},assignmentDivisions{},assignmentNulls{},assignmentAliases{};
    std::array<std::array<uint64_t,16>,2> assignmentKinds{};
    constexpr double doubleOperands[]={0.0,-0.0,1.0,-1.0,0.125,0.025,127.9,-128.0,32767.9,-32768.0,
        2147483647.9,-2147483648.0,-2147483649.0,0x1p32-1,0x1p63,0x1p64,-0x1p63,0x1p63-0x1p10,0x1p64-0x1p11};
    const uint32_t savedCsr=tse::simd::getcsr();
    for(unsigned family=0;family<2;++family) for(unsigned c=0;c<300000;++c) {
        Dirty(&reader,sizeof reader);Dirty(destination.data(),destination.size());
        const int32_t depth=c%31==0?int32_t(c%5)-3:2+int32_t(Random()%7);
        Write<int32_t>(reader.b+0x144,depth);
        auto* selector=reader.b+std::max<int32_t>(depth,2)*32+0x128;
        const uint8_t kind=c%17==0?uint8_t(Random()):uint8_t(c%16);
        selector[0]=kind;selector[1]=c%19==0?uint8_t(3+Random()%253):uint8_t(Random()%3);
        const uint32_t operation=c%41==0?uint32_t(Random()):c%7;
        void* target;
        switch(c%11) {
            case 0: target=nullptr;break;
            case 1: target=reader.b+0x144;break;
            case 2: target=selector+0x10;break;
            case 3: target=selector;break;
            default: target=destination.data()+c%16;break;
        }
        Write(selector+0x10,target);
        uint64_t operand=c&1?Random():operands[(c/2)%std::size(operands)];
        if(c%5==0 && target && c%11>3) Write<uint64_t>(target,specialBits[(c/5)%std::size(specialBits)]);
        //Native signed byte/word division does not trap on min/-1; DWORD/QWORD does.
        if(c%101==0) {
            selector[0]=uint8_t(4+c%4);selector[1]=0;
            target=destination.data();Write(selector+0x10,target);operand=UINT64_MAX;
            const uint64_t minimum=uint64_t(1)<<(8*(uint64_t(1)<<(selector[0]-4))-1);
            Write<uint64_t>(target,minimum);
        }
        double doubleOperand=c%3==0?std::bit_cast<double>(specialBits[(c/3)%std::size(specialBits)]):
            c%3==1?doubleOperands[(c/3)%std::size(doubleOperands)]:std::bit_cast<double>(Random());
        if(c%101==0)doubleOperand=-1.0;
        const uint32_t effectiveOperation=c%101==0?4:operation;
        const uint32_t csr=c&2?0x9fc0:0x1f80;
        savedReader=reader;destinationSaved=destination;
        fatal=false;divisionFault=0;fatalText.clear();tse::simd::setcsr(csr);
        if(!sigsetjmp(failureJump,1)) {
            if(family)nativeDoubleAssign(&reader,effectiveOperation,doubleOperand);
            else nativeAssign(&reader,effectiveOperation,operand);
        }
        const bool expectedFatal=fatal,expectedDivision=divisionFault;
        const std::string expectedText=fatalText;expectedReader=reader;destinationExpected=destination;
        reader=savedReader;destination=destinationSaved;
        fatal=false;divisionFault=0;fatalText.clear();tse::simd::setcsr(csr);
        if(!sigsetjmp(failureJump,1)) {
            if(family)AssignDouble(reader,effectiveOperation,doubleOperand,errors);
            else AssignInteger(reader,effectiveOperation,operand,errors);
        }
        checks+=5;
        if(std::memcmp(&reader,&expectedReader,sizeof reader) || destination!=destinationExpected ||
           fatal!=expectedFatal || bool(divisionFault)!=expectedDivision || fatalText!=expectedText) {
            std::printf("FAIL assign%u family%u depth%d kind%u group%u op%u operand%llx reader+%zx dst+%zx fatal%d/%d div%d/%d\n",
                c,family,depth,savedReader.b[std::max<int32_t>(depth,2)*32+0x128],savedReader.b[std::max<int32_t>(depth,2)*32+0x129],
                effectiveOperation,(unsigned long long)(family?std::bit_cast<uint64_t>(doubleOperand):operand),Difference(reader.b,expectedReader.b,sizeof reader),
                Difference(destination.data(),destinationExpected.data(),destination.size()),fatal,expectedFatal,int(divisionFault),expectedDivision);
            return 1;
        }
        ++assignmentCalls[family];assignmentFatals[family]+=fatal;assignmentDivisions[family]+=divisionFault;
        assignmentNulls[family]+=!target;assignmentAliases[family]+=target && c%11<4;
        const auto actualKind=savedReader.b[std::max<int32_t>(depth,2)*32+0x128];
        if(actualKind<assignmentKinds[family].size())++assignmentKinds[family][actualKind];
    }
    tse::simd::setcsr(savedCsr);
    std::array<uint8_t,64> originalStructCode;
    std::memcpy(originalStructCode.data(),exe.at(0x30bc390),originalStructCode.size());
    exe.patch_jump(0x314fc00,reinterpret_cast<void*>(&NativeWarning));
    exe.patch_jump(0x30bc390,reinterpret_cast<void*>(&NativeStruct));
    using SelectCall=void(MSABI*)(Reader*,const char*,uint32_t);
    const auto nativeSelect=reinterpret_cast<SelectCall>(exe.at(0x3153360));
    using NameHashCall=uint32_t(MSABI*)(const char*,uint32_t,uint32_t);
    const auto nativeNameHash=reinterpret_cast<NameHashCall>(exe.at(0x307b020));
    using FieldFind=int32_t(MSABI*)(const void*,uint32_t);
    using FieldPtr=void*(MSABI*)(const void*,uint32_t,void*);
    const auto nativeFieldIndex=reinterpret_cast<FieldFind>(exe.at(0x30bd000));
    const auto nativeFieldAddress=reinterpret_cast<FieldPtr>(exe.at(0x30bcac0));
    std::array<uint8_t,0xa0> metadata,metadataSaved,metadataExpected;
    std::array<uint32_t,16> fieldHashes,fieldOffsets,fieldCounts,typeHashes;
    std::array<uint8_t,16> fieldKinds,fieldGroups,fieldShapes;
    std::array<const void*,16> descriptors,descriptorHeaders;
    std::array<uint8_t,256> object,objectSaved,objectExpected;
    uint64_t selectors=0,selectorFatals=0,selectorWarnings=0,selectorStructs=0,selectorAliases=0;
    uint64_t fieldCalls=0;
    for(unsigned c=0;c<60000;++c) {
        const uint16_t n=c%17;
        Dirty(metadata.data(),metadata.size());Dirty(object.data(),object.size());
        for(unsigned i=0;i<16;++i) {
            fieldHashes[i]=uint32_t(Random()%65536);fieldOffsets[i]=uint32_t(Random());
            fieldCounts[i]=uint32_t(Random());typeHashes[i]=uint32_t(Random());
            fieldKinds[i]=uint8_t(Random()%16);fieldGroups[i]=uint8_t(Random()%5);fieldShapes[i]=uint8_t(Random());
            descriptors[i]=&descriptorHeaders[i];descriptorHeaders[i]=reinterpret_cast<void*>(Random());
        }
        Write(metadata.data()+0x18,n);Write(metadata.data()+0x58,fieldHashes.data());
        Write(metadata.data()+0x68,fieldKinds.data());Write(metadata.data()+0x70,fieldGroups.data());
        Write(metadata.data()+0x78,fieldShapes.data());Write(metadata.data()+0x80,fieldCounts.data());
        Write(metadata.data()+0x88,fieldOffsets.data());Write(metadata.data()+0x90,typeHashes.data());
        Write(metadata.data()+0x50,descriptors.data());
        uint32_t hash=uint32_t(Random());if(n && c&1)hash=fieldHashes[c%n];
        checks++;
        if(FieldIndex(metadata.data(),hash)!=nativeFieldIndex(metadata.data(),hash)) {std::printf("FAIL field index%u\n",c);return 1;}
        const uint32_t index=c%16;checks++;
        if(FieldAddress(metadata.data(),index,object.data())!=nativeFieldAddress(metadata.data(),index,object.data())) {std::printf("FAIL field address%u\n",c);return 1;}
        fieldCalls+=2;
        const uint32_t length=c%37;
        for(unsigned i=0;i<length;++i)text[i]=char(1+Random()%255);text[length]=0;
        Dirty(&reader,sizeof reader);
        const int32_t depth=c%89==0?64:c%23==0?-1:int32_t(c%15);
        Write(reader.b+0x144,depth);reader.b[0x140]=uint8_t(c&1);
        const size_t pathLength=c%301;
        std::memset(reader.b+0x948,'p',pathLength);reader.b[0x948+pathLength]=0;
        const char* name=c%7==0?reinterpret_cast<char*>(reader.b+0xb00):text.data();
        if(c%7==0){std::memcpy(reader.b+0xb00,text.data(),length+1);++selectorAliases;}
        if(depth==64)name=reinterpret_cast<const char*>(1); //native scope gate precedes hash/name reads
        const uint32_t nameHash=depth==64?0:nativeNameHash(name,length,0xedb88320);
        if(depth!=64 && NameHash(name,length)!=nameHash){std::printf("FAIL name hash%u\n",c);return 1;}
        if(n && c%3)fieldHashes[c%n]=nameHash;
        if(depth>0 && depth<64) {
            auto* parent=reader.b+int64_t(depth)*32+0x128;
            parent[0]=c%29==0?7:13;parent[1]=c%31==0?1:0;
            Write(parent+0x10,c%13==0?nullptr:object.data());Write(parent+0x18,metadata.data());
        }
        containers[0]={"unused",c%11==0?nullptr:object.data(),metadata.data(),nullptr};
        entries[0]={c%3?nameHash:~nameHash,0,&containers[0]};*registryCount=1;registryTable=entries.data();
        structResult=c%19==0?nullptr:metadata.data();selectorMutation=c%3;
        savedReader=reader;metadataSaved=metadata;objectSaved=object;
        fatal=false;fatalText.clear();notices.clear();
        if(!sigsetjmp(failureJump,1))nativeSelect(&reader,name,length);
        const bool expectedFatal=fatal;const auto expectedText=fatalText;const auto expectedNotices=notices;
        expectedReader=reader;metadataExpected=metadata;objectExpected=object;
        reader=savedReader;metadata=metadataSaved;object=objectSaved;
        fatal=false;fatalText.clear();notices.clear();
        if(!sigsetjmp(failureJump,1))Select(reader,name,length,*registryCount,registryTable,errors);
        checks+=6;
        if(std::memcmp(&reader,&expectedReader,sizeof reader) || metadata!=metadataExpected || object!=objectExpected ||
           fatal!=expectedFatal || fatalText!=expectedText || notices!=expectedNotices) {
            std::printf("FAIL select%u depth%d reader+%zx fatal%d/%d notices%zu/%zu\n",c,depth,
                Difference(reader.b,expectedReader.b,sizeof reader),fatal,expectedFatal,notices.size(),expectedNotices.size());return 1;
        }
        ++selectors;selectorFatals+=fatal;
        for(const auto& notice:notices) {selectorStructs+=notice.format=="struct";selectorWarnings+=notice.format.starts_with("No such");}
    }
    //Use the installed Scene descriptor, including all28 actual field hashes/names/offsets/types.
    const auto* sceneType=exe.at(0xa003090);
    const auto* sceneNames=Read<const char* const*>(sceneType+0x60);
    const uint16_t sceneFields=Read<uint16_t>(sceneType+0x18);
    const auto* sourceScene=static_cast<const uint8_t*>(installedSettings.sceneSelectorMetadata());
    for(const auto& [offset,stride]:{std::pair<uint32_t,uint32_t>{0x58,4},{0x68,1},{0x70,1},{0x80,4},{0x88,4}}) {
        if(std::memcmp(Read<const void*>(sourceScene+offset),Read<const void*>(sceneType+offset),uint64_t(sceneFields)*stride)) {
            std::printf("FAIL installed Scene rebased table%x\n",offset);return 1;
        }
    }
    //The common DDL owner now retains names/key-kind/descriptors as well as
    //the original scalar selectors. Compare their source content and ownership.
    for(uint32_t offset:{0u,0x30u,0x38u,0x40u}) {
        const char* actual=Read<const char*>(sourceScene+offset);
        const char* original=Read<const char*>(sceneType+offset);
        if(bool(actual)!=bool(original) || (actual && (actual==original || std::strcmp(actual,original)))) {
            std::puts("FAIL installed Scene owned declaration string");return 1;
        }
    }
    for(const auto [offset,stride]:{std::pair<uint32_t,uint32_t>{0x50,8},{0x78,1}}) {
        const void* actual=Read<const void*>(sourceScene+offset);
        const void* original=Read<const void*>(sceneType+offset);
        if(bool(actual)!=bool(original) || (actual && (actual==original || std::memcmp(actual,original,uint64_t(sceneFields)*stride)))) {
            std::puts("FAIL installed Scene owned auxiliary table");return 1;
        }
    }
    const auto* ownedNames=Read<const char* const*>(sourceScene+0x60);
    for(uint32_t i=0;i<sceneFields;++i)if(ownedNames[i]==sceneNames[i] || std::strcmp(ownedNames[i],sceneNames[i])) {
        std::puts("FAIL installed Scene owned field name");return 1;
    }
    uint64_t installedSceneSelectors=0;
    for(unsigned c=0;c<sceneFields;++c) {
        InitializeReader(reader,"",0,nullptr,0,nullptr);
        containers[0]={"Scene",&scene,const_cast<uint8_t*>(sceneType),nullptr};
        entries[0]={NameHash("Scene",5),0,&containers[0]};*registryCount=1;registryTable=entries.data();selectorMutation=0;
        const char* name=sceneNames[c];const uint32_t length=uint32_t(std::strlen(name));
        for(unsigned depth=0;depth<2;++depth) {
            const char* selectedName=depth?name:"Scene";const uint32_t selectedLength=depth?length:5;
            savedReader=reader;fatal=false;fatalText.clear();notices.clear();
            if(!sigsetjmp(failureJump,1))nativeSelect(&reader,selectedName,selectedLength);
            const bool expectedFatal=fatal;const auto expectedText=fatalText;const auto expectedNotices=notices;expectedReader=reader;
            reader=savedReader;fatal=false;fatalText.clear();notices.clear();
            if(!sigsetjmp(failureJump,1))Select(reader,selectedName,selectedLength,*registryCount,registryTable,errors);
            checks+=4;
            if(std::memcmp(&reader,&expectedReader,sizeof reader) || fatal!=expectedFatal || fatalText!=expectedText || notices!=expectedNotices || fatal) {std::printf("FAIL installed Scene select%u depth%u\n",c,depth);return 1;}
            ++installedSceneSelectors;
        }
        const uint32_t hash=NameHash(name,length);
        if(FieldIndex(sceneType,hash)!=int32_t(c) || FieldAddress(sceneType,c,&scene)!=Read<void*>(reader.b+0x148+32+0x10)) {std::printf("FAIL installed Scene field%u\n",c);return 1;}
        checks+=2;
    }
    //Restore the actual registry query; no selected type answers are substituted for this proof.
    std::memcpy(exe.at(0x30bc390),originalStructCode.data(),originalStructCode.size());
    using TypeCall=void*(MSABI*)(const void*,uint32_t);
    const auto nativeType=reinterpret_cast<TypeCall>(exe.at(0x30bc390));
    auto* typeRegistry=exe.at(0xc14e4b0);
    std::array<uint8_t,0x30> typeRegistrySaved,typeRegistryExpected;
    std::array<uint32_t,64> typeKeys,typeKeysSaved,typeKeysExpected;
    std::array<uint8_t,0x820> typeRows,typeRowsSaved,typeRowsExpected;
    uint64_t typeQueries=0,typeHits=0,typeDivisions=0,typeGates=0;
    for(unsigned c=0;c<60000;++c) {
        Dirty(typeRegistry,typeRegistrySaved.size());typeKeys.fill(0);Dirty(typeRows.data(),typeRows.size());
        const uint32_t capacity=c%53==0?0:2+c%63;
        const uint32_t stride=(c%5)*8;
        if(capacity) {
            for(unsigned i=0;i<capacity/2;++i) {
                const uint32_t key=uint32_t(Random())|1;
                const uint64_t product=uint64_t(key)*0x9e3779b1;
                uint32_t slot=(uint32_t(product)^uint32_t(product>>32))%capacity;
                while(typeKeys[slot] && typeKeys[slot]!=key)slot=(slot+1)%capacity;
                typeKeys[slot]=key;
                Write<void*>(typeRows.data()+slot*stride,c%13==0?nullptr:metadata.data());
            }
        }
        uint32_t hash=uint32_t(Random());
        if(capacity && c&1)hash=typeKeys[c%capacity];
        const uint8_t ready=c%17==0?0:uint8_t(1+Random()%255);
        const auto* keys=c%19==0?nullptr:typeKeys.data();
        if(c%29==0)hash=0;
        typeRegistry[2]=ready;Write(typeRegistry+0x10,keys);Write(typeRegistry+0x18,typeRows.data());
        Write(typeRegistry+0x24,capacity);Write(typeRegistry+0x2c,stride);
        Dirty(&reader,sizeof reader);savedReader=reader;
        std::memcpy(typeRegistrySaved.data(),typeRegistry,typeRegistrySaved.size());typeKeysSaved=typeKeys;typeRowsSaved=typeRows;
        divisionFault=0;void* expected=nullptr;
        if(!sigsetjmp(failureJump,1))expected=nativeType(reinterpret_cast<void*>(1),hash); //native ignores RCX, uses real global
        const bool expectedFault=divisionFault;expectedReader=reader;
        std::memcpy(typeRegistryExpected.data(),typeRegistry,typeRegistryExpected.size());typeKeysExpected=typeKeys;typeRowsExpected=typeRows;
        reader=savedReader;std::memcpy(typeRegistry,typeRegistrySaved.data(),typeRegistrySaved.size());typeKeys=typeKeysSaved;typeRows=typeRowsSaved;
        divisionFault=0;void* got=nullptr;
        if(!sigsetjmp(failureJump,1))got=LookupStruct(typeRegistry,hash,reader,errors);
        checks+=6;
        if(got!=expected || bool(divisionFault)!=expectedFault || std::memcmp(&reader,&expectedReader,sizeof reader) ||
           std::memcmp(typeRegistry,typeRegistryExpected.data(),typeRegistryExpected.size()) || typeKeys!=typeKeysExpected || typeRows!=typeRowsExpected) {
            std::printf("FAIL type query%u hash%x capacity%u result%p/%p fault%d/%d\n",c,hash,capacity,got,expected,int(divisionFault),expectedFault);return 1;
        }
        ++typeQueries;typeHits+=got!=nullptr;typeDivisions+=divisionFault;typeGates+=!ready || !hash || !keys;
    }
    using RegisterCall=void(MSABI*)(Container*);
    const auto nativeRegister=reinterpret_cast<RegisterCall>(exe.at(0x3154750));
    auto*& containerHead=exe.ref<Container*>(0xc1c3d68);
    auto* containerGlobals=exe.at(0xc1c3d40);
    std::array<uint8_t,0x50> registrationSaved,registrationExpected;
    uint64_t registrations=0,registrationGates=0,registrationAliases=0;
    for(unsigned c=0;c<60000;++c) {
        Dirty(containers.data(),sizeof containers);Dirty(containerGlobals,registrationSaved.size());
        const uint8_t enabled=c%11==0?0:uint8_t(1+Random()%255);
        const uint8_t initialized=c%17==0?uint8_t(1+Random()%255):0;
        exe.ref<uint8_t>(0xa022340)=enabled;exe.ref<uint8_t>(0xc1b3d58)=initialized;
        *registryCount=c%19==0?INT32_MAX:int32_t(Random());containerHead=&containers[c%64];
        Container* node=c%3==0?reinterpret_cast<Container*>(exe.at(0xc1c3d48)):
            c%3==1?reinterpret_cast<Container*>(exe.at(0xc1c3d50)):&containers[(c+1)%64];
        if(!enabled || initialized)node=reinterpret_cast<Container*>(1);
        containerSaved=containers;
        std::memcpy(registrationSaved.data(),containerGlobals,registrationSaved.size());
        nativeRegister(node);containerExpected=containers;
        std::memcpy(registrationExpected.data(),containerGlobals,registrationExpected.size());
        containers=containerSaved;std::memcpy(containerGlobals,registrationSaved.data(),registrationSaved.size());
        RegisterContainer(node,enabled,initialized,*registryCount,containerHead);checks+=2;
        if(std::memcmp(containers.data(),containerExpected.data(),sizeof containers) ||
           std::memcmp(containerGlobals,registrationExpected.data(),registrationExpected.size())) {std::printf("FAIL container registration%u\n",c);return 1;}
        ++registrations;registrationGates+=!enabled || initialized;registrationAliases+=enabled && !initialized && c%3<2;
    }
    using SkipCall=void(MSABI*)(Reader*);
    const auto nativeSkip=reinterpret_cast<SkipCall>(exe.at(0x3153af0));
    constexpr const char* skippedFilters[]={"?game Scene {", "?!game ?final ActorMax", "?i30 ?!other Scene", "?23 X", "?\"bad\" X", "?!23 X",
        "?!\"bad\" X", "?!!game X", "?? X", "? X", "?! X", "?game ?!i30 ?prod Scene", "Scene {", "", "?" "?!game", "?game ?", "?game ?!", "%file settings.cfg\n?game Scene"};
    uint64_t skipCalls=0,skipFatals=0,skipGates=0;
    for(unsigned c=0;c<60000;++c) {
        const auto* input=skippedFilters[c%std::size(skippedFilters)];const size_t n=std::strlen(input);
        std::memcpy(text.data(),input,n);std::memset(text.data()+n,0,text.size()-n);Prepare(text.data(),n);
        nativeLex(&reader,reader.b+0x118);
        reader.b[0x140]=c%3==0?0:uint8_t(1+Random()%255);
        Write<uint32_t>(reader.b+0xd48,c%5==0?uint32_t(Random())|1:0);
        const bool gated=!reader.b[0x140] && !Read<uint32_t>(reader.b+0xd48);
        if(gated) {Write(reader.b,reinterpret_cast<const char*>(1));Write(reader.b+8,reinterpret_cast<const char*>(1));}
        savedReader=reader;savedToken=token;fatal=false;fatalText.clear();
        if(!sigsetjmp(failureJump,1))nativeSkip(&reader);
        const bool expectedFatal=fatal;const auto expectedText=fatalText;expectedReader=reader;expectedToken=token;
        reader=savedReader;token=savedToken;fatal=false;fatalText.clear();
        if(!sigsetjmp(failureJump,1))SkipFilters(reader,errors);
        Equal(false,false,c,"skipped-filters");checks+=2;
        if(fatal!=expectedFatal || fatalText!=expectedText) {std::printf("FAIL skipped-filter fatal%u\n",c);return 1;}
        ++skipCalls;skipFatals+=fatal;skipGates+=gated;
    }
    using MapCtorCall=HashMap*(MSABI*)(HashMap*);
    using MapSetupCall=bool(MSABI*)(HashMap*,void*,uint64_t,uint64_t);
    using MapSlotCall=int32_t(MSABI*)(const HashMap*,uint32_t);
    using MapInsertCall=void*(MSABI*)(HashMap*,uint32_t);
    const auto nativeMapCtor=reinterpret_cast<MapCtorCall>(exe.at(0x3093290));
    const auto nativeMapSetup=reinterpret_cast<MapSetupCall>(exe.at(0x3095330));
    const auto nativeMapSlot=reinterpret_cast<MapSlotCall>(exe.at(0x3093cf0));
    const auto nativeMapInsert=reinterpret_cast<MapInsertCall>(exe.at(0x3093350));
    std::array<uint8_t,12> originalAllocateHeap,originalFreeHeap;
    std::memcpy(originalAllocateHeap.data(),exe.at(0x312bd60),originalAllocateHeap.size());
    std::memcpy(originalFreeHeap.data(),exe.at(0x312c2f0),originalFreeHeap.size());
    exe.patch_jump(0x312bd60,reinterpret_cast<void*>(&NativeMapAllocate));
    exe.patch_jump(0x312c2f0,reinterpret_cast<void*>(&NativeMapFree));
    HashMap map,mapSaved,mapExpected;
    std::array<uint8_t,8192> mapStorage,mapStorageSaved,mapStorageExpected,growthSaved,growthExpected;
    uint64_t mapConstructors=0,mapSetups=0,mapSlots=0,mapInserts=0,mapFaults=0,mapAllocations=0,mapFrees=0;
    for(unsigned c=0;c<60000;++c) {
        Dirty(&map,sizeof map);mapSaved=map;
        auto* want=nativeMapCtor(&map);mapExpected=map;map=mapSaved;
        auto* got=ConstructMap(map);checks+=2;
        if(got!=want || std::memcmp(&map,&mapExpected,sizeof map)) {std::printf("FAIL map constructor%u\n",c);return 1;}
        ++mapConstructors;
        Dirty(&map,sizeof map);Dirty(mapStorage.data(),mapStorage.size());mapSaved=map;mapStorageSaved=mapStorage;
        uint64_t stride=c%33;
        uint64_t bytes=(stride+4)*(c%66)+(Random()%(stride+4));
        if(c%29==0) {stride=UINT64_MAX-3;bytes=Random();}
        else if(c%17==0) {stride=UINT64_C(1)<<34;bytes=(stride+4)*3;}
        void* storage=stride+4 && (uint32_t(bytes/(stride+4))&0xfffffffe)>=8?mapStorage.data()+128:reinterpret_cast<void*>(1);
        divisionFault=0;bool expectedSetup=false;
        if(!sigsetjmp(failureJump,1))expectedSetup=nativeMapSetup(&map,storage,bytes,stride);
        const bool expectedFault=divisionFault;mapExpected=map;mapStorageExpected=mapStorage;
        map=mapSaved;mapStorage=mapStorageSaved;divisionFault=0;bool actualSetup=false;
        if(!sigsetjmp(failureJump,1))actualSetup=SetupMap(map,storage,bytes,stride,reader,errors);
        checks+=4;
        if(actualSetup!=expectedSetup || bool(divisionFault)!=expectedFault || std::memcmp(&map,&mapExpected,sizeof map) || mapStorage!=mapStorageExpected) {
            std::printf("FAIL map setup%u stride%llu bytes%llu\n",c,(unsigned long long)stride,(unsigned long long)bytes);return 1;
        }
        ++mapSetups;mapFaults+=divisionFault;

        Dirty(&map,sizeof map);Dirty(mapStorage.data(),mapStorage.size());
        const uint32_t capacity=c%31+2;
        Write(map.b,mapStorage.data()+128);Write(map.b+0x14,capacity);
        uint32_t hash=uint32_t(Random())|1;
        for(uint32_t i=0;i<capacity;++i)Write<uint32_t>(mapStorage.data()+128+i*4,c%7==0?uint32_t(Random())|1:c%5==0?hash:c%3==0?0:uint32_t(Random()));
        if(c%19==0)Write<uint32_t>(map.b+0x14,0);
        mapSaved=map;mapStorageSaved=mapStorage;divisionFault=0;int32_t expectedSlot=-2;
        if(!sigsetjmp(failureJump,1))expectedSlot=nativeMapSlot(&map,hash);
        const bool expectedSlotFault=divisionFault;mapExpected=map;mapStorageExpected=mapStorage;
        map=mapSaved;mapStorage=mapStorageSaved;divisionFault=0;int32_t actualSlot=-2;
        if(!sigsetjmp(failureJump,1))actualSlot=MapSlot(map,hash,reader,errors);
        checks+=4;
        if(actualSlot!=expectedSlot || bool(divisionFault)!=expectedSlotFault || std::memcmp(&map,&mapExpected,sizeof map) || mapStorage!=mapStorageExpected) {
            std::printf("FAIL map slot%u result%d/%d\n",c,actualSlot,expectedSlot);return 1;
        }
        ++mapSlots;mapFaults+=divisionFault;

        Dirty(&map,sizeof map);Dirty(mapStorage.data(),mapStorage.size());Dirty(growthStorage.data(),growthStorage.size());
        const uint32_t count=c%(capacity+1),rowStride=c&1?8:16;
        Write(map.b,mapStorage.data()+128);Write(map.b+8,mapStorage.data()+1024);
        Write(map.b+0x10,count);Write(map.b+0x14,capacity);Write(map.b+0x1c,rowStride);
        Write(map.b+0x20,static_cast<const char*>("settings-map-oracle"));
        Write(map.b+0x28,c%3?nullptr:reinterpret_cast<void*>(1));
        for(uint32_t i=0;i<capacity;++i)Write<uint32_t>(mapStorage.data()+128+i*4,i<count?uint32_t(Random())|1:0);
        hash=c%11==0?0:uint32_t(Random())|1;
        if(c%13==0)Write<void*>(map.b,nullptr);
        if(c%23==0 && count)hash=Read<uint32_t>(mapStorage.data()+128+(c%count)*4);
        growingMap=&map;mapMutation=c%5;allocationFails=c%7==0;
        mapSaved=map;mapStorageSaved=mapStorage;growthSaved=growthStorage;
        mapCalls.clear();void* expectedInsert=nativeMapInsert(&map,hash);
        const auto expectedMapCalls=mapCalls;mapExpected=map;mapStorageExpected=mapStorage;growthExpected=growthStorage;
        map=mapSaved;mapStorage=mapStorageSaved;growthStorage=growthSaved;mapCalls.clear();
        void* actualInsert=InsertMap(map,hash,reader,mapServices);checks+=5;
        if(actualInsert!=expectedInsert || std::memcmp(&map,&mapExpected,sizeof map) || mapStorage!=mapStorageExpected ||
           growthStorage!=growthExpected || mapCalls!=expectedMapCalls) {
            std::printf("FAIL map insert%u capacity%u count%u map+%zx mutation%u calls%zu/%zu result%p/%p\n",
                c,capacity,count,Difference(map.b,mapExpected.b,sizeof map.b),mapMutation,mapCalls.size(),expectedMapCalls.size(),actualInsert,expectedInsert);return 1;
        }
        ++mapInserts;for(const auto& call:mapCalls) {mapAllocations+=call.kind==0;mapFrees+=call.kind==1;}
    }
    using TypeRegisterCall=void(MSABI*)(void*,void*);
    const auto nativeTypeRegister=reinterpret_cast<TypeRegisterCall>(exe.at(0x30bc4c0));
    auto& nativeRegistry=*reinterpret_cast<TypeRegistry*>(exe.at(0xc14e4b0));
    auto* registryStorage=exe.at(0xc14e4f0);
    TypeRegistry registrySaved,registryExpected;
    std::vector<uint8_t> registryStorageSaved(0x4b000),registryStorageExpected(0x4b000);
    std::array<uint8_t,0x20> registeredType;
    uint64_t typeRegistrations=0,typeInitializations=0;
    for(unsigned c=0;c<2000;++c) {
        Dirty(&nativeRegistry,sizeof nativeRegistry);Dirty(registryStorage,0x4b000);Dirty(registeredType.data(),registeredType.size());
        nativeRegistry.b[2]=c%3?uint8_t(1+Random()%255):0;
        auto& existingMap=*reinterpret_cast<HashMap*>(nativeRegistry.b+0x10);
        if(nativeRegistry.b[2]) {
            SetupMap(existingMap,registryStorage,384,8,reader,errors);
            Write(existingMap.b+0x20,static_cast<const char*>("settings-types-oracle"));
        }
        const bool first=!nativeRegistry.b[2];
        Write<uint32_t>(registeredType.data()+8,c%11==0?0:uint32_t(Random())|1);
        void* registeredMetadata=c%7==0?const_cast<uint8_t*>(sceneType):c%13==0?nativeRegistry.b+8:registeredType.data();
        registrySaved=nativeRegistry;std::memcpy(registryStorageSaved.data(),registryStorage,0x4b000);
        mapCalls.clear();nativeTypeRegister(reinterpret_cast<void*>(1),registeredMetadata);
        registryExpected=nativeRegistry;std::memcpy(registryStorageExpected.data(),registryStorage,0x4b000);
        const auto expectedMapCalls=mapCalls;
        nativeRegistry=registrySaved;std::memcpy(registryStorage,registryStorageSaved.data(),0x4b000);mapCalls.clear();
        RegisterStruct(nativeRegistry,registryStorage,registeredMetadata,reader,mapServices);checks+=3;
        if(std::memcmp(&nativeRegistry,&registryExpected,sizeof nativeRegistry) ||
           std::memcmp(registryStorage,registryStorageExpected.data(),0x4b000) || mapCalls!=expectedMapCalls) {
            std::printf("FAIL type registration%u registry+%zx storage+%zx\n",c,
                Difference(nativeRegistry.b,registryExpected.b,sizeof nativeRegistry.b),
                Difference(registryStorage,registryStorageExpected.data(),0x4b000));return 1;
        }
        ++typeRegistrations;typeInitializations+=first;
    }
    using SystemCallFn=void(MSABI*)();
    const auto nativeSystem=reinterpret_cast<SystemCallFn>(exe.at(0x31543f0));
    originalSort=reinterpret_cast<RawSort>(exe.at(0x307f6a0));sortContext=exe.at(0x307f690);
    containerCompare=exe.at(0x3153fe0);profileCompare=exe.at(0x3153ff0);
    originalSceneDefaults=reinterpret_cast<SceneDefaults>(exe.at(0x2ff7500));sceneResetCallback=exe.at(0x2ff7460);
    std::array<uint8_t,12> sortWrapper;
    std::memcpy(sortWrapper.data(),exe.at(0x3080580),sortWrapper.size());
    std::array<uint8_t,12> originalHeapInitialize;
    std::memcpy(originalHeapInitialize.data(),exe.at(0x312cc30),originalHeapInitialize.size());
    exe.patch_jump(0x312cc30,reinterpret_cast<void*>(&NativeSystemHeap));
    exe.patch_jump(0x312bd60,reinterpret_cast<void*>(&NativeSystemAllocate));
    exe.patch_jump(0x3080580,reinterpret_cast<void*>(&NativeSystemSort));
    exe.patch_jump(0x2ff7460,reinterpret_cast<void*>(&NativeSystemSceneReset));
    auto* systemGlobals=exe.at(0xc1b3800);
    std::vector<uint8_t> systemGlobalsSaved(0x11080),systemGlobalsExpected(0x11080);
    std::array<Container,32> systemNodes,systemNodesSaved,systemNodesExpected;
    std::array<std::array<uint8_t,0x110>,32> systemMetadata,systemMetadataSaved,systemMetadataExpected;
    std::array<SceneSettings,32> systemObjects,systemObjectsSaved,systemObjectsExpected;
    std::array<ContainerEntry,32> systemTableSaved,systemTableExpected,alternateSaved,alternateExpected;
    SystemState systemState{exe.ref<uint8_t>(0xc1b3d58),exe.at(0xc1b3870),exe.at(0xc1b3d60),
        *registryCount,containerHead,const_cast<ContainerEntry*&>(registryTable),
        exe.ref<int32_t>(0xc1c3f78),reinterpret_cast<uint32_t*>(exe.at(0xc1c3f80))};
    initializingSystem=&systemState;
    constexpr const char* containerNames[]={"Scene","Actors","Audio","Scene", "",nullptr,"aBc","ABC","\x80\xff"};
    uint64_t systemInitializations=0,systemGates=0,systemCustomCalls=0,systemDefaultCalls=0,systemMutations=0;
    for(unsigned c=0;c<20000;++c) {
        Dirty(systemGlobals,systemGlobalsSaved.size());Dirty(systemNodes.data(),sizeof systemNodes);
        Dirty(systemMetadata.data(),sizeof systemMetadata);Dirty(systemObjects.data(),sizeof systemObjects);
        Dirty(systemTable.data(),sizeof systemTable);Dirty(alternateSystemTable.data(),sizeof alternateSystemTable);
        systemState.containerCount=c%13==0?-2:int32_t(c%17);
        systemState.profileCount=c%29==0?-3:int32_t(c%32);
        systemState.containers=systemNodes.data();systemState.table=alternateSystemTable.data();
        for(unsigned i=0;i<systemNodes.size();++i) {
            systemNodes[i]={containerNames[(c+i)%std::size(containerNames)],&systemObjects[i],systemMetadata[i].data(),
                i+1<systemNodes.size()?&systemNodes[i+1]:nullptr};
            Write(systemMetadata[i].data()+0x100,(c+i)%3==0?reinterpret_cast<void*>(&NativeSystemInitialize):nullptr);
            Write(systemMetadata[i].data()+0xd8,reinterpret_cast<void*>(&NativeSystemReset));
            if((c+i)%7==0)systemNodes[i].metadata=const_cast<uint8_t*>(sceneType);
            alternateSystemTable[i].container=&systemNodes[(i+c)%systemNodes.size()];
            systemState.profiles[i]=c%5==0?0:uint32_t(Random());
        }
        systemMutation=c%6;systemCallbacks=0;systemCalls.clear();
        systemNodesSaved=systemNodes;systemMetadataSaved=systemMetadata;systemObjectsSaved=systemObjects;
        systemTableSaved=systemTable;alternateSaved=alternateSystemTable;
        std::memcpy(systemGlobalsSaved.data(),systemGlobals,systemGlobalsSaved.size());
        originalSystemSorting=true;nativeSystem();
        const auto expectedSystemCalls=systemCalls;
        systemNodesExpected=systemNodes;systemMetadataExpected=systemMetadata;systemObjectsExpected=systemObjects;
        systemTableExpected=systemTable;alternateExpected=alternateSystemTable;
        std::memcpy(systemGlobalsExpected.data(),systemGlobals,systemGlobalsExpected.size());
        systemNodes=systemNodesSaved;systemMetadata=systemMetadataSaved;systemObjects=systemObjectsSaved;
        systemTable=systemTableSaved;alternateSystemTable=alternateSaved;
        std::memcpy(systemGlobals,systemGlobalsSaved.data(),systemGlobalsSaved.size());
        systemCallbacks=0;systemCalls.clear();originalSystemSorting=false;InitializeSystem(systemState,systemServices);checks+=7;
        if(systemCalls!=expectedSystemCalls || systemMetadata!=systemMetadataExpected ||
           std::memcmp(systemObjects.data(),systemObjectsExpected.data(),sizeof systemObjects) ||
           std::memcmp(systemNodes.data(),systemNodesExpected.data(),sizeof systemNodes) ||
           std::memcmp(systemTable.data(),systemTableExpected.data(),sizeof systemTable) ||
           std::memcmp(alternateSystemTable.data(),alternateExpected.data(),sizeof alternateSystemTable) ||
           std::memcmp(systemGlobals,systemGlobalsExpected.data(),systemGlobalsSaved.size())) {
            std::printf("FAIL settings system%u mutation%u services%zu/%zu globals+%zx objects+%zx table+%zx\n",
                c,systemMutation,systemCalls.size(),expectedSystemCalls.size(),
                Difference(systemGlobals,systemGlobalsExpected.data(),systemGlobalsSaved.size()),
                Difference(reinterpret_cast<const uint8_t*>(systemObjects.data()),reinterpret_cast<const uint8_t*>(systemObjectsExpected.data()),sizeof systemObjects),
                Difference(reinterpret_cast<const uint8_t*>(systemTable.data()),reinterpret_cast<const uint8_t*>(systemTableExpected.data()),sizeof systemTable));return 1;
        }
        ++systemInitializations;systemGates+=systemCallbacks==0;systemMutations+=systemMutation && systemCallbacks;
        for(const auto& call:systemCalls) {systemCustomCalls+=call.kind==4;systemDefaultCalls+=call.kind==5;}
    }
    //Direct full3080580 original wrapper, including its no-read count gate and unchanged307f6a0.
    std::memcpy(exe.at(0x3080580),sortWrapper.data(),sortWrapper.size());
    using SortCall=void(MSABI*)(void*,int64_t,uint64_t,const void*);
    const auto nativeHashSort=reinterpret_cast<SortCall>(exe.at(0x3080580));
    std::array<uint8_t,8320> sortBytes,sortSaved,sortExpected;
    uint64_t hashSorts=0,sortGates=0,sortEntries=0,sortUnaligned=0;
    for(unsigned c=0;c<100000;++c) {
        Dirty(sortBytes.data(),sortBytes.size());
        const SortKey key=c&1?SortKey::Container:SortKey::Profile;
        const uint64_t stride=key==SortKey::Container?16:4;
        int64_t count=int64_t(c%513);
        if(c%23==0)count=-int64_t(c%5)-1;
        if(c%29==0)count=0;
        auto* base=sortBytes.data()+64+(c%4);
        for(int64_t i=0;i<count;++i) {
            uint32_t hash;
            switch(c%7) {
                case 0:hash=uint32_t(Random());break;
                case 1:hash=0;break;
                case 2:hash=uint32_t(Random()%3);break;
                case 3:hash=uint32_t(i);break;
                case 4:hash=uint32_t(count-i);break;
                case 5:hash=i&1?UINT32_MAX:1;break;
                default:hash=uint32_t(Random())&0x80000007;break;
            }
            Write(base+uint64_t(i)*stride,hash);
        }
        void* data=count>0?base:reinterpret_cast<void*>(1);
        const void* compare[2]={key==SortKey::Container?containerCompare:profileCompare,nullptr};
        sortSaved=sortBytes;nativeHashSort(data,count,stride,compare);sortExpected=sortBytes;
        sortBytes=sortSaved;SortHashes(data,count,key);++checks;
        if(sortBytes!=sortExpected) {
            std::printf("FAIL settings sort%u count%lld stride%llu alignment%u byte+%zx\n",c,(long long)count,
                (unsigned long long)stride,c%4,Difference(sortBytes.data(),sortExpected.data(),sortBytes.size()));return 1;
        }
        ++hashSorts;sortGates+=count<=0;sortEntries+=count>0?uint64_t(count):0;sortUnaligned+=count>0 && c%4;
    }
    using StatementFn=void(MSABI*)(Reader*);
    const auto nativeStatement=reinterpret_cast<StatementFn>(exe.at(0x3151dc0));
    const auto nativeParseAll=reinterpret_cast<StatementFn>(exe.at(0x314ec40));
    std::array<uint8_t,12> originalExpressionCode;
    std::memcpy(originalExpressionCode.data(),exe.at(0x3152290),originalExpressionCode.size());
    std::array<uint8_t,12> originalAssignmentCode;
    std::memcpy(originalAssignmentCode.data(),exe.at(0x31525b0),originalAssignmentCode.size());
    exe.patch_jump(0x3152290,reinterpret_cast<void*>(&NativeStatementSelect));
    exe.patch_jump(0x31525b0,reinterpret_cast<void*>(&NativeStatementAssignment));
    exe.patch_jump(0x3131670,reinterpret_cast<void*>(&NativeAliasAllocate));
    //Real3154650 profile predicates read the same actual sorted native global table.
    statementProfileCount=reinterpret_cast<int32_t*>(exe.at(0xc1c3f78));
    statementProfiles=reinterpret_cast<uint32_t*>(exe.at(0xc1c3f80));
    profiles={ProfileHash("game",4),ProfileHash("final",5),ProfileHash("i30",3)};
    std::sort(profiles.begin(),profiles.end());*statementProfileCount=int32_t(profiles.size());
    std::memcpy(statementProfiles,profiles.data(),profiles.size()*4);
    constexpr const char* statements[]={
        "Root = 1", "?game Root = 1", "?!game Root = 1", "?missing Root = 1",
        "?missing ?!final ?game Root = 1", "?game ?final Root { Field = 1 Other = 2 }",
        "Root { Field = 1 Inner { Leaf = 2 } Other = 3 }", "--foo Root.Field = 1",
        "--FOO ?game Root { Field = 1 }", "?missing --foo ?!final Root = 1",
        "--foo Root { --bar Field = 1 }", "Root { ?missing Field = 1 ?game Other = 2 }",
        "?", "?!", "?+ Root = 1", "--", "--+", "?missing ?!+ Root = 1",
        "--foo ?+ Root = 1", "--foo Root = 1 --foo Other = 2", "", "Root { }",
        "Root.A.B = 1 Other.X = 2", "--foo Root { Field = 1 } --FOO Other = 2",
        "?GAME ?Final Root = 1", "?missing ?+ Root = 1", "--foo ?!+ Root = 1",
        "Root { ?game Child { Leaf = 1 } ?missing Other = 2 }"
    };
    HashMap aliasMap,aliasMapSaved,aliasMapExpected;
    alignas(8) std::array<uint8_t,384> aliasMapStorage,aliasMapStorageSaved,aliasMapStorageExpected;
    alignas(8) std::array<uint8_t,160> oldAliases,oldAliasesSaved,oldAliasesExpected;
    decltype(aliasHeap) aliasHeapSaved,aliasHeapExpected;
    uint64_t statementRoots=0,statementScopes=0,statementAssignments=0,statementFatals=0,
        statementAliasCalls=0,statementAliasMutations=0,statementExistingAliases=0;
    for(unsigned c=0;c<40000;++c) {
        const char* input=statements[c%std::size(statements)];
        Dirty(&reader,sizeof reader);InitializeReader(reader,input,std::strlen(input),"statement.cfg",0,nullptr);
        Write<int32_t>(reader.b+0x144,int32_t(c%4));
        for(unsigned i=0;i<64;++i)Write<int32_t>(reader.b+uint64_t(i)*32+0x150,0);
        std::strcpy(reinterpret_cast<char*>(reader.b+0x948),c%3?"Scene":"");
        reader.b[0x140]=c%5==0?uint8_t(0x80):c%5==1?1:0;
        Write<uint32_t>(reader.b+0xd48,c%7==0?0x11223344:0);
        Write(reader.b+0xd50,input);
        Dirty(aliasMapStorage.data(),aliasMapStorage.size());Dirty(oldAliases.data(),oldAliases.size());
        Dirty(aliasHeap.data(),aliasHeap.size());Dirty(&aliasMap,sizeof aliasMap);
        SetupMap(aliasMap,aliasMapStorage.data(),192,8,reader,errors);
        Write<void*>(aliasMap.b+0x28,nullptr); //No map growth service answer is supplied by this fixture.
        if(c%4) {
            constexpr uint32_t existingKeys[]={0x11223344,0xf2638320};
            for(unsigned i=0;i<std::size(existingKeys);++i) {
                auto* old=oldAliases.data()+i*80;
                Write(old+0x20,c%3==0?old+40:nullptr);Write<void*>(old+0x48,nullptr);
                void* slot=InsertMap(aliasMap,existingKeys[i],reader,mapServices);
                Write(slot,old);
            }
            //Include the actual foo hash, allowing two statements to append retained alias chains.
            void* slot=InsertMap(aliasMap,ProfileHash("foo",3),reader,mapServices);
            Write(slot,oldAliases.data());
        }
        Write(reader.b+0xd60,c%13==0?nullptr:&aliasMap);
        Write<void*>(reader.b+0xd58,c%17==0?nullptr:aliasHeap.data()+8000);
        statementMutation=c%9;
        savedReader=reader;aliasMapSaved=aliasMap;aliasMapStorageSaved=aliasMapStorage;
        aliasHeapSaved=aliasHeap;oldAliasesSaved=oldAliases;
        statementCalls.clear();aliasUsed=0;aliasAllocations=0;fatal=false;fatalText.clear();divisionFault=0;
        const bool all=(c/std::size(statements))&1;
        if(!sigsetjmp(failureJump,1)) {
            if(all)nativeParseAll(&reader);else nativeStatement(&reader);
        }
        expectedReader=reader;aliasMapExpected=aliasMap;aliasMapStorageExpected=aliasMapStorage;
        aliasHeapExpected=aliasHeap;oldAliasesExpected=oldAliases;
        const auto expectedCalls=statementCalls;const bool expectedFatal=fatal;
        const auto expectedFatalText=fatalText;const auto expectedUsed=aliasUsed;
        reader=savedReader;aliasMap=aliasMapSaved;aliasMapStorage=aliasMapStorageSaved;
        aliasHeap=aliasHeapSaved;oldAliases=oldAliasesSaved;
        statementCalls.clear();aliasUsed=0;aliasAllocations=0;fatal=false;fatalText.clear();divisionFault=0;
        if(!sigsetjmp(failureJump,1)) {
            if(all)ParseAll(reader,statementServices);else ParseStatement(reader,statementServices);
        }
        checks+=8;
        if(fatal!=expectedFatal || fatalText!=expectedFatalText || std::memcmp(&reader,&expectedReader,sizeof reader) ||
           std::memcmp(&aliasMap,&aliasMapExpected,sizeof aliasMap) || aliasMapStorage!=aliasMapStorageExpected ||
           aliasHeap!=aliasHeapExpected || oldAliases!=oldAliasesExpected || statementCalls!=expectedCalls || aliasUsed!=expectedUsed) {
            std::printf("FAIL statement%u all%d mutation%u fatal%d/%d reader+%zx heap+%zx map+%zx old+%zx calls%zu/%zu used%zu/%zu\n",
                c,all,statementMutation,fatal,expectedFatal,Difference(reader.b,expectedReader.b,sizeof reader.b),
                Difference(aliasHeap.data(),aliasHeapExpected.data(),aliasHeap.size()),
                Difference(aliasMapStorage.data(),aliasMapStorageExpected.data(),aliasMapStorage.size()),
                Difference(oldAliases.data(),oldAliasesExpected.data(),oldAliases.size()),
                statementCalls.size(),expectedCalls.size(),aliasUsed,expectedUsed);return 1;
        }
        ++statementRoots;statementFatals+=fatal;statementAliasCalls+=aliasAllocations;
        statementAliasMutations+=aliasAllocations && statementMutation;statementExistingAliases+=c%4!=0;
        for(const auto& call:statementCalls) {statementScopes+=call.kind==0;statementAssignments+=call.kind==1;}
    }
    using TokenHashFn=uint32_t(MSABI*)(const Token*);
    const auto nativeTokenHash=reinterpret_cast<TokenHashFn>(exe.at(0x314f8c0));
    std::array<char,512> hashText,hashTextSaved;
    uint64_t tokenHashes=0,tokenHashGates=0,tokenHashRaw=0;
    constexpr const char* hashPieces[]={"Ab","X9","\\n","\\r","\\t","\\\\","\\\"","\\q","\\z"};
    for(unsigned c=0;c<120000;++c) {
        Dirty(hashText.data(),hashText.size());size_t n=0;hashText[n++]='"';
        for(unsigned i=0;i<c%25;++i) {
            const char* piece=hashPieces[Random()%std::size(hashPieces)];
            const size_t length=std::strlen(piece);std::memcpy(hashText.data()+n,piece,length);n+=length;
        }
        hashText[n++]='"';std::memset(hashText.data()+n,0,hashText.size()-n);
        Dirty(&reader,sizeof reader);InitializeReader(reader,hashText.data(),n,"token.cfg",0,nullptr);
        if(Read<uint32_t>(reader.b+0x118)!=5) {std::puts("FAIL controlled token string");return 1;}
        std::memcpy(token.b,reader.b+0x118,sizeof token.b);
        if(c%7==0) {token.b[0x20]=uint8_t(1+c%255);Write(token.b+0x10,hashText.data());Write<uint64_t>(token.b+0x18,n);}
        if(c%19==0)Write<void*>(token.b+0x10,nullptr);
        if(c%23==0) {Write<uint64_t>(token.b+0x18,0);Write<void*>(token.b+0x10,reinterpret_cast<void*>(1));}
        if(c%31==0) {token.b[0x20]=1;Write<uint64_t>(token.b+0x18,uint64_t(1)<<32);}
        if(c%37==0) {token.b[0x20]=1;Write<uint64_t>(token.b+0x18,UINT32_MAX);}
        savedToken=token;hashTextSaved=hashText;
        const uint32_t expected=nativeTokenHash(&token);
        expectedToken=token;const auto hashTextExpected=hashText;
        token=savedToken;hashText=hashTextSaved;
        const uint32_t got=TokenHash(token);checks+=3;
        if(got!=expected || std::memcmp(&token,&expectedToken,sizeof token) || hashText!=hashTextExpected) {
            std::printf("FAIL token hash%u raw%u length%llu %x/%x\n",c,token.b[0x20],
                (unsigned long long)Read<uint64_t>(token.b+0x18),got,expected);return 1;
        }
        ++tokenHashes;tokenHashGates+=!Read<void*>(token.b+0x10) || !Read<uint64_t>(token.b+0x18);
        tokenHashRaw+=token.b[0x20]!=0;
    }
    using ExpressionFn=int32_t(MSABI*)(Reader*);
    //Restore native selector after statement's controlled provider; original expression+Select now run.
    std::array<uint8_t,12> originalNamedIndexCode;
    std::memcpy(originalNamedIndexCode.data(),exe.at(0x3152fe0),originalNamedIndexCode.size());
    exe.patch_jump(0x3152fe0,reinterpret_cast<void*>(&NativeExpressionIndex));
    exe.patch_jump(0x3151c00,reinterpret_cast<void*>(&NativeExpectedToken));
    //3152290 was patched by the statement fixture; restore its actual prologue from the installed image.
    //Saved below before the fixture patches are applied.
    std::memcpy(exe.at(0x3152290),originalExpressionCode.data(),originalExpressionCode.size());
    const auto nativeExpression=reinterpret_cast<ExpressionFn>(exe.at(0x3152290));
    SceneSettings expressionScene;expressionObject=&expressionScene;expressionType=const_cast<uint8_t*>(sceneType);
    Container expressionContainer{"Scene",expressionObject,expressionType,nullptr};
    constexpr const char* expressions[]={"Scene.ActorMax = 1", "Scene.Missing", "Missing.Unknown", "Scene.",
        "[\"foo\"]", "[\"a\\n\\q\"] .ActorMax", "[||raw||]", "[key=0].ActorMax", "[key]", "[key=0",
        "[3]", "[\"foo\"", "[\"foo\"] .Missing", "Scene[\"foo\"]", ".Scene", "= 1", "[key=0][\"foo\"]", "[key=0]."};
    HashMap expressionMap,expressionMapSaved,expressionMapExpected;
    alignas(8) std::array<uint8_t,384> expressionStorage,expressionStorageSaved,expressionStorageExpected;
    uint64_t expressionRoots=0,expressionFatals=0,expressionIndices=0,expressionExpectedTokens=0,expressionWarnings=0;
    for(unsigned c=0;c<60000;++c) {
        const char* input=expressions[c%std::size(expressions)];
        Dirty(&reader,sizeof reader);InitializeReader(reader,input,std::strlen(input),"expression.cfg",0,nullptr);
        constexpr int32_t depths[]={0,1,2,3,63,64};const int32_t depth=depths[(c/std::size(expressions))%std::size(depths)];
        Write(reader.b+0x144,depth);
        size_t pathLength=c%13==0?1022:c%17==0?1000:c%11;
        if(pathLength>1000 && (std::strchr(input,'.') || std::strstr(input,"][")))pathLength=980;
        std::memset(reader.b+0x948,'x',pathLength);reader.b[0x948+pathLength]=0;
        reader.b[0x140]=c%4==0?uint8_t(0x80):0;
        Dirty(&expressionMap,sizeof expressionMap);Dirty(expressionStorage.data(),expressionStorage.size());
        SetupMap(expressionMap,expressionStorage.data(),expressionStorage.size(),8,reader,errors);
        Write<void*>(expressionMap.b+0x28,nullptr);
        for(unsigned i=0;i<c%32;++i)InsertMap(expressionMap,uint32_t(i+1),reader,mapServices);
        //Selected parent fields are retained native cache input, not fabricated runtime identities.
        if(depth>0) {
            auto* parent=reader.b+int64_t(depth)*32+0x128;
            parent[0]=13;parent[1]=uint8_t(c%5==0?0:3);parent[4]=c%7==0?9:10;
            Write(parent+0x10,reader.b[0x140]?reinterpret_cast<void*>(1):&expressionMap);
            Write(parent+0x18,expressionType);
            if(c%9==0)parent[1]=0;
            if(!parent[1])Write(parent+0x10,expressionObject);
        }
        entries[0]={NameHash("Scene",5),0,&expressionContainer};*registryCount=1;registryTable=entries.data();
        selectorMutation=0;expressionMutation=c%3;
        savedReader=reader;expressionMapSaved=expressionMap;expressionStorageSaved=expressionStorage;
        expressionCalls.clear();notices.clear();fatal=false;fatalText.clear();
        int32_t expected=0;if(!sigsetjmp(failureJump,1))expected=nativeExpression(&reader);
        expectedReader=reader;expressionMapExpected=expressionMap;expressionStorageExpected=expressionStorage;
        const bool expectedFatal=fatal;const auto expectedFatalText=fatalText;
        const auto expectedCalls=expressionCalls;const auto expectedNotices=notices;
        reader=savedReader;expressionMap=expressionMapSaved;expressionStorage=expressionStorageSaved;
        expressionCalls.clear();notices.clear();fatal=false;fatalText.clear();
        int32_t got=0;if(!sigsetjmp(failureJump,1))got=SelectExpression(reader,*registryCount,registryTable,expressionServices);
        checks+=7;
        if(got!=expected || fatal!=expectedFatal || fatalText!=expectedFatalText || std::memcmp(&reader,&expectedReader,sizeof reader) ||
           std::memcmp(&expressionMap,&expressionMapExpected,sizeof expressionMap) || expressionStorage!=expressionStorageExpected ||
           expressionCalls!=expectedCalls || notices!=expectedNotices) {
            std::printf("FAIL expression%u depth%d path%zu result%d/%d fatal%d/%d reader+%zx map+%zx calls%zu/%zu notice%zu/%zu\n",c,
                depth,pathLength,got,expected,fatal,expectedFatal,Difference(reader.b,expectedReader.b,sizeof reader.b),
                Difference(expressionStorage.data(),expressionStorageExpected.data(),expressionStorage.size()),
                expressionCalls.size(),expectedCalls.size(),notices.size(),expectedNotices.size());return 1;
        }
        ++expressionRoots;expressionFatals+=fatal;expressionWarnings+=notices.size();
        for(const auto& call:expressionCalls) {expressionIndices+=call.kind==1;expressionExpectedTokens+=call.kind==0;}
    }
    //Full original3152fe0 now runs; array/context/DDL callback/string services remain controlled.
    std::memcpy(exe.at(0x3152fe0),originalNamedIndexCode.data(),originalNamedIndexCode.size());
    using NamedIndexFn=void(MSABI*)(Reader*,const Token*);
    const auto nativeNamedIndex=reinterpret_cast<NamedIndexFn>(exe.at(0x3152fe0));
    std::array<uint8_t,12> originalStructContextCode;
    std::memcpy(originalStructContextCode.data(),exe.at(0x30bc7d0),originalStructContextCode.size());
    exe.patch_jump(0x30bc7d0,reinterpret_cast<void*>(&NativeIndexContext));
    exe.patch_jump(0x30c1280,reinterpret_cast<void*>(&NativeIndexAppend));
    std::array<uint8_t,12> originalStringFieldCode;
    std::memcpy(originalStringFieldCode.data(),exe.at(0x30c9440),originalStringFieldCode.size());
    exe.patch_jump(0x30c9440,reinterpret_cast<void*>(&NativeIndexString));indexRawCopy=exe.at(0x3153ed0);
    alignas(8) std::array<uint8_t,0x110> indexType,indexTypeSaved,indexTypeExpected,indexAltType,indexAltTypeSaved,indexAltTypeExpected;
    alignas(8) std::array<uint8_t,16> indexHeader,indexHeaderSaved,indexHeaderExpected;
    alignas(8) std::array<uint8_t,4096> indexData,indexDataSaved,indexDataExpected,indexAltData,indexAltDataSaved,indexAltDataExpected;
    std::array<uint32_t,3> indexFieldHashes,indexFieldOffsets,indexFieldOffsetsSaved,indexFieldOffsetsExpected;
    std::array<uint8_t,3> indexFieldKinds;
    Token indexName,indexNameSaved,indexNameExpected;
    indexMetadata=indexType.data();indexAlternateMetadata=indexAltType.data();
    indexOffsets=indexFieldOffsets.data();indexAlternateData=indexAltData.data()+128;
    uint64_t namedIndices=0,namedIndexFatals=0,namedIndexWarnings=0,namedIndexAppends=0,namedIndexFound=0,namedIndexSkipped=0,namedIndexRawWrites=0;
    constexpr const char* indexInputs[]={"\"foo\"", "\"a\\n\\q\"", "||RawKey||", "name", "12", ""};
    constexpr const char* indexNames[]={"name","Other","missing",""};
    for(unsigned c=0;c<100000;++c) {
        const char* input=indexInputs[c%std::size(indexInputs)];
        Dirty(&reader,sizeof reader);InitializeReader(reader,input,std::strlen(input),"index.cfg",0,nullptr);
        constexpr int32_t depths[]={-1,0,1,2,3,63,64};const int32_t depth=depths[(c/std::size(indexInputs))%std::size(depths)];
        Write(reader.b+0x144,depth);reader.b[0x140]=c%11==0?uint8_t(0x80):0;
        std::strcpy(reinterpret_cast<char*>(reader.b+0x948),"Scene.Arrays");
        Dirty(indexType.data(),indexType.size());Dirty(indexHeader.data(),indexHeader.size());
        Dirty(indexData.data(),indexData.size());Dirty(indexAltData.data(),indexAltData.size());
        indexFieldHashes={NameHash("name",4),NameHash("Other",5),NameHash("third",5)};
        indexFieldOffsets={0,16,32};indexFieldKinds={uint8_t(c%13==0?9:10),10,10};
        Write<uint16_t>(indexType.data()+0x18,3);Write<uint32_t>(indexType.data()+0x14,64);
        Write(indexType.data()+0x58,indexFieldHashes.data());Write(indexType.data()+0x68,indexFieldKinds.data());
        Write(indexType.data()+0x88,indexFieldOffsets.data());
        Write(indexType.data()+0xc8,reinterpret_cast<void*>(&NativeIndexConstruct));
        Write(indexType.data()+0x100,reinterpret_cast<void*>(&NativeIndexInitialize));indexAltType=indexType;
        Write(indexHeader.data(),indexData.data()+128);Write<uint32_t>(indexHeader.data()+8,c%12);
        Write<uint32_t>(indexHeader.data()+12,32);
        for(unsigned i=0;i<c%12;++i) {
            Write<uint32_t>(indexData.data()+128+i*64+12,0);
            Write<uint32_t>(indexData.data()+128+i*64+28,0);
        }
        if((c/6)%3 && c%12 && Read<uint32_t>(reader.b+0x118)==5) {
            Token search;std::memcpy(search.b,reader.b+0x118,sizeof search.b);
            Write(indexData.data()+128+(c%7)%unsigned(c%12)*64+12,TokenHash(search));
            Write(indexData.data()+128+(c%5)%unsigned(c%12)*64+28,TokenHash(search));
        }
        Dirty(indexName.b,sizeof indexName.b);
        const char* fieldName=indexNames[(c/std::size(depths))%std::size(indexNames)];
        Write(indexName.b+0x10,fieldName);Write<uint64_t>(indexName.b+0x18,std::strlen(fieldName));
        if(c%29==0)Write<void*>(indexName.b+0x10,nullptr);
        if(depth>0) {
            auto* parent=reader.b+int64_t(depth)*32+0x128;
            parent[0]=c%17==0?12:13;parent[1]=c%19==0?1:2;
            Write(parent+0x10,c%23==0?nullptr:indexHeader.data());Write(parent+0x18,indexType.data());
            indexChild=parent+32;
            if(depth>=2) {
                auto* prior=reader.b+int64_t(depth-2)*32;
                Write(prior+0x158,expressionObject);Write(prior+0x160,expressionType);
            }
        } else indexChild=reader.b+0x200;
        indexMutation=c%10;selectorMutation=c%3;
        savedReader=reader;indexNameSaved=indexName;indexHeaderSaved=indexHeader;
        indexDataSaved=indexData;indexAltDataSaved=indexAltData;indexTypeSaved=indexType;indexAltTypeSaved=indexAltType;
        indexFieldOffsetsSaved=indexFieldOffsets;
        indexCalls.clear();expressionCalls.clear();notices.clear();indexContexts=0;fatal=false;fatalText.clear();
        if(!sigsetjmp(failureJump,1))nativeNamedIndex(&reader,&indexName);
        expectedReader=reader;indexNameExpected=indexName;indexHeaderExpected=indexHeader;
        indexDataExpected=indexData;indexAltDataExpected=indexAltData;indexTypeExpected=indexType;indexAltTypeExpected=indexAltType;
        indexFieldOffsetsExpected=indexFieldOffsets;
        const auto expectedCalls=indexCalls;const auto expectedNotices=notices;const auto expectedErrors=expressionCalls;
        const bool expectedFatal=fatal;const auto expectedFatalText=fatalText;
        reader=savedReader;indexName=indexNameSaved;indexHeader=indexHeaderSaved;
        indexData=indexDataSaved;indexAltData=indexAltDataSaved;indexType=indexTypeSaved;indexAltType=indexAltTypeSaved;
        indexFieldOffsets=indexFieldOffsetsSaved;
        indexCalls.clear();expressionCalls.clear();notices.clear();indexContexts=0;fatal=false;fatalText.clear();
        if(!sigsetjmp(failureJump,1))SelectNamedIndex(reader,indexName,indexServices);
        checks+=13;
        if(fatal!=expectedFatal || fatalText!=expectedFatalText || std::memcmp(&reader,&expectedReader,sizeof reader) ||
           std::memcmp(&indexName,&indexNameExpected,sizeof indexName) || indexHeader!=indexHeaderExpected ||
           indexData!=indexDataExpected || indexAltData!=indexAltDataExpected || indexType!=indexTypeExpected || indexAltType!=indexAltTypeExpected ||
           indexFieldOffsets!=indexFieldOffsetsExpected || indexCalls!=expectedCalls || notices!=expectedNotices || expressionCalls!=expectedErrors) {
            std::printf("FAIL named index%u depth%d mutation%u fatal%d/%d reader+%zx data+%zx alternate+%zx calls%zu/%zu\n",c,depth,indexMutation,
                fatal,expectedFatal,Difference(reader.b,expectedReader.b,sizeof reader.b),
                Difference(indexData.data(),indexDataExpected.data(),indexData.size()),
                Difference(indexAltData.data(),indexAltDataExpected.data(),indexAltData.size()),indexCalls.size(),expectedCalls.size());return 1;
        }
        ++namedIndices;namedIndexFatals+=fatal;namedIndexWarnings+=notices.size();
        unsigned appended=0;for(const auto& call:indexCalls)appended+=call.kind==1;
        namedIndexAppends+=appended;namedIndexFound+=indexContexts && !appended;
        namedIndexSkipped+=reader.b[0x140]!=0;
        for(const auto& call:indexCalls)namedIndexRawWrites+=call.kind==4 && call.raw;
    }
    if(!namedIndexRawWrites) {std::puts("FAIL named index raw-copy write coverage");return 1;}
    //Original local/default lookup and four-key search remain intact; only platform identity is supplied.
    std::memcpy(exe.at(0x30bc7d0),originalStructContextCode.data(),originalStructContextCode.size());
    unsigned threadImports=0;
    for(const auto& [name,address]:exe.iat)if(address==exe.base+0x529a928) {
        exe.set_import(name,reinterpret_cast<void*>(&NativeContextThreadId));++threadImports;
    }
    if(threadImports!=1) {std::puts("FAIL native context thread import");return 1;}
    using DefaultContextFn=void*(MSABI*)();using StructContextFn=void*(MSABI*)(void*,const void*);
    const auto nativeDefaultContext=reinterpret_cast<DefaultContextFn>(exe.at(0x30a47d0));
    const auto nativeStructContext=reinterpret_cast<StructContextFn>(exe.at(0x30bc7d0));
    auto* contextGlobals=exe.at(0xc14df60);
    std::array<uint8_t,0x30> contextGlobalsSaved,contextGlobalsExpected;
    alignas(8) std::array<uint8_t,0x70> contextType,contextTypeSaved,contextTypeExpected;
    alignas(8) std::array<uint8_t,128> contextData,contextDataSaved,contextDataExpected;
    std::array<uint64_t,32> contextIds,contextAltIds,contextIdsSaved,contextAltIdsSaved;
    alignas(8) std::array<uint8_t,0xf8*32> contextEntries,contextAltEntries,contextEntriesSaved,contextAltEntriesSaved;
    ContextState contextState{exe.ref<const uint8_t*>(0xc14df68),exe.ref<const uint64_t*>(0xc14df70),
        exe.ref<int32_t>(0xc14df7c),exe.ref<void*>(0xc14df80)};
    queryingContext=&contextState;contextObject=contextData.data();contextAlternateIds=contextAltIds.data();
    contextAlternateEntries=contextAltEntries.data();
    Dirty(contextEntries.data(),contextEntries.size());Dirty(contextAltEntries.data(),contextAltEntries.size());
    uint64_t defaultContexts=0,structContexts=0,contextShortcuts=0,contextHits=0,contextFallbacks=0,contextMutations=0;
    for(unsigned c=0;c<200000;++c) {
        Dirty(contextGlobals,contextGlobalsSaved.size());Dirty(contextType.data(),contextType.size());Dirty(contextData.data(),contextData.size());
        contextThread=c%41==0?UINT32_MAX:c%37==0?0:uint32_t(Random());
        const uint32_t count=c%33;
        for(unsigned i=0;i<contextIds.size();++i) {
            contextIds[i]=Random();contextAltIds[i]=Random();
            Write(contextEntries.data()+uint64_t(i)*0xf8+0xf0,c%17==0?nullptr:contextData.data()+i);
            Write(contextAltEntries.data()+uint64_t(i)*0xf8+0xf0,c%19==0?nullptr:contextData.data()+i+32);
        }
        if(count && c%3)contextIds[c%count]=contextThread;
        if(count && c%7==0)contextIds[0]=contextThread;
        if(count && c%5)contextAltIds[(c+3)%count]=contextThread;
        Write(contextGlobals+8,contextEntries.data());Write(contextGlobals+0x10,contextIds.data());
        Write<uint32_t>(contextGlobals+0x1c,count);Write(contextGlobals+0x20,contextData.data()+100);
        if(!count)Write<void*>(contextGlobals+0x10,reinterpret_cast<void*>(1));
        if(c%53==0) { //Native entry address zero has its own fallback, before reading +f0.
            Write<uint32_t>(contextGlobals+0x1c,1);Write(contextGlobals+0x10,contextIds.data());
            contextIds[0]=contextThread;Write<void*>(contextGlobals+8,nullptr);
        }
        const int32_t offset=c%3==0?-1:int32_t(c%16)*8;
        Write(contextType.data()+0x48,offset);
        if(offset>=0)Write<void*>(contextData.data()+offset,c%5==0?contextData.data()+120:nullptr);
        void* object=offset<0?reinterpret_cast<void*>(1):contextData.data();
        const bool structure=c&1;contextMutation=c%7;
        std::memcpy(contextGlobalsSaved.data(),contextGlobals,contextGlobalsSaved.size());
        contextTypeSaved=contextType;contextDataSaved=contextData;contextIdsSaved=contextIds;contextAltIdsSaved=contextAltIds;
        contextEntriesSaved=contextEntries;contextAltEntriesSaved=contextAltEntries;
        contextThreadCalls=0;
        void* expected=structure?nativeStructContext(object,contextType.data()):nativeDefaultContext();
        const unsigned expectedCalls=contextThreadCalls;
        std::memcpy(contextGlobalsExpected.data(),contextGlobals,contextGlobalsExpected.size());
        contextTypeExpected=contextType;contextDataExpected=contextData;
        const auto contextIdsExpected=contextIds,contextAltIdsExpected=contextAltIds;
        const auto contextEntriesExpected=contextEntries,contextAltEntriesExpected=contextAltEntries;
        std::memcpy(contextGlobals,contextGlobalsSaved.data(),contextGlobalsSaved.size());
        contextType=contextTypeSaved;contextData=contextDataSaved;contextIds=contextIdsSaved;contextAltIds=contextAltIdsSaved;
        contextEntries=contextEntriesSaved;contextAltEntries=contextAltEntriesSaved;
        contextThreadCalls=0;
        void* got=structure?StructContext(object,contextType.data(),contextState,contextServices):DefaultContext(contextState,contextServices);
        checks+=9;
        if(got!=expected || contextThreadCalls!=expectedCalls || std::memcmp(contextGlobals,contextGlobalsExpected.data(),contextGlobalsExpected.size()) ||
           contextType!=contextTypeExpected || contextData!=contextDataExpected || contextIds!=contextIdsExpected || contextAltIds!=contextAltIdsExpected ||
           contextEntries!=contextEntriesExpected || contextAltEntries!=contextAltEntriesExpected) {
            std::printf("FAIL context%u structure%d mutation%u count%u result%p/%p calls%u/%u\n",c,structure,contextMutation,
                count,got,expected,contextThreadCalls,expectedCalls);return 1;
        }
        defaultContexts+=!structure;structContexts+=structure;contextShortcuts+=!contextThreadCalls;
        contextHits+=contextThreadCalls && got!=contextState.fallback;contextFallbacks+=contextThreadCalls && got==contextState.fallback;
        contextMutations+=contextThreadCalls && contextMutation;
    }
    using RestartFn=void(MSABI*)(Reader*);
    using SubstituteFn=InputState*(MSABI*)(Reader*,InputState*,const char*,int32_t);
    const auto nativeRestart=reinterpret_cast<RestartFn>(exe.at(0x3153b80));
    const auto nativeSubstitute=reinterpret_cast<SubstituteFn>(exe.at(0x3153d40));
    constexpr const char* replacementTexts[]={"", "1 K next", "true", "\"text\"", "Alpha | Beta", "\n\t42\n"};
    constexpr const char* restartTexts[]={"", " \t\n\r\v\f text", "   ", "\n\n\n", "\x80", "\t x\n"};
    InputState savedInput,expectedInput;
    uint64_t inputSubstitutions=0,inputRestarts=0,assignmentRoots=0,assignmentSkipped=0,assignmentFatal=0,
        fullAssignmentDivisions=0,assignmentCallbacks=0,assignmentArguments=0;
    for(unsigned c=0;c<20000;++c) {
        const bool substitute=c&1;
        const char* text=substitute?replacementTexts[(c/2)%std::size(replacementTexts)]:restartTexts[(c/2)%std::size(restartTexts)];
        const uint64_t bytes=std::strlen(text);
        Dirty(&reader,sizeof reader);
        if(substitute) {
            const unsigned filenameLength=c%256;
            for(unsigned i=0;i<filenameLength;++i)reader.b[0x14+i]=uint8_t('a'+i%26);
            reader.b[0x14+filenameLength]=0;
            Write(reader.b+0x118,uint32_t(24));
        } else {
            Write(reader.b,text);Write(reader.b+8,text+bytes);Write<uint32_t>(reader.b+0x10,c%7==0?UINT32_MAX:c);
        }
        savedReader=reader;Dirty(&savedInput,sizeof savedInput);expectedInput=savedInput;
        if(substitute)nativeSubstitute(&reader,&expectedInput,text,int32_t(bytes));else nativeRestart(&reader);
        expectedReader=reader;reader=savedReader;
        InputState* result=nullptr;
        if(substitute)result=SubstituteInput(reader,savedInput,text,int32_t(bytes));else RestartStringInput(reader);
        checks+=3;
        if(std::memcmp(&reader,&expectedReader,sizeof reader) || std::memcmp(&savedInput,&expectedInput,sizeof savedInput) ||
           (substitute && result!=&savedInput)) {
            std::printf("FAIL assignment input%u substitute%d reader+%zx saved+%zx\n",c,substitute,
                Difference(reader.b,expectedReader.b,sizeof reader.b),Difference(savedInput.b,expectedInput.b,sizeof savedInput.b));return 1;
        }
        inputSubstitutions+=substitute;inputRestarts+=!substitute;
    }
    std::memcpy(exe.at(0x31525b0),originalAssignmentCode.data(),originalAssignmentCode.size());
    originalSettingsAssetHash=reinterpret_cast<AssetHashFn>(exe.at(0x3075160));
    exe.patch_jump(0x30bc7d0,reinterpret_cast<void*>(&NativeSettingsStringContext));
    exe.patch_jump(0x30c9440,reinterpret_cast<void*>(&NativeSettingsStringField));
    exe.patch_jump(0x30c8730,reinterpret_cast<void*>(&NativeSettingsAssetField));
    //Only this writer CALL is observed; original3075160/307b1e0 hashing remains unchanged.
    exe.patch_jump(0x2af3ee0,reinterpret_cast<void*>(&NativeSettingsAssetHash));
    if(*exe.at(0x31513ea)!=0xe8) {std::puts("FAIL native string hash CALL site");return 1;}
    Write<int32_t>(exe.at(0x31513eb),int32_t(0x2af3ee0-0x31513ef));
    std::array<uint8_t,12> originalArrayCode;std::memcpy(originalArrayCode.data(),exe.at(0x3150510),originalArrayCode.size());
    exe.patch_jump(0x3150510,reinterpret_cast<void*>(&NativeAssignArray));
    exe.patch_jump(0x3151c00,reinterpret_cast<void*>(&NativeAssignExpected));
    exe.patch_jump(0x3151b60,reinterpret_cast<void*>(&NativeAssignFatal));
    const auto nativeAssignment=reinterpret_cast<StatementFn>(exe.at(0x31525b0));
    constexpr const char* assignmentTexts[]={
        "= 42 next", "+= 1 K tail", "-= -9", "*= 1.25", "/= 0", "= true next", "+= false",
        "= \"text\" tail", "= ||raw\\text|| tail", "= Alpha | Beta tail", "= Alpha | 4", "= [1 K,2 MB,3 G] tail",
        "= [\"one\", true, $1, \"$2\", 1.2] tail", "= [] tail", "= [Alpha]", "= [1 unknown]", "= [1, 2",
        "= $1 tail", "= \"$1\" tail", "= $2 tail", "= $3 tail", "= $9 tail", "= $1 | Beta tail",
        "= bare string\n", "= \"unterminated", "= ||x", "= \"$0\"", "Alpha", "=", "= @", "= [1 K,, 2]",
        "= [1 KB,2 M,3 GB] next", "= [false $2 9.5]", "= [1 k]", "= [1 MB,2 KB,3 G,4 GB] tail"
    };
    constexpr const char* argumentTexts[]={"110 K", "true", "\"alias text\"", "Alpha | Beta", "[1,2,3]", "\"$2\"", "", "1.25"};
    std::array<const char*,3> arguments;
    alignas(8) std::array<uint8_t,64> assignData,assignSaved,assignExpected;
    alignas(8) std::array<uint8_t,0x40> assignNameType;
    std::array<uint32_t,8> assignNameHashes,assignNameMasks;
    for(unsigned i=0;i<assignNameHashes.size();++i) {
        constexpr const char* names[]={"Alpha","Beta","Gamma","None"};
        assignNameHashes[i]=NameHash(names[i%4]);assignNameMasks[i]=uint32_t(1)<<i;
    }
    Dirty(assignNameType.data(),assignNameType.size());
    Write<uint32_t>(assignNameType.data(),assignNameMasks.size());Write<int32_t>(assignNameType.data()+0xc,assignNameHashes.size());
    Write(assignNameType.data()+0x18,assignNameMasks.data());Write(assignNameType.data()+0x20,assignNameHashes.data());
    Write(assignNameType.data()+0x28,assignNameHashes.data());
    assignmentDestination=assignData.data();
    for(unsigned c=0;c<120000;++c) {
        const char* text=assignmentTexts[c%std::size(assignmentTexts)];
        InitializeReader(reader,text,std::strlen(text),"actual-settings-input",uint8_t(c%2),nullptr);
        const int32_t level=c%17==0?int32_t(c%2):2;
        Write(reader.b+0x144,level);
        auto* selected=reader.b+int64_t(level)*32+0x128;
        reader.b[0x148]=13;Write(reader.b+0x158,assignData.data()+48);Write(reader.b+0x160,assignNameType.data());
        const uint8_t group=uint8_t((c/3)%5),type=uint8_t((c/5)%17);
        selected[0]=type;selected[1]=group;
        //Unknown type/group guards precede operator/literal dispatch; null skips those guards.
        Write<void*>(selected+0x10,c%11==0?nullptr:assignData.data());Write<void*>(selected+0x18,assignNameType.data());
        reader.b[0x140]=c%13==0;
        //Depth0's prospective selector overlaps140/144; establish the actual error input last.
        Write(reader.b+0x144,level);
        Write<uint32_t>(reader.b+0xd48,c%19==0?0xabcdef:0);
        for(unsigned i=0;i<arguments.size();++i)arguments[i]=argumentTexts[(c/7+i)%std::size(argumentTexts)];
        Write<int32_t>(reader.b+0xd68,int32_t(c%4));Write(reader.b+0xd70,arguments.data());
        Write<int32_t>(reader.b+0xd78,int32_t(c%7)-3);Write(reader.b+0xd80,"ActualAlias");
        assignmentMutation=(c/11)%7;
        Dirty(assignData.data(),assignData.size());assignSaved=assignData;savedReader=reader;
        assignmentServiceCalls.clear();assignmentServiceCount=0;fatal=false;fatalText.clear();divisionFault=0;
        if(!sigsetjmp(failureJump,1))nativeAssignment(&reader);
        const bool expectedFatal=fatal;const bool expectedDivision=divisionFault;
        const auto expectedFatalText=fatalText;
        const auto expectedCalls=assignmentServiceCalls;
        const unsigned expectedServiceCount=assignmentServiceCount;
        expectedReader=reader;assignExpected=assignData;
        reader=savedReader;assignData=assignSaved;
        assignmentServiceCalls.clear();assignmentServiceCount=0;fatal=false;fatalText.clear();divisionFault=0;
        if(!sigsetjmp(failureJump,1))ParseAssignment(reader,assignmentServices);
        checks+=5;
        if(fatal!=expectedFatal || bool(divisionFault)!=expectedDivision || fatalText!=expectedFatalText ||
           std::memcmp(&reader,&expectedReader,sizeof reader) || assignData!=assignExpected ||
           assignmentServiceCount!=expectedServiceCount || assignmentServiceCalls!=expectedCalls) {
            std::printf("FAIL assignment-root%u group%u type%u level%d mutation%u text=%s reader+%zx value+%zx fatal%d/%d division%d/%d services%zu/%zu\n",
                c,group,type,level,assignmentMutation,text,Difference(reader.b,expectedReader.b,sizeof reader.b),
                Difference(assignData.data(),assignExpected.data(),assignData.size()),fatal,expectedFatal,
                bool(divisionFault),expectedDivision,assignmentServiceCalls.size(),expectedCalls.size());
            std::printf(" fatal text=%s / %s\n",fatalText.c_str(),expectedFatalText.c_str());return 1;
        }
        ++assignmentRoots;assignmentSkipped+=savedReader.b[0x140] || Read<uint32_t>(savedReader.b+0xd48);
        assignmentFatal+=fatal;fullAssignmentDivisions+=divisionFault;assignmentCallbacks+=assignmentServiceCount;
        assignmentArguments+=Read<int32_t>(reader.b+0xd78)!=Read<int32_t>(savedReader.b+0xd78);
    }
    using SelectValueFn=int32_t(MSABI*)(const void*,uint32_t);
    using BitMaskFn=bool(MSABI*)(const void*,uint32_t,uint32_t*);
    using AssignNameFn=void(MSABI*)(Reader*,uint32_t,const char*,uint32_t);
    const auto nativeSelectValue=reinterpret_cast<SelectValueFn>(exe.at(0x30bcfd0));
    const auto nativeBitMask=reinterpret_cast<BitMaskFn>(exe.at(0x30bc9a0));
    const auto nativeAssignName=reinterpret_cast<AssignNameFn>(exe.at(0x3150f70));
    alignas(8) std::array<uint8_t,0x40> nameMetadata,nameMetadataSaved,nameMetadataExpected;
    std::array<uint32_t,32> nameHashes,nameHashesSaved,nameHashesExpected,nameMasks,nameMasksSaved,nameMasksExpected;
    uint64_t nameLookups=0,nameAssignments=0,nameAssignmentFatals=0,nameLookupHits=0,nameLookupAliases=0;
    for(unsigned c=0;c<100000;++c) {
        Dirty(nameMetadata.data(),nameMetadata.size());Dirty(nameHashes.data(),sizeof nameHashes);Dirty(nameMasks.data(),sizeof nameMasks);
        const int32_t selectCount=int32_t(c%23)-5;const uint32_t bitCount=c%33;
        const uint32_t hash=c%13==0?0:uint32_t(Random());
        if(c%3 && selectCount>0)nameHashes[c%uint32_t(selectCount)]=hash;
        if(c%5 && bitCount)nameHashes[(c+2)%bitCount]=hash;
        if(c%7==0)nameHashes[0]=hash;
        Write(nameMetadata.data()+0xc,selectCount);Write(nameMetadata.data(),bitCount);
        Write(nameMetadata.data()+0x20,selectCount<=0?reinterpret_cast<void*>(1):nameHashes.data());
        Write(nameMetadata.data()+0x28,bitCount?nameHashes.data():reinterpret_cast<uint32_t*>(1));
        Write(nameMetadata.data()+0x18,nameMasks.data());
        uint32_t output=uint32_t(Random()),outputSaved=output;
        uint32_t* out=c%4==1?reinterpret_cast<uint32_t*>(nameMetadata.data()+0xc):
            c%4==2?nameHashes.data()+c%32:c%4==3?nameMasks.data()+c%32:&output;
        nameMetadataSaved=nameMetadata;nameHashesSaved=nameHashes;nameMasksSaved=nameMasks;
        const int32_t expectedIndex=nativeSelectValue(nameMetadata.data(),hash);
        const bool expectedFound=nativeBitMask(nameMetadata.data(),hash,out);
        const uint32_t outputExpected=output;
        nameMetadataExpected=nameMetadata;nameHashesExpected=nameHashes;nameMasksExpected=nameMasks;
        nameMetadata=nameMetadataSaved;nameHashes=nameHashesSaved;nameMasks=nameMasksSaved;output=outputSaved;
        const int32_t index=FindSelectValue(nameMetadata.data(),hash);
        const bool found=FindBitMask(nameMetadata.data(),hash,out);
        checks+=4;
        if(index!=expectedIndex || found!=expectedFound || output!=outputExpected ||
           nameMetadata!=nameMetadataExpected || nameHashes!=nameHashesExpected || nameMasks!=nameMasksExpected) {
            std::printf("FAIL name lookup%u select%d/%d bits%u found%d/%d\n",c,index,expectedIndex,bitCount,found,expectedFound);return 1;
        }
        ++nameLookups;nameLookupHits+=found;nameLookupAliases+=c%4!=0;
    }
    //Controlled four-byte CRC preimage tests the native reserved -1 enum-hash gate exactly.
    constexpr char reservedName[]={char(0xd1),char(0xfe),char(0x97),char(0x92),0};
    if(NameHash(reservedName,4)!=0xb055de01u) {std::puts("FAIL reserved enum test hash");return 1;}
    const char* valueNames[]={"Alpha","Beta","Missing",reservedName,nullptr,"None"};
    constexpr const char* valueTails[]={"| Beta | Gamma next","| Missing","| 4","| Beta || Gamma","next","","| Alpha"};
    for(unsigned c=0;c<50000;++c) {
        const char* text=valueTails[c%std::size(valueTails)];
        InitializeReader(reader,text,std::strlen(text),"actual-enum-input",1,nullptr);
        const int32_t level=c%11==0?int32_t(c%2):2;Write(reader.b+0x144,level);
        auto* selected=reader.b+int64_t(level)*32+0x128;
        constexpr uint8_t types[]={11,12,11,12,10,13,0};
        const uint8_t type=types[c%std::size(types)],group=(c/3)%5;
        selected[0]=type;selected[1]=group;
        Dirty(nameMetadata.data(),nameMetadata.size());Dirty(assignData.data(),assignData.size());
        for(unsigned i=0;i<nameHashes.size();++i) {
            constexpr const char* names[]={"Alpha","Beta","Gamma","None"};
            nameHashes[i]=c%13==0?0:NameHash(names[i%4]);nameMasks[i]=uint32_t(Random());
        }
        const uint32_t count=c%17;
        Write(nameMetadata.data(),count);Write(nameMetadata.data()+0xc,int32_t(count));
        Write(nameMetadata.data()+0x18,nameMasks.data());Write(nameMetadata.data()+0x20,nameHashes.data());
        Write(nameMetadata.data()+0x28,nameHashes.data());
        void* target=assignData.data();
        if(c%9==0)target=nullptr;
        else if(c%7==0)target=nameMetadata.data()+0xc;
        else if(c%5==0)target=nameHashes.data()+c%32;
        Write(selected+0x10,target);Write(selected+0x18,nameMetadata.data());
        Write(reader.b+0x144,level);
        const char* name=valueNames[(c/7)%std::size(valueNames)];
        const uint32_t length=name?uint32_t(std::strlen(name)):c%3;
        const uint32_t operation=(c/5)%5;
        savedReader=reader;assignSaved=assignData;nameMetadataSaved=nameMetadata;nameHashesSaved=nameHashes;nameMasksSaved=nameMasks;
        assignmentServiceCalls.clear();fatal=false;fatalText.clear();
        if(!sigsetjmp(failureJump,1))nativeAssignName(&reader,operation,name,length);
        const bool expectedFatal=fatal;const auto expectedFatalText=fatalText;const auto expectedCalls=assignmentServiceCalls;
        expectedReader=reader;assignExpected=assignData;nameMetadataExpected=nameMetadata;nameHashesExpected=nameHashes;nameMasksExpected=nameMasks;
        reader=savedReader;assignData=assignSaved;nameMetadata=nameMetadataSaved;nameHashes=nameHashesSaved;nameMasks=nameMasksSaved;
        assignmentServiceCalls.clear();fatal=false;fatalText.clear();
        if(!sigsetjmp(failureJump,1))AssignName(reader,operation,name,length,assignmentServices);
        checks+=5;
        if(fatal!=expectedFatal || fatalText!=expectedFatalText || assignmentServiceCalls!=expectedCalls ||
           std::memcmp(&reader,&expectedReader,sizeof reader) || assignData!=assignExpected ||
           nameMetadata!=nameMetadataExpected || nameHashes!=nameHashesExpected || nameMasks!=nameMasksExpected) {
            std::printf("FAIL name assignment%u type%u group%u op%u reader+%zx value+%zx fatal%d/%d %s/%s\n",c,type,group,operation,
                Difference(reader.b,expectedReader.b,sizeof reader.b),Difference(assignData.data(),assignExpected.data(),assignData.size()),
                fatal,expectedFatal,fatalText.c_str(),expectedFatalText.c_str());return 1;
        }
        ++nameAssignments;nameAssignmentFatals+=fatal;
    }
    using CopyFn=char*(MSABI*)(char*,const char*,uint64_t);
    using AssignStringFn=void(MSABI*)(Reader*,uint32_t,const Token*);
    const auto nativeRawCopy=reinterpret_cast<CopyFn>(exe.at(0x3153ed0));
    const auto nativeEscapedCopy=reinterpret_cast<CopyFn>(exe.at(0x3153f40));
    const auto nativeAssignString=reinterpret_cast<AssignStringFn>(exe.at(0x31511a0));
    std::array<uint8_t,8192> copyData,copySaved,copyExpected;
    uint64_t stringCopies=0,stringCopyGates=0,stringCopyAliases=0,stringAssignments=0,stringAssignmentFatals=0,stringServiceCalls=0;
    for(unsigned c=0;c<100000;++c) {
        Dirty(copyData.data(),copyData.size());
        const bool raw=c&1;
        uint64_t bytes=c%601;
        if(raw && !bytes)bytes=1;
        auto* destination=reinterpret_cast<char*>(copyData.data()+64);
        const auto* source=reinterpret_cast<const char*>(copyData.data()+2048);
        if(c%5==0)for(unsigned i=0;i<2048;++i) {
            constexpr char pattern[]="\\n\\r\\t\\q\\\"\\\\";
            copyData[2048+i]=uint8_t(pattern[i%(sizeof(pattern)-1)]);
        }
        if(!raw) {
            if(c%7==0)destination=const_cast<char*>(source)+int((c/7)%7)-3;
            if(c%23==0)source=nullptr;
            if(c%29==0)destination=nullptr;
        } else if(bytes==1)source=reinterpret_cast<const char*>(1);
        copySaved=copyData;
        char* expected=raw?nativeRawCopy(destination,source,bytes):nativeEscapedCopy(destination,source,bytes);
        copyExpected=copyData;copyData=copySaved;
        char* got=CopyString(destination,source,bytes,raw);checks+=2;
        if(got!=expected || copyData!=copyExpected) {
            std::printf("FAIL string copy%u raw%d bytes%llu result%p/%p data+%zx\n",c,raw,(unsigned long long)bytes,got,expected,
                Difference(copyData.data(),copyExpected.data(),copyData.size()));return 1;
        }
        ++stringCopies;stringCopyGates+=!raw && (!source || !destination || !bytes);
        stringCopyAliases+=!raw && source && destination && c%7==0;
    }
    std::array<std::string,8> stringInputs={"\"alpha\"", "\"a\\n\\q\\\"\\\\\"", "||raw\\n\\q||", "\"\"",
        "\""+std::string(511,'a')+"\"", "\""+std::string(512,'b')+"\"", "\""+std::string(1024,'c')+"\"", "||line\ntext||"};
    Token stringValue,stringValueSaved,stringValueExpected;
    for(unsigned c=0;c<80000;++c) {
        const char* text=stringInputs[c%stringInputs.size()].c_str();
        InitializeReader(reader,text,std::strlen(text),"actual-string-input",1,nullptr);
        std::memcpy(stringValue.b,reader.b+0x118,sizeof stringValue.b);NextToken(reader,reader.b+0x118);
        const int32_t level=c%17==0?int32_t(c%2):int32_t(2+c%4);
        for(int32_t i=1;i<=level;++i) {
            auto* cache=reader.b+int64_t(i)*32+0x128;cache[0]=0;
            Write(cache+0x10,assignData.data()+32);Write(cache+0x18,assignNameType.data());
        }
        if(level>=2 && c%7)reader.b[0x128+32*(1+c%uint32_t(level-1))]=13;
        auto* selected=reader.b+int64_t(level)*32+0x128;
        constexpr uint8_t types[]={10,16,20,10,16,20,9,0};
        selected[0]=types[(c/3)%std::size(types)];selected[1]=uint8_t((c/7)%5);
        void* target=c%13==0?nullptr:c%19==0?static_cast<void*>(stringValue.b+0x10):static_cast<void*>(assignData.data());
        Write(selected+0x10,target);Write(selected+0x18,assignNameType.data());
        Write(reader.b+0x144,level);
        const uint32_t kind=c%3==0?5:c%3==1?6:7;
        Write(stringValue.b,kind);
        if(kind!=5)Write<int32_t>(stringValue.b+0x10,1+(c/3)%3);
        Write<int32_t>(reader.b+0xd68,c%4);Write<int32_t>(reader.b+0xd78,int32_t(c%7)-3);
        for(unsigned i=0;i<arguments.size();++i)arguments[i]=argumentTexts[(c/7+i)%std::size(argumentTexts)];
        Write(reader.b+0xd70,arguments.data());
        assignmentMutation=(c/11)%7;
        const uint32_t operation=(c/5)%4;
        Dirty(assignData.data(),assignData.size());assignSaved=assignData;savedReader=reader;stringValueSaved=stringValue;
        assignmentServiceCalls.clear();assignmentServiceCount=0;fatal=false;fatalText.clear();
        if(!sigsetjmp(failureJump,1))nativeAssignString(&reader,operation,&stringValue);
        const bool expectedFatal=fatal;const auto expectedFatalText=fatalText;const auto expectedCalls=assignmentServiceCalls;
        const unsigned expectedServiceCount=assignmentServiceCount;
        expectedReader=reader;assignExpected=assignData;stringValueExpected=stringValue;
        reader=savedReader;assignData=assignSaved;stringValue=stringValueSaved;
        assignmentServiceCalls.clear();assignmentServiceCount=0;fatal=false;fatalText.clear();
        if(!sigsetjmp(failureJump,1))AssignString(reader,operation,stringValue,assignmentServices);
        checks+=4;
        if(fatal!=expectedFatal || fatalText!=expectedFatalText || assignmentServiceCalls!=expectedCalls ||
           assignmentServiceCount!=expectedServiceCount || std::memcmp(&reader,&expectedReader,sizeof reader) ||
           std::memcmp(&stringValue,&stringValueExpected,sizeof stringValue) || assignData!=assignExpected) {
            std::printf("FAIL string assignment%u type%u group%u kind%u op%u depth%d reader+%zx token+%zx value+%zx fatal%d/%d %s/%s calls%zu/%zu\n",
                c,selected[0],selected[1],kind,operation,level,Difference(reader.b,expectedReader.b,sizeof reader.b),
                Difference(stringValue.b,stringValueExpected.b,sizeof stringValue.b),Difference(assignData.data(),assignExpected.data(),assignData.size()),
                fatal,expectedFatal,fatalText.c_str(),expectedFatalText.c_str(),assignmentServiceCalls.size(),expectedCalls.size());return 1;
        }
        ++stringAssignments;stringAssignmentFatals+=fatal;stringServiceCalls+=assignmentServiceCount;
    }
    //314f9c0 remains intact; only its string storage provider is controlled as above.
    using ArrayElementFn=void(MSABI*)(void*,int32_t,const Token*,uint8_t,void*);
    const auto nativeArrayElement=reinterpret_cast<ArrayElementFn>(exe.at(0x314f9c0));
    alignas(8) std::array<uint8_t,768> arrayData,arraySaved,arrayExpected;
    Token arrayToken,arrayTokenSaved,arrayTokenExpected;
    constexpr uint32_t arrayKinds[]={8,9,5,10,8,9,0,6,7,17,24};
    constexpr uint64_t arrayValues[]={0,1,0xffffffffffffffffull,0x8000000000000000ull,0x7fffffffffffffffull,
        0x0000000100000001ull,0x3ff8000000000000ull,0x8000000000000001ull,0x0000000000000001ull,
        0x7ff0000000000000ull,0xfff0000000000000ull,0x7ff8000000000001ull,0x41e0000000000000ull,
        0x43e0000000000000ull,0x43f0000000000000ull,0xc3e0000000000000ull};
    constexpr char arrayText[]="a\\n\\q\\\\text";
    uint64_t arrayElements=0,arrayElementStrings=0,arrayElementAliases=0,arrayElementNoWrites=0;
    for(unsigned c=0;c<120000;++c) {
        Dirty(arrayData.data(),arrayData.size());Dirty(&arrayToken,sizeof arrayToken);Dirty(&reader,sizeof reader);
        Write<int32_t>(reader.b+0x144,2);assignmentDestination=arrayData.data()+512;
        const uint32_t kind=arrayKinds[c%std::size(arrayKinds)];const uint8_t type=uint8_t((c/std::size(arrayKinds))%24);
        Token* input=c%5==0?reinterpret_cast<Token*>(arrayData.data()+256):&arrayToken;
        Write(input->b,kind);
        Write(input->b+0x10,c%3?arrayValues[(c/3)%std::size(arrayValues)]:Random());
        if(kind==5) {Write(input->b+0x10,arrayText);Write<uint64_t>(input->b+0x18,sizeof(arrayText)-1);input->b[0x20]=uint8_t(c%2);}
        const int32_t index=int32_t((c/7)%7)-3;
        void* target=arrayData.data()+256;
        //Unsupported pairs never dereference the array, even for an invalid provider pointer.
        const bool supported=((kind==8 || kind==9) && type<=9) || (kind==5 && type==10) || (kind==10 && type==15);
        if(!supported && c%11==0)target=reinterpret_cast<void*>(1);
        void* context=c%13==0?nullptr:arrayData.data()+600;
        const uint32_t csr=0x1f80|((c/13)%2?0x40:0)|((c/17)%2?0x8000:0);
        assignmentMutation=(c/19)%7;arraySaved=arrayData;arrayTokenSaved=arrayToken;savedReader=reader;
        assignmentServiceCalls.clear();assignmentServiceCount=0;fatal=false;fatalText.clear();tse::simd::setcsr(csr);
        if(!sigsetjmp(failureJump,1))nativeArrayElement(target,index,input,type,context);
        arrayExpected=arrayData;arrayTokenExpected=arrayToken;expectedReader=reader;
        const auto expectedCalls=assignmentServiceCalls;const auto expectedFatalText=fatalText;
        const bool expectedFatal=fatal;const unsigned expectedServiceCount=assignmentServiceCount;
        arrayData=arraySaved;arrayToken=arrayTokenSaved;reader=savedReader;
        assignmentServiceCalls.clear();assignmentServiceCount=0;fatal=false;fatalText.clear();tse::simd::setcsr(csr);
        if(!sigsetjmp(failureJump,1))SetArrayElement(target,index,*input,type,context,assignmentServices);
        checks+=6;
        if(arrayData!=arrayExpected || std::memcmp(&arrayToken,&arrayTokenExpected,sizeof arrayToken) ||
           std::memcmp(&reader,&expectedReader,sizeof reader) || fatal!=expectedFatal || fatalText!=expectedFatalText ||
           assignmentServiceCalls!=expectedCalls || assignmentServiceCount!=expectedServiceCount) {
            std::printf("FAIL array element%u kind%u type%u index%d alias%d csr%x data+%zx token+%zx reader+%zx calls%zu/%zu fatal%d/%d\n",
                c,kind,type,index,c%5==0,csr,Difference(arrayData.data(),arrayExpected.data(),arrayData.size()),
                Difference(arrayToken.b,arrayTokenExpected.b,sizeof arrayToken),Difference(reader.b,expectedReader.b,sizeof reader),
                assignmentServiceCalls.size(),expectedCalls.size(),fatal,expectedFatal);return 1;
        }
        ++arrayElements;arrayElementStrings+=kind==5 && type==10;arrayElementAliases+=c%5==0;arrayElementNoWrites+=!supported;
    }
    assignmentDestination=assignData.data();tse::simd::setcsr(savedCsr);
    //3150510+314f9c0 remain original; only mandatory context/typed backing/string/error services are boundaries.
    std::memcpy(exe.at(0x3150510),originalArrayCode.data(),originalArrayCode.size());
    exe.patch_jump(0x30bc7d0,reinterpret_cast<void*>(&NativeArrayContext));
    exe.patch_jump(0x30c9440,reinterpret_cast<void*>(&NativeArrayString));
    exe.patch_jump(0x30c4910,reinterpret_cast<void*>(&NativeArrayClearStrings));
    exe.patch_jump(0x314fc00,reinterpret_cast<void*>(&NativeArrayWarning));
    exe.patch_jump(0x3151b60,reinterpret_cast<void*>(&NativeArrayFatal));
    constexpr uint32_t resetRvas[]{0x30c2550,0x30c1a60,0x30c1dd0,0x30c21e0,0x30c0380,0x30bf890,
        0x30bfc00,0x30c0010,0x30bf520,0x30be9c0,0x30c0f60,0x30be570};
    const void* resetFunctions[]{reinterpret_cast<void*>(&NativeArrayReset<0>),reinterpret_cast<void*>(&NativeArrayReset<1>),
        reinterpret_cast<void*>(&NativeArrayReset<2>),reinterpret_cast<void*>(&NativeArrayReset<3>),reinterpret_cast<void*>(&NativeArrayReset<4>),
        reinterpret_cast<void*>(&NativeArrayReset<5>),reinterpret_cast<void*>(&NativeArrayReset<6>),reinterpret_cast<void*>(&NativeArrayReset<7>),
        reinterpret_cast<void*>(&NativeArrayReset<8>),reinterpret_cast<void*>(&NativeArrayReset<9>),reinterpret_cast<void*>(&NativeArrayReset<10>),
        reinterpret_cast<void*>(&NativeArrayReset<15>)};
    constexpr uint32_t appendRvas[]{0x30c2270,0x30c1780,0x30c1af0,0x30c1e60,0x30c00a0,0x30bf5b0,
        0x30bf920,0x30bfc90,0x30bf210,0x30be6b0,0x30c0ae0,0x30be190,0x30c0410};
    const void* appendFunctions[]{reinterpret_cast<void*>(&NativeArrayAppend<0>),reinterpret_cast<void*>(&NativeArrayAppend<1>),
        reinterpret_cast<void*>(&NativeArrayAppend<2>),reinterpret_cast<void*>(&NativeArrayAppend<3>),reinterpret_cast<void*>(&NativeArrayAppend<4>),
        reinterpret_cast<void*>(&NativeArrayAppend<5>),reinterpret_cast<void*>(&NativeArrayAppend<6>),reinterpret_cast<void*>(&NativeArrayAppend<7>),
        reinterpret_cast<void*>(&NativeArrayAppend<8>),reinterpret_cast<void*>(&NativeArrayAppend<9>),reinterpret_cast<void*>(&NativeArrayAppend<10>),
        reinterpret_cast<void*>(&NativeArrayAppend<15>),reinterpret_cast<void*>(&NativeArrayAppend<18>)};
    for(unsigned i=0;i<std::size(resetRvas);++i)exe.patch_jump(resetRvas[i],resetFunctions[i]);
    for(unsigned i=0;i<std::size(appendRvas);++i)exe.patch_jump(appendRvas[i],appendFunctions[i]);
    using AssignArrayFn=void(MSABI*)(Reader*,uint32_t);
    const auto nativeAssignArray=reinterpret_cast<AssignArrayFn>(exe.at(0x3150510));
    constexpr const char* arrayTexts[]={"] next","1,2,3] tail","1 K,2 MB,3 GB]","-1,128,65536]","0xFFFFFFFFFFFFFFFF]",
        "1.5,2.75,-3.5]","\"first\",||raw\\n||]","$1,$2] tail","$9]","true,false]","bare]","1.5,]",
        "1 M 2 KB 3 G]","16777217,9007199254740993]","1 unknown]","1,2","1,,2]","$1,4]","[1]",
        "-9223372036854775808,0]","1 k]","1\n2\n3]","$3]","\"unterminated"};
    constexpr const char* arrayArguments[]{"7 KB","1.5","\"arg\"","1,2","true","","9 MB"};
    alignas(8) std::array<uint8_t,32> arrayOwner,arrayOwnerSaved,arrayOwnerExpected;
    alignas(8) std::array<uint8_t,768> alternateData,arrayAlternateSaved,arrayAlternateExpected;
    std::array<const char*,3> arrayArgs;
    uint64_t arrayRoots=0,arrayFatals=0,arrayResets=0,arrayAppends=0,arrayWarnings=0,arraySubstitutions=0,arrayStringWrites=0;
    for(unsigned c=0;c<30000;++c) {
        const char* text=arrayTexts[c%std::size(arrayTexts)];
        InitializeReader(reader,text,std::strlen(text),"native-array-input",uint8_t(c%2),nullptr);
        const int32_t depth=c%37==0?int32_t(c%2):2;Write(reader.b+0x144,depth);
        arrayCache=reader.b+int64_t(depth)*32+0x128;
        const uint8_t type=uint8_t((c/std::size(arrayTexts))%21),group=uint8_t((c/7)%5);
        arrayCache[0]=type;arrayCache[1]=group;Write<uint32_t>(arrayCache+4,c%9);
        Dirty(arrayData.data(),arrayData.size());Dirty(alternateData.data(),alternateData.size());Dirty(arrayOwner.data(),arrayOwner.size());
        Write(arrayOwner.data(),arrayData.data()+256);Write<uint32_t>(arrayOwner.data()+8,c%5);Write<uint32_t>(arrayOwner.data()+12,12);
        Write<void*>(arrayCache+0x10,group==2?static_cast<void*>(arrayOwner.data()):static_cast<void*>(arrayData.data()+256));
        Write<void*>(arrayCache+0x18,alternateData.data()+64);
        reader.b[0x148]=13;Write(reader.b+0x158,arrayData.data()+512);Write(reader.b+0x160,alternateData.data()+512);
        Write(reader.b+0x144,depth);
        for(unsigned i=0;i<arrayArgs.size();++i)arrayArgs[i]=arrayArguments[(c/5+i)%std::size(arrayArguments)];
        Write<int32_t>(reader.b+0xd68,int32_t(c%4));Write(reader.b+0xd70,arrayArgs.data());Write<int32_t>(reader.b+0xd78,-3);
        Write(reader.b+0xd80,"ArrayAlias");arrayAlternative=alternateData.data()+256;arrayContext=alternateData.data()+640;
        arrayMutation=(c/11)%10;const uint32_t operation=(c/13)%5;
        arraySaved=arrayData;arrayAlternateSaved=alternateData;arrayOwnerSaved=arrayOwner;savedReader=reader;
        arrayCalls.clear();fatal=false;fatalText.clear();tse::simd::setcsr(0x1f80);
        if(!sigsetjmp(failureJump,1))nativeAssignArray(&reader,operation);
        arrayExpected=arrayData;arrayAlternateExpected=alternateData;arrayOwnerExpected=arrayOwner;expectedReader=reader;
        const auto expectedCalls=arrayCalls;const bool expectedFatal=fatal;const auto expectedFatalText=fatalText;
        arrayData=arraySaved;alternateData=arrayAlternateSaved;arrayOwner=arrayOwnerSaved;reader=savedReader;
        arrayCalls.clear();fatal=false;fatalText.clear();tse::simd::setcsr(0x1f80);
        if(!sigsetjmp(failureJump,1))AssignArray(reader,operation,arrayServices);
        checks+=6;
        if(arrayData!=arrayExpected || alternateData!=arrayAlternateExpected || arrayOwner!=arrayOwnerExpected ||
           std::memcmp(&reader,&expectedReader,sizeof reader) || fatal!=expectedFatal || fatalText!=expectedFatalText || arrayCalls!=expectedCalls) {
            std::printf("FAIL array root%u type%u group%u op%u mutation%u depth%d reader+%zx data+%zx alt+%zx owner+%zx calls%zu/%zu fatal%d/%d %s/%s\n",
                c,type,group,operation,arrayMutation,depth,Difference(reader.b,expectedReader.b,sizeof reader),
                Difference(arrayData.data(),arrayExpected.data(),arrayData.size()),Difference(alternateData.data(),arrayAlternateExpected.data(),alternateData.size()),
                Difference(arrayOwner.data(),arrayOwnerExpected.data(),arrayOwner.size()),arrayCalls.size(),expectedCalls.size(),fatal,expectedFatal,
                fatalText.c_str(),expectedFatalText.c_str());return 1;
        }
        ++arrayRoots;arrayFatals+=fatal;arraySubstitutions+=Read<int32_t>(reader.b+0xd78)!=Read<int32_t>(savedReader.b+0xd78);
        for(const auto& call:arrayCalls) {arrayResets+=call.kind==1;arrayAppends+=call.kind==2;arrayWarnings+=call.kind==5;arrayStringWrites+=call.kind==4;}
    }
    if(!arrayResets || !arrayAppends || !arrayWarnings || !arraySubstitutions || !arrayStringWrites) {std::puts("FAIL array root coverage");return 1;}
    exe.patch_jump(0x3151b60,reinterpret_cast<void*>(&NativeAssignFatal));
    exe.patch_jump(0x314fc00,reinterpret_cast<void*>(&NativeWarning));
    //Original storage/clear/copy bodies; only actual heap allocation/free are required providers.
    std::memcpy(exe.at(0x30c9440),originalStringFieldCode.data(),originalStringFieldCode.size());
    exe.patch_jump(0x312bd60,reinterpret_cast<void*>(&NativeStringStorageAllocate));
    exe.patch_jump(0x312c2f0,reinterpret_cast<void*>(&NativeStringStorageFree));
    using ClearStringFn=void(MSABI*)(void*,void*);
    using SetStringFn=void(MSABI*)(void*,const char*,uint32_t,uint32_t,void*,void*);
    const auto nativeClearString=reinterpret_cast<ClearStringFn>(exe.at(0x30986a0));
    const auto nativeSetString=reinterpret_cast<SetStringFn>(exe.at(0x30c9440));
    alignas(8) std::array<uint8_t,256> scalarStringField,scalarStringSaved,scalarStringExpected;
    std::array<uint8_t,2048> scalarStringText,scalarTextSaved,scalarTextExpected;
    std::array<uint8_t,1024> scalarStringAllocation,scalarAllocationSaved,scalarAllocationExpected;
    storingStringField=scalarStringField.data();storingStringText=scalarStringText.data();
    uint64_t stringClears=0,stringSets=0,stringStorageFrees=0,stringStorageAllocations=0,stringStorageAliases=0,stringWrappedLengths=0;
    for(unsigned c=0;c<200000;++c) {
        Dirty(scalarStringField.data(),scalarStringField.size());Dirty(scalarStringText.data(),scalarStringText.size());
        Dirty(scalarStringAllocation.data(),scalarStringAllocation.size());
        const bool set=c&1;
        const uint32_t length=c%97==0?UINT32_MAX:c%129;
        const uint32_t hash=uint32_t(Random());
        const bool raw=length==UINT32_MAX?false:(c/2)%2;
        if(c%7==0)for(unsigned i=0;i<scalarStringText.size();++i) {
            constexpr char pattern[]="\\n\\q\\\\\\t";
            scalarStringText[i]=uint8_t(pattern[i%(sizeof(pattern)-1)]);
        }
        switch(c%5) {
            case 0:Write<void*>(scalarStringField.data(),nullptr);break;
            case 1:Write<uint64_t>(scalarStringField.data(),0x8000000000000000ull|uint64_t(c));break;
            case 2:Write(scalarStringField.data(),scalarStringAllocation.data()+100);break;
            case 3:Write(scalarStringField.data(),scalarStringField.data()+24);break;
            default:Write(scalarStringField.data(),scalarStringText.data()+5);break;
        }
        stringStorageAllocation=(c/2)%5==0?static_cast<void*>(scalarStringAllocation.data()):
            static_cast<void*>(scalarStringField.data()+((c/2)%5-1)*8);
        stringStorageMutation=(c/3)%8;
        void* heap=scalarStringField.data()+64;
        const char* text=length?reinterpret_cast<const char*>(scalarStringText.data()):reinterpret_cast<const char*>(1);
        scalarStringSaved=scalarStringField;scalarTextSaved=scalarStringText;scalarAllocationSaved=scalarStringAllocation;
        stringStorageCalls.clear();
        if(set)nativeSetString(scalarStringField.data(),text,length,hash,heap,raw?static_cast<void*>(exe.at(0x3153ed0)):exe.at(0x3153f40));
        else nativeClearString(scalarStringField.data(),heap);
        const auto expectedCalls=stringStorageCalls;
        scalarStringExpected=scalarStringField;scalarTextExpected=scalarStringText;scalarAllocationExpected=scalarStringAllocation;
        scalarStringField=scalarStringSaved;scalarStringText=scalarTextSaved;scalarStringAllocation=scalarAllocationSaved;
        stringStorageCalls.clear();
        if(set)SetString(scalarStringField.data(),text,length,hash,heap,raw,stringStorageServices);
        else ClearString(scalarStringField.data(),heap,stringStorageServices);
        checks+=5;
        if(scalarStringField!=scalarStringExpected || scalarStringText!=scalarTextExpected ||
           scalarStringAllocation!=scalarAllocationExpected || stringStorageCalls!=expectedCalls) {
            std::printf("FAIL string storage%u set%d len%u raw%d mutation%u field+%zx text+%zx allocation+%zx calls%zu/%zu\n",
                c,set,length,raw,stringStorageMutation,Difference(scalarStringField.data(),scalarStringExpected.data(),scalarStringField.size()),
                Difference(scalarStringText.data(),scalarTextExpected.data(),scalarStringText.size()),
                Difference(scalarStringAllocation.data(),scalarAllocationExpected.data(),scalarStringAllocation.size()),
                stringStorageCalls.size(),expectedCalls.size());return 1;
        }
        stringClears+=!set;stringSets+=set;
        for(const auto& call:stringStorageCalls) {stringStorageFrees+=call.kind==1;stringStorageAllocations+=call.kind==0;}
        stringStorageAliases+=set && (c/2)%5;stringWrappedLengths+=set && length==UINT32_MAX;
    }
    //Whole original312cc30+platform wrappers; only mandatory backend/OS providers are controlled.
    std::memcpy(exe.at(0x312cc30),originalHeapInitialize.data(),originalHeapInitialize.size());
    unsigned heapImports=0;
    for(const auto& [name,address]:exe.iat) {
        if(address==exe.base+0x529a928) {exe.set_import(name,reinterpret_cast<void*>(&NativeHeapThreadId));++heapImports;}
        if(address==exe.base+0x529a6b8) {exe.set_import(name,reinterpret_cast<void*>(&NativeHeapCriticalSection));++heapImports;}
    }
    if(heapImports!=2) {std::puts("FAIL native heap platform imports");return 1;}
    using HeapFn=bool(MSABI*)(Heap*,void*,uint64_t,const char*,uint32_t,uint64_t,void*,int32_t);
    const auto nativeHeap=reinterpret_cast<HeapFn>(exe.at(0x312cc30));
    struct HeapFixture {std::array<uint8_t,16> before;Heap heap;std::array<uint8_t,24> after;};
    HeapFixture heapFixture,heapSaved,heapExpected;
    heapTypes=reinterpret_cast<const uint8_t**>(exe.at(0x837c688));heapLimit=reinterpret_cast<uint32_t*>(exe.at(0xa019448));
    const HeapState heapState{heapTypes,*heapLimit};
    initializingHeap=&heapFixture.heap;
    std::array<uint8_t,512> heapMemory,heapMemorySaved,heapMemoryExpected;
    std::array<const uint8_t*,5> savedHeapTypes,expectedHeapTypes;
    decltype(heapMetadata) savedHeapMetadata,expectedHeapMetadata;
    uint64_t heapRoots=0,heapReserves=0,heapCriticalSections=0,heapThreadIds=0,heapBackends=0,heapSnapshots=0;
    uint64_t heapFailures=0,heapMode4=0,heapAliases=0,heapMutations=0;
    constexpr uint64_t heapSizes[]={0,1,0xffff,0x100000,0x100001,0x7fffffff,0x80000000,
        0xffffffff,0x100000003,0x7fffffffffffffff,0x80000000ffffffff,0xffffffffffffffff};
    constexpr uint64_t heapAlignments[]={0,1,7,8,9,16,0x7fffffff,0x80000000,0xffffffff,
        0x100000003,0x10000000f,0x7fffffffffffffff,0x8000000000000000,0xffffffffffffffff};
    for(unsigned c=0;c<200000;++c) {
        Dirty(&heapFixture,sizeof heapFixture);Dirty(heapMemory.data(),heapMemory.size());Dirty(heapMetadata.data(),sizeof heapMetadata);
        for(unsigned i=0;i<heapMetadata.size();++i) {
            Write(heapMetadata[i].data(),i==6?reinterpret_cast<void*>(&NativeHeapAlternateInitialize):reinterpret_cast<void*>(&NativeHeapInitialize));
            Write(heapMetadata[i].data()+0x48,c%7==0?nullptr:reinterpret_cast<void*>(&NativeHeapReserve));
            Write(heapMetadata[i].data()+0x58,i==5?nullptr:i==6?reinterpret_cast<void*>(&NativeHeapAlternateSnapshot):reinterpret_cast<void*>(&NativeHeapSnapshot));
        }
        for(unsigned i=0;i<5;++i)heapTypes[i]=heapMetadata[i].data();
        const int32_t mode=c%5;
        *heapLimit=uint32_t((c/5)%3);
        void* memory=c%3==0?nullptr:c%3==1?static_cast<void*>(heapMemory.data()+3):static_cast<void*>(heapFixture.heap.b+0x70);
        const uint64_t bytes=heapSizes[(c/3)%std::size(heapSizes)],alignment=heapAlignments[(c/7)%std::size(heapAlignments)];
        const uint32_t flags=uint32_t(Random());
        const char* name=c%11==0?reinterpret_cast<const char*>(heapFixture.heap.b+0xd8):"Actual Settings heap";
        void* parent=c%13==0?static_cast<void*>(heapFixture.heap.b+0x48):static_cast<void*>(heapMemory.data()+8);
        heapReserve=c%23==0?UINT64_MAX:c%29==0?0xffff:c%31==0?0x10000:Random();
        heapThreadValue=Random();heapReserveMutation=(c/17)%5;heapPlatformMutation=(c/23)%4;
        heapBackendMutation=(c/31)%7;heapSnapshotMutation=(c/37)%8;heapBackendSuccess=(c/3)%4!=0;
        heapSnapshotBase=c%17==0?nullptr:c%17==1?static_cast<void*>(heapFixture.heap.b+0x38):static_cast<void*>(heapMemory.data()+7);
        //Nullable reserve type is legal here because the actual final mode4 backend remains present.
        if(!mode && *heapLimit && !memory && c%19==0)heapTypes[1]=nullptr;
        heapSaved=heapFixture;heapMemorySaved=heapMemory;savedHeapMetadata=heapMetadata;
        const uint32_t savedLimit=*heapLimit;
        std::copy_n(heapTypes,5,savedHeapTypes.begin());heapCalls.clear();
        const bool expected=nativeHeap(&heapFixture.heap,memory,bytes,name,flags,alignment,parent,mode);
        heapExpected=heapFixture;heapMemoryExpected=heapMemory;expectedHeapMetadata=heapMetadata;
        const uint32_t expectedLimit=*heapLimit;
        std::copy_n(heapTypes,5,expectedHeapTypes.begin());const auto expectedCalls=heapCalls;
        heapFixture=heapSaved;heapMemory=heapMemorySaved;heapMetadata=savedHeapMetadata;*heapLimit=savedLimit;
        std::copy(savedHeapTypes.begin(),savedHeapTypes.end(),heapTypes);heapCalls.clear();
        const bool got=InitializeHeap(heapFixture.heap,memory,bytes,name,flags,alignment,parent,mode,heapState,heapServices);
        checks+=7;
        if(got!=expected || std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture) || heapMemory!=heapMemoryExpected ||
           heapMetadata!=expectedHeapMetadata || *heapLimit!=expectedLimit ||
           !std::equal(expectedHeapTypes.begin(),expectedHeapTypes.end(),heapTypes) || heapCalls!=expectedCalls) {
            std::printf("FAIL heap initialize%u mode%d memory%p bytes%llx alignment%llx flags%x mutation%u/%u/%u/%u result%d/%d heap+%zx calls%zu/%zu\n",
                c,mode,memory,(unsigned long long)bytes,(unsigned long long)alignment,flags,heapReserveMutation,
                heapPlatformMutation,heapBackendMutation,heapSnapshotMutation,got,expected,
                Difference(reinterpret_cast<uint8_t*>(&heapFixture),reinterpret_cast<uint8_t*>(&heapExpected),sizeof heapFixture),
                heapCalls.size(),expectedCalls.size());return 1;
        }
        ++heapRoots;heapFailures+=!got;heapMode4+=!mode && Read<int32_t>(heapFixture.heap.b+0x60)==4;
        heapAliases+=memory==heapFixture.heap.b+0x70 || parent==heapFixture.heap.b+0x48;
        heapMutations+=heapReserveMutation || heapPlatformMutation || heapBackendMutation || heapSnapshotMutation;
        for(const auto& call:heapCalls) {
            heapReserves+=call.kind==0;heapCriticalSections+=call.kind==1;heapThreadIds+=call.kind==2;
            heapBackends+=call.kind==3;heapSnapshots+=call.kind==4;
        }
    }
    if(!heapMode4 || !heapSnapshots || !heapFailures || !heapCriticalSections || !heapReserves) {
        std::puts("FAIL heap initializer branch coverage");return 1;
    }
    uint64_t configuredHeaps=0,configuredHeapChecks=0,configuredHeapFailures=0,configuredHeapReserves=0;
    {
        //312cb60 is the DDL fallback heap path. Reuse312cc30 with null backing, retaining both original312cb60/312d3b0 bodies.
        const auto beforeFixture=heapFixture;const auto beforeMemory=heapMemory;const auto beforeMetadata=heapMetadata;
        const auto beforeCalls=heapCalls;const uint32_t beforeLimit=*heapLimit;const uint64_t beforeRng=state;
        std::array<const uint8_t*,5> beforeTypes;std::copy_n(heapTypes,5,beforeTypes.begin());
        const auto beforeReserve=heapReserve,beforeThread=heapThreadValue;const auto beforeSnapshot=heapSnapshotBase;
        const auto beforeReserveMutation=heapReserveMutation,beforePlatformMutation=heapPlatformMutation;
        const auto beforeBackendMutation=heapBackendMutation,beforeSnapshotMutation=heapSnapshotMutation;
        const bool beforeSuccess=heapBackendSuccess;
        using ConfigureFn=bool(MSABI*)(Heap*,uint64_t,const char*,uint32_t,uint64_t,void*,int32_t);
        const auto configure=reinterpret_cast<ConfigureFn>(exe.at(0x312cb60));
        for(unsigned c=0;c<20000;++c) {
            Dirty(&heapFixture,sizeof heapFixture);Dirty(heapMemory.data(),heapMemory.size());Dirty(heapMetadata.data(),sizeof heapMetadata);
            for(unsigned i=0;i<heapMetadata.size();++i) {
                Write(heapMetadata[i].data(),i==6?reinterpret_cast<void*>(&NativeHeapAlternateInitialize):reinterpret_cast<void*>(&NativeHeapInitialize));
                Write(heapMetadata[i].data()+0x48,c%7==0?nullptr:reinterpret_cast<void*>(&NativeHeapReserve));
                Write(heapMetadata[i].data()+0x58,i==5?nullptr:i==6?reinterpret_cast<void*>(&NativeHeapAlternateSnapshot):reinterpret_cast<void*>(&NativeHeapSnapshot));
            }
            for(unsigned i=0;i<5;++i)heapTypes[i]=heapMetadata[i].data();
            const int32_t mode=c%5;*heapLimit=(c/5)%3;
            const uint64_t bytes=heapSizes[(c/3)%std::size(heapSizes)],alignment=heapAlignments[(c/7)%std::size(heapAlignments)];
            const uint32_t flags=uint32_t(Random());
            const char* name=c%11==0?reinterpret_cast<const char*>(heapFixture.heap.b+0xd8):"DDL Default Fallback Heap";
            void* parent=c%13==0?static_cast<void*>(heapFixture.heap.b+0x48):static_cast<void*>(heapMemory.data()+8);
            heapReserve=c%23==0?UINT64_MAX:c%29==0?0xffff:c%31==0?0x10000:Random();
            heapThreadValue=Random();heapReserveMutation=(c/17)%5;heapPlatformMutation=(c/23)%4;
            heapBackendMutation=(c/31)%7;heapSnapshotMutation=(c/37)%8;heapBackendSuccess=(c/3)%4!=0;
            heapSnapshotBase=c%17==0?nullptr:c%17==1?static_cast<void*>(heapFixture.heap.b+0x38):static_cast<void*>(heapMemory.data()+7);
            if(!mode && *heapLimit && c%19==0)heapTypes[1]=nullptr;
            heapSaved=heapFixture;heapMemorySaved=heapMemory;savedHeapMetadata=heapMetadata;const uint32_t savedLimit=*heapLimit;
            std::copy_n(heapTypes,5,savedHeapTypes.begin());heapCalls.clear();
            const bool expected=configure(&heapFixture.heap,bytes,name,flags,alignment,parent,mode);
            heapExpected=heapFixture;heapMemoryExpected=heapMemory;expectedHeapMetadata=heapMetadata;const uint32_t expectedLimit=*heapLimit;
            std::copy_n(heapTypes,5,expectedHeapTypes.begin());const auto expectedCalls=heapCalls;
            heapFixture=heapSaved;heapMemory=heapMemorySaved;heapMetadata=savedHeapMetadata;*heapLimit=savedLimit;
            std::copy(savedHeapTypes.begin(),savedHeapTypes.end(),heapTypes);heapCalls.clear();
            const bool got=InitializeHeap(heapFixture.heap,nullptr,bytes,name,flags,alignment,parent,mode,heapState,heapServices);
            configuredHeapChecks+=7;
            if(got!=expected || std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture) || heapMemory!=heapMemoryExpected ||
               heapMetadata!=expectedHeapMetadata || *heapLimit!=expectedLimit ||
               !std::equal(expectedHeapTypes.begin(),expectedHeapTypes.end(),heapTypes) || heapCalls!=expectedCalls) {
                std::printf("FAIL DDL heap configure%u mode%d bytes%llx align%llx flags%x result%d/%d heap+%zx calls%zu/%zu\n",
                    c,mode,(unsigned long long)bytes,(unsigned long long)alignment,flags,got,expected,
                    Difference(reinterpret_cast<uint8_t*>(&heapFixture),reinterpret_cast<uint8_t*>(&heapExpected),sizeof heapFixture),
                    heapCalls.size(),expectedCalls.size());return 1;
            }
            ++configuredHeaps;configuredHeapFailures+=!got;
            for(const auto& call:heapCalls)configuredHeapReserves+=call.kind==0;
        }
        heapFixture=beforeFixture;heapMemory=beforeMemory;heapMetadata=beforeMetadata;heapCalls=beforeCalls;*heapLimit=beforeLimit;
        std::copy(beforeTypes.begin(),beforeTypes.end(),heapTypes);state=beforeRng;
        heapReserve=beforeReserve;heapThreadValue=beforeThread;heapSnapshotBase=beforeSnapshot;
        heapReserveMutation=beforeReserveMutation;heapPlatformMutation=beforePlatformMutation;
        heapBackendMutation=beforeBackendMutation;heapSnapshotMutation=beforeSnapshotMutation;heapBackendSuccess=beforeSuccess;
    }
    if(!configuredHeapFailures || !configuredHeapReserves)return 1;
    //Actual retained TLSF roots and all seven free-list helpers execute unchanged in the original.
    exe.patch_jump(0x741160,reinterpret_cast<void*>(&NativeArenaDiagnostic));
    using ArenaInitFn=void*(MSABI*)(void*,uint64_t);
    using ArenaAllocateFn=void*(MSABI*)(void*,uint64_t,uint64_t);
    using ArenaFreeFn=void(MSABI*)(void*,void*);
    using ArenaSizeFn=uint64_t(MSABI*)(const void*);
    const auto nativeArenaInitialize=reinterpret_cast<ArenaInitFn>(exe.at(0x3136100));
    const auto nativeArenaAllocate=reinterpret_cast<ArenaAllocateFn>(exe.at(0x3136430));
    const auto nativeArenaFree=reinterpret_cast<ArenaFreeFn>(exe.at(0x3136300));
    const auto nativeArenaSize=reinterpret_cast<ArenaSizeFn>(exe.at(0x3135cd0));
    alignas(64) std::array<uint8_t,0x11000> arenaBytes,arenaSaved,arenaExpected;
    uint64_t arenaInits=0,arenaErrors=0,arenaChains=0,arenaAllocations=0,arenaAllocationFailures=0,arenaFrees=0,arenaNullFrees=0;
    constexpr uint64_t arenaSizes[]={0,1,0x1998,0x19a8,0x19b0,0x19c0,0x1a00,0x2000,0x4000,0x10000,
        UINT64_MAX,0x100002000,0x8000000000000000};
    for(unsigned c=0;c<10000;++c) {
        Dirty(arenaBytes.data(),arenaBytes.size());
        void* memory=arenaBytes.data()+32+(c%8);
        const uint64_t bytes=arenaSizes[(c/8)%std::size(arenaSizes)];
        arenaSaved=arenaBytes;arenaNotices.clear();
        void* expected=nativeArenaInitialize(memory,bytes);arenaExpected=arenaBytes;
        const auto expectedNotices=arenaNotices;arenaBytes=arenaSaved;arenaNotices.clear();
        void* got=InitializeArena(memory,bytes,arenaServices);checks+=3;
        if(got!=expected || arenaBytes!=arenaExpected || arenaNotices!=expectedNotices) {
            std::printf("FAIL arena initialize%u memory%p bytes%llx return%p/%p buffer+%zx notices%zu/%zu\n",
                c,memory,(unsigned long long)bytes,got,expected,
                Difference(arenaBytes.data(),arenaExpected.data(),arenaBytes.size()),arenaNotices.size(),expectedNotices.size());return 1;
        }
        ++arenaInits;arenaErrors+=arenaNotices.size();
    }
    for(unsigned c=0;c<2000;++c) {
        Dirty(arenaBytes.data(),arenaBytes.size());
        void* arena=arenaBytes.data()+32+(c%4)*8;
        const uint64_t bytes=c%2?0x8000:0x10000;
        arenaSaved=arenaBytes;arenaNotices.clear();void* expected=nativeArenaInitialize(arena,bytes);
        arenaExpected=arenaBytes;arenaBytes=arenaSaved;
        void* got=InitializeArena(arena,bytes,arenaServices);checks+=2;
        if(got!=expected || arenaBytes!=arenaExpected || !arenaNotices.empty()) {
            std::printf("FAIL arena chain initialization%u\n",c);return 1;
        }
        std::vector<void*> live;
        for(unsigned step=0;step<160;++step) {
            const bool free=step>120 || (Random()%3==0);
            if(free) {
                const size_t index=live.empty()?0:Random()%live.size();
                void* allocation=live.empty()?nullptr:live[index];
                arenaSaved=arenaBytes;nativeArenaFree(arena,allocation);arenaExpected=arenaBytes;
                arenaBytes=arenaSaved;FreeArena(arena,allocation);checks+=1;
                if(arenaBytes!=arenaExpected) {
                    std::printf("FAIL arena free%u/%u allocation%p buffer+%zx\n",c,step,allocation,
                        Difference(arenaBytes.data(),arenaExpected.data(),arenaBytes.size()));return 1;
                }
                ++arenaFrees;arenaNullFrees+=!allocation;
                if(allocation)live.erase(live.begin()+index);
            } else {
                uint64_t alignment=step%13==0?0:uint64_t(1)<<(Random()%11);
                uint64_t request=1+Random()%8192;
                if(step%11==0)request=0;
                if(step%17==0)request=0x100000000ull;
                if(step%19==0)request=0xffffffffull;
                //312bd60 rejects zero before the backend. TLSF's alignment>8 path
                //requires a positive adjusted size; malformed requests split0 and
                //overwrite their size with the previous-block pointer in the original.
                if(!request || request>0xffffffffull)alignment=8;
                arenaSaved=arenaBytes;expected=nativeArenaAllocate(arena,alignment,request);arenaExpected=arenaBytes;
                const uint64_t expectedSize=nativeArenaSize(expected);
                arenaBytes=arenaSaved;got=AllocateArena(arena,alignment,request);checks+=3;
                if(got!=expected || arenaBytes!=arenaExpected || ArenaSize(got)!=expectedSize) {
                    std::printf("FAIL arena allocate%u/%u alignment%llu bytes%llu return%p/%p buffer+%zx size%llu/%llu\n",
                        c,step,(unsigned long long)alignment,(unsigned long long)request,got,expected,
                        Difference(arenaBytes.data(),arenaExpected.data(),arenaBytes.size()),
                        (unsigned long long)ArenaSize(got),(unsigned long long)expectedSize);return 1;
                }
                ++arenaAllocations;arenaAllocationFailures+=!got;
                if(got) {
                    live.push_back(got);
                    //Retain user data between allocator calls; never write beyond the native size.
                    const size_t touch=std::min<uint64_t>(expectedSize,128);
                    std::memset(got,uint8_t(c+step),touch);
                }
            }
        }
        for(void* allocation:live) {
            arenaSaved=arenaBytes;nativeArenaFree(arena,allocation);arenaExpected=arenaBytes;
            arenaBytes=arenaSaved;FreeArena(arena,allocation);checks+=1;++arenaFrees;
            if(arenaBytes!=arenaExpected) {std::printf("FAIL arena final release%u\n",c);return 1;}
        }
        ++arenaChains;
    }
    if(!arenaAllocationFailures || !arenaFrees || !arenaErrors) {std::puts("FAIL arena lifecycle coverage");return 1;}
    //Full original mode1 backend and312cc30 now compose actual TLSF, not controlled allocators.
    exe.patch_jump(0x312bfa0,reinterpret_cast<void*>(&NativeBackendBacking));
    exe.patch_jump(0x312c3e0,reinterpret_cast<void*>(&NativeBackendFreeBacking));
    using BackendInitFn=bool(MSABI*)(Heap*,void*,uint64_t);
    using BackendResetFn=void(MSABI*)(Heap*);
    using BackendSnapshotFn=void(MSABI*)(Heap*,uint8_t*);
    using BackendAllocateFn=void*(MSABI*)(Heap*,uint64_t,const char*,uint64_t);
    using BackendFreeFn=void(MSABI*)(Heap*,void*);
    using RecordAllocateFn=void(MSABI*)(Heap*,void*,uint64_t,bool);
    using RecordFreeFn=void(MSABI*)(Heap*,uint64_t);
    const auto nativeBackendInitialize=reinterpret_cast<BackendInitFn>(exe.at(0x31310e0));
    const auto nativeBackendReset=reinterpret_cast<BackendResetFn>(exe.at(0x31311e0));
    const auto nativeBackendDestroy=reinterpret_cast<BackendResetFn>(exe.at(0x3131190));
    const auto nativeBackendSnapshot=reinterpret_cast<BackendSnapshotFn>(exe.at(0x3131320));
    const auto nativeBackendAllocate=reinterpret_cast<BackendAllocateFn>(exe.at(0x3131210));
    const auto nativeBackendFree=reinterpret_cast<BackendFreeFn>(exe.at(0x3131260));
    const auto nativeRecordAllocate=reinterpret_cast<RecordAllocateFn>(exe.at(0x312c720));
    const auto nativeRecordFree=reinterpret_cast<RecordFreeFn>(exe.at(0x312c170));
    tlsfReserveCallback=exe.at(0x3131310);tlsfInitializeCallback=exe.at(0x31310e0);tlsfSnapshotCallback=exe.at(0x3131320);
    std::array<uint8_t,72> backendSnapshot,backendSnapshotSaved,backendSnapshotExpected;
    uint64_t backendInits=0,backendRootInits=0,backendFailures=0,backendResets=0,backendDestroys=0;
    uint64_t backendBackings=0,backendBackingFrees=0,backendSnapshots=0,backendSnapshotAliases=0,backendOperations=0,backendRecords=0;
    initializingHeap=&heapFixture.heap;
    for(unsigned c=0;c<10000;++c) {
        Dirty(&heapFixture,sizeof heapFixture);Dirty(arenaBytes.data(),arenaBytes.size());Dirty(backendSnapshot.data(),backendSnapshot.size());
        const bool root=c&1;
        void* memory=c%3==0?nullptr:arenaBytes.data()+32+(c%4)*8;
        if(!root && memory && c%17==0)memory=static_cast<uint8_t*>(memory)+1;
        const uint64_t bytes=c%2?0x8000:0x10000;
        Write<const char*>(heapFixture.heap.b+0x38,c%7==0?nullptr:"Settings Native Backend");
        backendMemory=arenaBytes.data()+32+(c%4)*8;backendBytes=c%2?0x10000:0x8000;
        backendSucceeds=c%11!=0;backendMutation=(c/13)%4;
        heapPlatformMutation=0;heapThreadValue=Random();heapTypes[1]=exe.at(0xa019d10);
        heapSaved=heapFixture;arenaSaved=arenaBytes;heapCalls.clear();backingCalls.clear();arenaNotices.clear();
        const bool expected=root?nativeHeap(&heapFixture.heap,memory,bytes,"Settings Heap",0x2040,8,nullptr,1):
            nativeBackendInitialize(&heapFixture.heap,memory,bytes);
        heapExpected=heapFixture;arenaExpected=arenaBytes;const auto expectedCalls=backingCalls;
        const auto expectedHeapCalls=heapCalls;const auto expectedNotices=arenaNotices;
        heapFixture=heapSaved;arenaBytes=arenaSaved;heapCalls.clear();backingCalls.clear();arenaNotices.clear();
        const bool got=root?InitializeHeap(heapFixture.heap,memory,bytes,"Settings Heap",0x2040,8,nullptr,1,heapState,tlsfServices):
            InitializeTlsfHeap(heapFixture.heap,memory,bytes,backingServices);
        checks+=5;
        if(got!=expected || std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture) || arenaBytes!=arenaExpected ||
           backingCalls!=expectedCalls || heapCalls!=expectedHeapCalls || arenaNotices!=expectedNotices) {
            std::printf("FAIL TLSF backend initialize%u root%d return%d/%d heap+%zx arena+%zx calls%zu/%zu\n",c,root,got,expected,
                Difference(reinterpret_cast<uint8_t*>(&heapFixture),reinterpret_cast<uint8_t*>(&heapExpected),sizeof heapFixture),
                Difference(arenaBytes.data(),arenaExpected.data(),arenaBytes.size()),backingCalls.size(),expectedCalls.size());return 1;
        }
        ++backendInits;backendRootInits+=root;backendFailures+=!got;
        for(const auto& call:backingCalls)backendBackings+=call.kind==0;
        if(got) {
            heapSaved=heapFixture;arenaSaved=arenaBytes;arenaNotices.clear();nativeBackendReset(&heapFixture.heap);
            heapExpected=heapFixture;arenaExpected=arenaBytes;const auto expectedResetNotices=arenaNotices;
            heapFixture=heapSaved;arenaBytes=arenaSaved;arenaNotices.clear();ResetTlsfHeap(heapFixture.heap,backingServices);checks+=3;
            if(std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture) || arenaBytes!=arenaExpected || arenaNotices!=expectedResetNotices) {
                std::printf("FAIL TLSF backend reset%u\n",c);return 1;
            }
            ++backendResets;
        }
        uint8_t* snapshot=c%4==0?heapFixture.heap.b+0x78:c%4==1?heapFixture.heap.b+0xd8:c%4==2?heapFixture.heap.b+0xe0:backendSnapshot.data();
        heapSaved=heapFixture;backendSnapshotSaved=backendSnapshot;
        nativeBackendSnapshot(&heapFixture.heap,snapshot);heapExpected=heapFixture;backendSnapshotExpected=backendSnapshot;
        heapFixture=heapSaved;backendSnapshot=backendSnapshotSaved;SnapshotTlsfHeap(heapFixture.heap,std::span<uint8_t,72>(snapshot,72));checks+=2;
        if(std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture) || backendSnapshot!=backendSnapshotExpected) {
            std::printf("FAIL TLSF backend snapshot%u\n",c);return 1;
        }
        ++backendSnapshots;backendSnapshotAliases+=snapshot!=backendSnapshot.data();
        heapSaved=heapFixture;backingCalls.clear();nativeBackendDestroy(&heapFixture.heap);
        heapExpected=heapFixture;const auto expectedFrees=backingCalls;heapFixture=heapSaved;backingCalls.clear();
        DestroyTlsfHeap(heapFixture.heap,backingServices);checks+=2;
        if(std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture) || backingCalls!=expectedFrees) {
            std::printf("FAIL TLSF backend destroy%u\n",c);return 1;
        }
        ++backendDestroys;for(const auto& call:backingCalls)backendBackingFrees+=call.kind==1;
    }
    for(unsigned c=0;c<100000;++c) {
        Dirty(&heapFixture,sizeof heapFixture);heapSaved=heapFixture;
        const bool allocate=c%3;
        void* allocation=c%5==0?nullptr:c%5==1?reinterpret_cast<void*>(1):heapFixture.heap.b+0x80;
        const uint64_t bytes=Random();const bool skip=(c/5)%2;
        if(allocate)nativeRecordAllocate(&heapFixture.heap,allocation,bytes,skip);else nativeRecordFree(&heapFixture.heap,bytes);
        heapExpected=heapFixture;heapFixture=heapSaved;
        if(allocate)RecordHeapAllocation(heapFixture.heap,allocation,bytes,skip);else RecordHeapFree(heapFixture.heap,bytes);
        ++checks;++backendRecords;
        if(std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture)) {std::printf("FAIL TLSF accounting%u\n",c);return 1;}
    }
    for(unsigned c=0;c<1000;++c) {
        Dirty(&heapFixture,sizeof heapFixture);Dirty(arenaBytes.data(),arenaBytes.size());
        void* memory=arenaBytes.data()+32+(c%4)*8;
        InitializeTlsfHeap(heapFixture.heap,memory,0x10000,backingServices);
        std::vector<void*> live;
        for(unsigned step=0;step<64;++step) {
            const bool release=step>40 || step%3==2;
            heapSaved=heapFixture;arenaSaved=arenaBytes;
            if(release) {
                const size_t index=live.empty()?0:Random()%live.size();
                void* allocation=live.empty()?nullptr:live[index];
                nativeBackendFree(&heapFixture.heap,allocation);heapExpected=heapFixture;arenaExpected=arenaBytes;
                heapFixture=heapSaved;arenaBytes=arenaSaved;FreeTlsfHeap(heapFixture.heap,allocation);
                if(allocation)live.erase(live.begin()+index);
            } else {
                const uint64_t bytes=1+Random()%4096,alignment=uint64_t(1)<<(3+Random()%6);
                void* expected=nativeBackendAllocate(&heapFixture.heap,bytes,"Native DDL",alignment);
                heapExpected=heapFixture;arenaExpected=arenaBytes;heapFixture=heapSaved;arenaBytes=arenaSaved;
                void* got=AllocateTlsfHeap(heapFixture.heap,bytes,alignment);
                if(got!=expected) {std::printf("FAIL TLSF backend allocation pointer%u/%u\n",c,step);return 1;}
                if(got)live.push_back(got);
            }
            checks+=2;++backendOperations;
            if(std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture) || arenaBytes!=arenaExpected) {
                std::printf("FAIL TLSF backend operation%u/%u release%d heap+%zx arena+%zx\n",c,step,release,
                    Difference(reinterpret_cast<uint8_t*>(&heapFixture),reinterpret_cast<uint8_t*>(&heapExpected),sizeof heapFixture),
                    Difference(arenaBytes.data(),arenaExpected.data(),arenaBytes.size()));return 1;
            }
        }
        if(!live.empty()) {std::puts("FAIL TLSF backend release coverage");return 1;}
    }
    std::memcpy(exe.at(0x312bd60),originalAllocateHeap.data(),originalAllocateHeap.size());
    std::memcpy(exe.at(0x312c2f0),originalFreeHeap.data(),originalFreeHeap.size());
    unsigned allocationImports=0;
    for(const auto& [name,address]:exe.iat) {
        if(address==exe.base+0x529a6c8) {exe.set_import(name,reinterpret_cast<void*>(&NativeAllocationLock));++allocationImports;}
        if(address==exe.base+0x529a6c0) {exe.set_import(name,reinterpret_cast<void*>(&NativeAllocationUnlock));++allocationImports;}
    }
    if(allocationImports!=2) {std::puts("FAIL native allocation lock imports");return 1;}
    exe.patch_jump(0x3132850,reinterpret_cast<void*>(&NativePoolAllocate));
    exe.patch_jump(0x31329a0,reinterpret_cast<void*>(&NativePoolFree));
    exe.patch_jump(0x31322f0,reinterpret_cast<void*>(&NativePoolSize));
    exe.patch_jump(0x307ec20,reinterpret_cast<void*>(&NativeAllocationRandom));
    exe.patch_jump(0x3133850,reinterpret_cast<void*>(&NativeAllocationPattern));
    exe.patch_jump(0x312c060,reinterpret_cast<void*>(&NativeAllocationFailure));
    using AllocateHeapFn=void*(MSABI*)(Heap*,uint64_t,const char*,uint64_t);
    using HeapSizeFn=uint64_t(MSABI*)(Heap*,void*);
    using HeapContainsFn=bool(MSABI*)(Heap*,void*);
    const auto nativeAllocateHeap=reinterpret_cast<AllocateHeapFn>(exe.at(0x312bd60));
    const auto nativeFreeHeap=reinterpret_cast<BackendFreeFn>(exe.at(0x312c2f0));
    const auto nativeHeapSize=reinterpret_cast<HeapSizeFn>(exe.at(0x312c640));
    const auto nativeHeapContains=reinterpret_cast<HeapContainsFn>(exe.at(0x312ce60));
    originalBackendAllocate=nativeBackendAllocate;originalBackendFree=nativeBackendFree;
    alignas(8) std::array<uint8_t,0x80> allocationType;
    std::memcpy(allocationType.data(),exe.at(0xa019d10),allocationType.size());
    Write(allocationType.data()+0x18,reinterpret_cast<void*>(&NativeAllocationBackend));
    Write(allocationType.data()+0x20,reinterpret_cast<void*>(&NativeFreeBackend));
    Write(allocationType.data()+0x30,reinterpret_cast<void*>(&NativeContainsBackend));
    Write(allocationType.data()+0x38,reinterpret_cast<void*>(&NativeSizeBackend));
    const HeapAllocationState allocationState{exe.ref<uint8_t>(0xc1b1290),reinterpret_cast<const char*>(exe.at(0x837c6d0))};
    uint64_t heapAllocationRoots=0,heapAllocationReleases=0,heapAllocationNulls=0,heapAllocationQueries=0,heapAllocationControlled=0;
    constexpr uint32_t allocationFlags[]={0,0x40,0x2040,0x800,0x1000,0x1800,1,2,4,8,3,5,9,0x204b,0x1847,0x180f};
    actualAllocationBackend=true;
    for(unsigned c=0;c<1000;++c) {
        Dirty(&heapFixture,sizeof heapFixture);Dirty(arenaBytes.data(),arenaBytes.size());
        allocatingHeap=&heapFixture.heap;
        void* memory=arenaBytes.data()+32+(c%4)*8;
        InitializeTlsfHeap(*allocatingHeap,memory,0x10000,backingServices);
        Write(allocatingHeap->b,allocationType.data());Write<uint64_t>(allocatingHeap->b+0x40,8);
        Write<void*>(allocatingHeap->b+0x48,nullptr);Write<void*>(allocatingHeap->b+0x50,nullptr);
        Write(allocatingHeap->b+0x64,allocationFlags[c%std::size(allocationFlags)]);
        Write<int32_t>(allocatingHeap->b+0x60,c%7==0?4:1);
        Write<uint32_t>(allocatingHeap->b+0xb0,0);Write<uint64_t>(allocatingHeap->b+0xc8,0);
        allocationState.failed=uint8_t(Random());allocationRandomValue=uint32_t(Random());
        std::vector<void*> live;
        for(unsigned step=0;step<64;++step) {
            const bool release=step>40 || step%3==2;
            heapSaved=heapFixture;arenaSaved=arenaBytes;const uint8_t savedFailure=allocationState.failed;
            allocationCalls.clear();
            if(release) {
                const size_t index=live.empty()?0:Random()%live.size();void* allocation=live.empty()?nullptr:live[index];
                nativeFreeHeap(allocatingHeap,allocation);heapExpected=heapFixture;arenaExpected=arenaBytes;
                const auto expectedCalls=allocationCalls;const uint8_t expectedFailure=allocationState.failed;
                heapFixture=heapSaved;arenaBytes=arenaSaved;allocationState.failed=savedFailure;allocationCalls.clear();
                FreeHeap(*allocatingHeap,allocation,allocationServices);checks+=3;
                if(std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture) || arenaBytes!=arenaExpected ||
                   allocationCalls!=expectedCalls || allocationState.failed!=expectedFailure) {
                    std::printf("FAIL whole heap free%u/%u flags%x calls%zu/%zu heap+%zx arena+%zx\n",c,step,allocationFlags[c%16],
                        allocationCalls.size(),expectedCalls.size(),Difference(reinterpret_cast<uint8_t*>(&heapFixture),reinterpret_cast<uint8_t*>(&heapExpected),sizeof heapFixture),
                        Difference(arenaBytes.data(),arenaExpected.data(),arenaBytes.size()));return 1;
                }
                ++heapAllocationReleases;if(allocation)live.erase(live.begin()+index);
            } else {
                const uint64_t bytes=step%13==0?0:1+Random()%4096;
                const uint64_t alignment=step%5==0?0:uint64_t(1)<<(3+Random()%6);
                const char* name=step%7==0?nullptr:"Settings allocation";
                void* expected=nativeAllocateHeap(allocatingHeap,bytes,name,alignment);
                const uint64_t expectedSize=nativeHeapSize(allocatingHeap,expected);
                heapExpected=heapFixture;arenaExpected=arenaBytes;const auto expectedCalls=allocationCalls;
                const uint8_t expectedFailure=allocationState.failed;
                heapFixture=heapSaved;arenaBytes=arenaSaved;allocationState.failed=savedFailure;allocationCalls.clear();
                void* got=AllocateHeap(*allocatingHeap,bytes,name,alignment,allocationState,allocationServices);
                const uint64_t gotSize=HeapAllocationSize(*allocatingHeap,got,allocationServices);checks+=5;
                if(got!=expected || gotSize!=expectedSize || std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture) || arenaBytes!=arenaExpected ||
                   allocationCalls!=expectedCalls || allocationState.failed!=expectedFailure) {
                    std::printf("FAIL whole heap allocation%u/%u flags%x bytes%llu alignment%llu pointer%p/%p size%llu/%llu heap+%zx arena+%zx calls%zu/%zu\n",
                        c,step,allocationFlags[c%16],(unsigned long long)bytes,(unsigned long long)alignment,got,expected,
                        (unsigned long long)gotSize,(unsigned long long)expectedSize,
                        Difference(reinterpret_cast<uint8_t*>(&heapFixture),reinterpret_cast<uint8_t*>(&heapExpected),sizeof heapFixture),
                        Difference(arenaBytes.data(),arenaExpected.data(),arenaBytes.size()),allocationCalls.size(),expectedCalls.size());return 1;
                }
                ++heapAllocationRoots;++heapAllocationQueries;heapAllocationNulls+=!got;
                if(got) {live.push_back(got);std::memset(got,uint8_t(step),std::min<uint64_t>(gotSize,128));}
            }
        }
        if(!live.empty()) {std::puts("FAIL whole heap release coverage");return 1;}
    }
    std::array<Heap,2> routingHeaps,routingSaved,routingExpected;
    actualAllocationBackend=false;allocationResult=arenaBytes.data()+512;allocationSizeValue=0x900;
    for(unsigned c=0;c<20000;++c) {
        Dirty(routingHeaps.data(),sizeof routingHeaps);Dirty(arenaBytes.data(),arenaBytes.size());
        allocatingHeap=&routingHeaps[0];
        for(auto& heap:routingHeaps) {
            Write(heap.b,allocationType.data());Write<uint64_t>(heap.b+0x40,8);
            Write<void*>(heap.b+0x48,c%5==0?arenaBytes.data()+16:nullptr);Write<void*>(heap.b+0x50,nullptr);
            Write(heap.b+0x64,uint32_t((c%2?0x40:0)|(c%3?0x200:0)));
            Write<uint64_t>(heap.b+0x58,(c/7)%3==0?0:0x2000);
            Write(heap.b+0xb0,uint32_t(c%4));Write<uint64_t>(heap.b+0xc8,0);
        }
        if(c%7==0)Write(routingHeaps[0].b+0x50,&routingHeaps[1]);
        allocationBackendFails=(c/4)%2;allocationPoolSucceeds=(c/11)%2;allocationMember=(c/13)%2;
        void* allocation=c%17==0?nullptr:allocationResult;
        const uint64_t bytes=c%19==0?0:64+(c%257);const char* name=c%23==0?nullptr:"Routed DDL";
        const uint64_t alignment=c%13==0?0:16;
        allocationState.failed=uint8_t(Random());const uint8_t savedFailure=allocationState.failed;
        routingSaved=routingHeaps;arenaSaved=arenaBytes;allocationCalls.clear();uint64_t expected=0;
        switch(c%4) {
            case 0:expected=reinterpret_cast<uintptr_t>(nativeAllocateHeap(allocatingHeap,bytes,name,alignment));break;
            case 1:nativeFreeHeap(allocatingHeap,allocation);break;
            case 2:expected=nativeHeapSize(allocatingHeap,allocation);break;
            default:expected=nativeHeapContains(allocatingHeap,allocation);break;
        }
        routingExpected=routingHeaps;arenaExpected=arenaBytes;const auto expectedCalls=allocationCalls;
        const uint8_t expectedFailure=allocationState.failed;
        routingHeaps=routingSaved;arenaBytes=arenaSaved;allocationState.failed=savedFailure;allocationCalls.clear();uint64_t got=0;
        switch(c%4) {
            case 0:got=reinterpret_cast<uintptr_t>(AllocateHeap(*allocatingHeap,bytes,name,alignment,allocationState,allocationServices));break;
            case 1:FreeHeap(*allocatingHeap,allocation,allocationServices);break;
            case 2:got=HeapAllocationSize(*allocatingHeap,allocation,allocationServices);break;
            default:got=HeapContains(*allocatingHeap,allocation,allocationServices);break;
        }
        checks+=5;++heapAllocationControlled;
        if(got!=expected || std::memcmp(routingHeaps.data(),routingExpected.data(),sizeof routingHeaps) || arenaBytes!=arenaExpected ||
           allocationCalls!=expectedCalls || allocationState.failed!=expectedFailure) {
            std::printf("FAIL whole heap routing%u operation%u return%llx/%llx calls%zu/%zu heaps+%zx\n",c,c%4,
                (unsigned long long)got,(unsigned long long)expected,allocationCalls.size(),expectedCalls.size(),
                Difference(reinterpret_cast<uint8_t*>(routingHeaps.data()),reinterpret_cast<uint8_t*>(routingExpected.data()),sizeof routingHeaps));return 1;
        }
    }
    //Whole30a40a0/30a44e0 and leaf entry/scope/spin helpers stay original.
    //The actual GS TLS read uses retained test storage; only page/heap/CRT services are controlled.
    contextLifeGlobals=exe.at(0xc14df60);
    auto* contextLifeConfig=exe.at(0xc1c47f4);
    auto* contextPageBytes=exe.at(0x837c948);
    ContextLifecycleState contextLifecycle{
        exe.ref<uint32_t>(0xc1c47f4),exe.ref<uint64_t>(0x837c948),exe.ref<uint8_t>(0xc1c47f8),
        exe.ref<uint64_t>(0x837c930),exe.ref<void*>(0xc1c4800),
        exe.ref<uint8_t*>(0xc14df68),exe.ref<uint64_t*>(0xc14df70),exe.ref<uint32_t>(0xc14df78),exe.ref<int32_t>(0xc14df7c),
        exe.ref<void*>(0xc14df80),exe.ref<uint8_t>(0xc14df88),exe.ref<Heap>(0xc14dfb0),exe.ref<int32_t>(0xc14e498),
        exe.at(0xc14df98),exe.at(0x837a4d0),exe.at(0x837b668),exe.at(0x5291400)};
    contextLife=&contextLifecycle;
    exe.patch_jump(0x3133e00,reinterpret_cast<void*>(&NativeContextPages));
    exe.patch_jump(0x3134090,reinterpret_cast<void*>(&NativeContextPagesFree));
    exe.patch_jump(0x50673c8,reinterpret_cast<void*>(&NativeContextBegin));
    exe.patch_jump(0x506735c,reinterpret_cast<void*>(&NativeContextEnd));
    exe.patch_jump(0x50678b8,reinterpret_cast<void*>(&NativeContextRegister));
    exe.patch_jump(0x312bc80,reinterpret_cast<void*>(&NativeContextConstruct));
    exe.patch_jump(0x312cb60,reinterpret_cast<void*>(&NativeContextConfigure));
    exe.patch_jump(0x312c1b0,reinterpret_cast<void*>(&NativeContextDestroy));
    using ContextInit=void(MSABI*)(void* const*);
    using ContextDestroy=void(MSABI*)();
    const auto nativeContextInit=reinterpret_cast<ContextInit>(exe.at(0x30a40a0));
    const auto nativeContextDestroy=reinterpret_cast<ContextDestroy>(exe.at(0x30a44e0));
    alignas(64) std::array<uint8_t,128> contextTeb{};
    std::array<void*,4> contextTls{};contextTls[2]=contextLifeThread.data();
    Write(contextTeb.data()+0x58,contextTls.data());
    const uint32_t oldTlsIndex=exe.ref<uint32_t>(0xc349cf0);exe.ref<uint32_t>(0xc349cf0)=2;
    uint64_t priorGs=0;
    if(syscall(SYS_arch_prctl,ARCH_GET_GS,&priorGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,contextTeb.data()))std::abort();
    struct RestoreContextGs {uint64_t prior;~RestoreContextGs(){if(syscall(SYS_arch_prctl,ARCH_SET_GS,prior))std::abort();}} restoreContextGs{priorGs};
    std::array<uint8_t,0x540> contextLifeSaved,contextLifeExpected;
    std::array<uint8_t,0x14> contextConfigSaved,contextConfigExpected;
    std::array<uint8_t,64> contextForeign,contextForeignSaved,contextForeignExpected;
    constexpr int32_t staticGuards[]={-1,0,1,10,INT32_MIN,INT32_MAX};
    uint64_t contextInitializations=0,contextDestructions=0,contextFaults=0,contextStaticBegins=0,
        contextConstructs=0,contextFallbackConfigurations=0,contextOwnedReleases=0,contextArgumentAliases=0;
    for(unsigned c=0;c<60000;++c) {
        Dirty(contextLifeGlobals,contextLifeSaved.size());Dirty(contextLifeConfig,contextConfigSaved.size());
        Dirty(contextLifeMemory.data(),contextLifeMemory.size());Dirty(contextForeign.data(),contextForeign.size());
        Write<uint32_t>(contextLifeConfig,c%17);
        const uint64_t pageBytes=c%97==0?0:c%13==0?1:c%7==0?64:4096;
        Write(contextPageBytes,pageBytes);Write<uint64_t>(exe.at(0x837c930),uint64_t(c)*0x1000);
        Write<uint8_t>(contextLifeConfig+4,uint8_t(c%4!=0));Write<void*>(contextLifeConfig+12,contextForeign.data()+16);
        contextLifecycle.entries=contextLifeMemory.data()+32;
        contextLifecycle.threadIds=reinterpret_cast<uint64_t*>(contextLifeMemory.data()+40);
        contextLifecycle.count=int32_t(c%17);
        contextLifecycle.fallback=c%3==0?nullptr:c%3==1?static_cast<void*>(contextForeign.data()):static_cast<void*>(&contextLifecycle.defaultHeap);
        contextLifecycle.owned=uint8_t(c%3);
        contextLifecycle.staticGuard=staticGuards[(c/3)%std::size(staticGuards)];
        Write(contextLifeThread.data()+0x160,staticGuards[(c/7)%std::size(staticGuards)]);
        void* provided=c%5==0?contextForeign.data()+32:nullptr;
        void* const* argument=c%11==0?&contextLifecycle.fallback:&provided;
        const bool initialize=(c&1)==0;contextLifeMutation=(c/2)%10;contextLifeAlreadyInitialized=c%7==0;
        std::memcpy(contextLifeSaved.data(),contextLifeGlobals,contextLifeSaved.size());
        std::memcpy(contextConfigSaved.data(),contextLifeConfig,contextConfigSaved.size());
        const auto memorySaved=contextLifeMemory;contextForeignSaved=contextForeign;
        contextLifeCalls.clear();contextLifeBegins=0;divisionFault=0;
        if(!sigsetjmp(failureJump,1)) {if(initialize)nativeContextInit(argument);else nativeContextDestroy();}
        const bool expectedFault=divisionFault;const auto expectedCalls=contextLifeCalls;
        const uint64_t expectedPageBytes=Read<uint64_t>(contextPageBytes);
        const unsigned expectedBegins=contextLifeBegins;
        std::memcpy(contextLifeExpected.data(),contextLifeGlobals,contextLifeExpected.size());
        std::memcpy(contextConfigExpected.data(),contextLifeConfig,contextConfigExpected.size());
        const auto memoryExpected=contextLifeMemory;contextForeignExpected=contextForeign;
        std::memcpy(contextLifeGlobals,contextLifeSaved.data(),contextLifeSaved.size());
        std::memcpy(contextLifeConfig,contextConfigSaved.data(),contextConfigSaved.size());
        Write(contextPageBytes,pageBytes);contextLifeMemory=memorySaved;contextForeign=contextForeignSaved;
        contextLifeCalls.clear();contextLifeBegins=0;divisionFault=0;
        if(!sigsetjmp(failureJump,1)) {
            if(initialize)InitializeContexts(argument,contextLifecycle,contextLifeServices);
            else DestroyContexts(contextLifecycle,contextLifeServices);
        }
        checks+=9;
        if(bool(divisionFault)!=expectedFault || contextLifeCalls!=expectedCalls || contextLifeBegins!=expectedBegins ||
           std::memcmp(contextLifeGlobals,contextLifeExpected.data(),contextLifeExpected.size()) ||
           std::memcmp(contextLifeConfig,contextConfigExpected.data(),contextConfigExpected.size()) ||
           contextLifeMemory!=memoryExpected || contextForeign!=contextForeignExpected || Read<uint64_t>(contextPageBytes)!=expectedPageBytes) {
            std::printf("FAIL context lifetime%u init%d mutation%u globals+%zx memory+%zx calls%zu/%zu fault%d/%d\n",
                c,initialize,contextLifeMutation,Difference(contextLifeGlobals,contextLifeExpected.data(),contextLifeExpected.size()),
                Difference(contextLifeMemory.data(),memoryExpected.data(),memoryExpected.size()),contextLifeCalls.size(),expectedCalls.size(),bool(divisionFault),expectedFault);
            return 1;
        }
        contextInitializations+=initialize;contextDestructions+=!initialize;contextFaults+=expectedFault;
        contextStaticBegins+=expectedBegins;contextArgumentAliases+=initialize && c%11==0;
        for(const auto& call:expectedCalls) {contextConstructs+=call.kind==5;contextFallbackConfigurations+=call.kind==6;contextOwnedReleases+=call.kind==8;}
    }
    exe.ref<uint32_t>(0xc349cf0)=oldTlsIndex;
    if(!contextConstructs || contextStaticBegins<=contextConstructs || !contextFallbackConfigurations || !contextOwnedReleases) {
        std::puts("FAIL context lifecycle coverage");return 1;
    }
    //3153f00 executes its original CALL/setjmp branches; only required OS RtlUnwind is controlled.
    const auto ntdll=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ntdll.dll");
    exe.set_import("vcruntime140.dll!__intrinsic_setjmp",reinterpret_cast<void*>(ntdll.export_va("_setjmp")));
    exe.set_import("vcruntime140.dll!longjmp",reinterpret_cast<void*>(ntdll.export_va("longjmp")));
    ntdll.patch_jump(0x37800,reinterpret_cast<void*>(&NativeParserUnwind));
    parserNativeJump=reinterpret_cast<NativeJumpFn>(ntdll.export_va("longjmp"));
    parserNativeRestore=reinterpret_cast<NativeJumpFn>(ntdll.at(0x10d70));parserJumpBuffer=exe.at(0xc1b3770);
    parserNativeBody=nativeParseAll;
    using SaveRegistersFn=int64_t(MSABI*)(void*,void*);
    const auto saveRegisters=reinterpret_cast<SaveRegistersFn>(ntdll.export_va("_setjmp"));
    const auto hardwareControl=[&] {
        alignas(16) uint8_t saved[0x100];saveRegisters(saved,nullptr);
        return Read<uint32_t>(saved+0x58)&0xffc0;  //Native longjmp does not update portable SIMD's control shadow.
    };
    exe.patch_jump(0x3152290,reinterpret_cast<void*>(&NativeStatementSelect));
    exe.patch_jump(0x31525b0,reinterpret_cast<void*>(&NativeStatementAssignment));
    exe.patch_jump(0x3151b60,reinterpret_cast<void*>(&NativeFatal));
    profiles={ProfileHash("game",4),ProfileHash("final",5),ProfileHash("i30",3)};std::sort(profiles.begin(),profiles.end());
    *statementProfileCount=profiles.size();std::memcpy(statementProfiles,profiles.data(),profiles.size()*4);
    using RunParserFn=bool(MSABI*)(void*,Reader*);
    using ParseBufferFn=bool(MSABI*)(Reader*,void*,void*);
    using LoadBufferFn=int32_t(MSABI*)(const char*,uint64_t,const char*,void*,void*,uint8_t,void*);
    const auto nativeRunParser=reinterpret_cast<RunParserFn>(exe.at(0x3153f00));
    const auto nativeParseBuffer=reinterpret_cast<ParseBufferFn>(exe.at(0x3151c30));
    const auto nativeLoadBuffer=reinterpret_cast<LoadBufferFn>(exe.at(0x3154060));
    constexpr const char* parseTexts[]={"","Root = 1","?game Root = 2","?!game Root = 2","?missing Root = 1",
        "Root { Child = 1 }","Root { Child = 1 } }","?","?! Root = 1","Root . = 2","Root = 3 ?game Other = 4",
        "Root { Child = 1","=","?game","Root = \"x\""};
    uint64_t parseRoots=0,parseBoundRoots=0,parseLoads=0,parseFailures=0,parseRestoreCalls=0;
    for(unsigned c=0;c<30000;++c) {
        const char* text=parseTexts[(c/3)%std::size(parseTexts)];
        const uint8_t mode=uint8_t(c);const uint32_t csr=0x1f80|((c/3)%2?0x40:0)|((c/7)%2?0x8000:0);
        void* map=c%5?nullptr:static_cast<void*>(arrayData.data()+16);
        void* heap=c%7?arrayData.data()+32:nullptr;
        void* context=c%11?nullptr:static_cast<void*>(arrayData.data()+48);
        const char* filename=c%2?"native.cfg":"dir.with.dot/input";
        InitializeReader(reader,text,std::strlen(text),filename,mode,context);
        const unsigned family=c%3;statementMutation=(c/9)%9;savedReader=reader;
        statementCalls.clear();fatal=false;fatalText.clear();parserUnwinds=0;parserRunMode=1;tse::simd::setcsr(csr);
        int32_t expected;
        if(family==0)expected=nativeRunParser(reinterpret_cast<void*>(&NativeRunBody),&reader);
        else if(family==1)expected=nativeParseBuffer(&reader,map,heap);
        else expected=nativeLoadBuffer(text,std::strlen(text),filename,map,heap,mode,context);
        expectedReader=reader;const auto expectedCalls=statementCalls;const bool expectedFatal=fatal;
        const auto expectedFatalText=fatalText;const unsigned expectedUnwinds=parserUnwinds;
        const uint32_t expectedCsr=hardwareControl();
        reader=savedReader;statementCalls.clear();fatal=false;fatalText.clear();parserUnwinds=0;parserRunMode=2;tse::simd::setcsr(csr);
        int32_t got;
        if(family==0)got=RunParser(&PortRunBody,reader,&statementServices);
        else if(family==1)got=ParseBuffer(reader,map,heap,statementServices);
        else got=LoadBuffer(text,std::strlen(text),filename,map,heap,mode,context,statementServices);
        checks+=7;
        if(got!=expected || fatal!=expectedFatal || fatalText!=expectedFatalText || statementCalls!=expectedCalls ||
           (family!=2 && std::memcmp(&reader,&expectedReader,sizeof reader)) || (tse::simd::getcsr()&0xffc0)!=expectedCsr ||
           hardwareControl()!=expectedCsr ||
           expectedUnwinds!=unsigned(expectedFatal)) {
            std::printf("FAIL parser boundary%u family%u return%d/%d fatal%d/%d reader+%zx calls%zu/%zu csr%x/%x unwinds%u\n",
                c,family,got,expected,fatal,expectedFatal,Difference(reader.b,expectedReader.b,sizeof reader),
                statementCalls.size(),expectedCalls.size(),tse::simd::getcsr()&0xffc0,expectedCsr,expectedUnwinds);return 1;
        }
        parseRoots+=family==0;parseBoundRoots+=family==1;parseLoads+=family==2;parseFailures+=fatal;parseRestoreCalls+=expectedUnwinds;
    }
    parserRunMode=0;tse::simd::setcsr(savedCsr);
    if(!parseFailures || !parseRestoreCalls) {std::puts("FAIL parser boundary failure coverage");return 1;}
    //The complete decoded installed stream reaches actual Scene scalars without fabricated bindings for other containers.
    std::memcpy(exe.at(0x3152290),originalExpressionCode.data(),originalExpressionCode.size());
    std::memcpy(exe.at(0x31525b0),originalAssignmentCode.data(),originalAssignmentCode.size());
    std::memcpy(exe.at(0x3152fe0),originalNamedIndexCode.data(),originalNamedIndexCode.size());
    std::memcpy(exe.at(0x3150510),originalArrayCode.data(),originalArrayCode.size());
    selectorMutation=0;expressionMutation=0;assignmentMutation=0;
    SceneSettings parsedScene;SettingsParser sceneParser(*registryCount,registryTable,*statementProfileCount,statementProfiles);
    Container sceneContainer{"Scene",&parsedScene,const_cast<uint8_t*>(sceneType),nullptr};
    ContainerEntry sceneEntry{NameHash("Scene"),0,&sceneContainer};
    *registryCount=1;registryTable=&sceneEntry;
    const int32_t actorMaxIndex=FieldIndex(sceneType,NameHash("ActorMax"));
    if(actorMaxIndex<0) {std::puts("FAIL installed ActorMax metadata");return 1;}
    const auto* actorMaxField=FieldAddress(sceneType,uint32_t(actorMaxIndex),parsedScene.b);
    const char* installedProfile=reinterpret_cast<const char*>(exe.at(0x52f48e8));
    if(installedSettings.projectProfile()!=installedProfile) {std::puts("FAIL installed Settings profile source");return 1;}
    constexpr uint8_t nativeProfileCall[]{0x48,0x8d,0x0d};
    if(std::memcmp(exe.at(0x37329f),nativeProfileCall,3) ||
       uint64_t(exe.base+0x3732a6)+int64_t(exe.ref<int32_t>(0x3732a2))!=uint64_t(installedProfile)) {
        std::puts("FAIL source installed profile pointer");return 1;
    }
    const char* sourceProfiles[]={"windows","final","nixxes","prod","spider-man2","game",installedProfile};
    uint64_t sceneParses=0,sceneParseWarnings=0,sourceNoticePointers=0;int32_t installedActorMax=0;
    for(unsigned c=0;c<16;++c) {
        profiles.clear();
        for(unsigned p=0;p<std::size(sourceProfiles);++p)if(c%8!=p+1)profiles.push_back(ProfileHash(sourceProfiles[p],std::strlen(sourceProfiles[p])));
        std::sort(profiles.begin(),profiles.end());
        *statementProfileCount=profiles.size();std::memcpy(statementProfiles,profiles.data(),profiles.size()*4);
        ConstructSceneSettings(parsedScene);ResetSceneSettings(parsedScene);
        const auto sceneSaved=parsedScene;
        fatal=false;fatalText.clear();notices.clear();parserRunMode=1;tse::simd::setcsr(0x1f80);
        sceneContainer.metadata=const_cast<uint8_t*>(sceneType);
        const int32_t expected=nativeLoadBuffer(reinterpret_cast<const char*>(decoded.data()),embeddedSize,"embedded",nullptr,nullptr,c/8,nullptr);
        const auto sceneExpected=parsedScene;const auto expectedNotices=notices;
        const bool expectedFatal=fatal;const auto expectedText=fatalText;
        parsedScene=sceneSaved;fatal=false;fatalText.clear();notices.clear();parserRunMode=2;tse::simd::setcsr(0x1f80);
        sceneContainer.metadata=const_cast<void*>(installedSettings.sceneSelectorMetadata());
        const int32_t got=LoadBuffer(reinterpret_cast<const char*>(installedSettings.text().data()),installedSettings.text().size(),"embedded",nullptr,nullptr,c/8,nullptr,sceneParser);
        auto sourceNotices=notices;
        for(auto& notice:sourceNotices) {
            //The loader owns a different allocation: compare exact source offset/extent/content, not its address.
            const uintptr_t begin=reinterpret_cast<uintptr_t>(installedSettings.text().data()),address=reinterpret_cast<uintptr_t>(notice.name);
            if(address>=begin && address-begin<installedSettings.text().size()) {
                const uint64_t offset=address-begin;
                if(notice.length>installedSettings.text().size()-offset || std::memcmp(notice.name,decoded.data()+offset,notice.length)) {
                    std::puts("FAIL installed Scene notice source extent/content");return 1;
                }
                notice.name=reinterpret_cast<const char*>(decoded.data()+offset);++sourceNoticePointers;
            }
        }
        checks+=6;
        if(got!=expected || std::memcmp(&parsedScene,&sceneExpected,sizeof parsedScene) || sourceNotices!=expectedNotices || fatal!=expectedFatal || fatalText!=expectedText ||
           installedSettings.actorMax(parsedScene)!=Read<int32_t>(actorMaxField)) {
            std::printf("FAIL installed Scene parse%u result%d/%d scene+%zx warnings%zu/%zu fatal%d/%d\n",c,got,expected,
                Difference(parsedScene.b,sceneExpected.b,sizeof parsedScene),notices.size(),expectedNotices.size(),fatal,expectedFatal);return 1;
        }
        if(c==8)installedActorMax=Read<int32_t>(actorMaxField);
        std::printf("settings installed Scene case%u result%d ActorMax%d warnings%zu fatal%d\n",c,got,Read<int32_t>(actorMaxField),notices.size(),fatal);
        ++sceneParses;sceneParseWarnings+=notices.size();
    }
    //Full installed text now composes original nested type registry/selector/enum/number writers.
    //Only AssetManager is registered in this proof; other containers retain native missing notices.
    AssetManagerSettings parsedAssets;
    SettingsParser assetParser(*registryCount,registryTable,*statementProfileCount,statementProfiles);
    assetParser.typeRegistry=&nativeRegistry;
    Container assetContainer{"AssetManager",&parsedAssets,exe.at(0x9ffca60),nullptr};
    ContainerEntry assetEntry{NameHash("AssetManager"),0,&assetContainer};
    *registryCount=1;registryTable=&assetEntry;
    const auto nativeAssetCtor=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x2fdfe50));
    const auto nativeAssetDefaults=reinterpret_cast<bool(MSABI*)(void*)>(exe.at(0x2fe0880));
    alignas(8) std::array<uint8_t,64> assetContext{};
    struct AssetDefaultsEnv final : AssetSettingsEnv {
        [[noreturn]] void Fatal(Reader&,const char*) override {std::abort();}
        [[noreturn]] void DivisionFault(Reader&) override {std::abort();}
        void* Allocate(void*,uint64_t,const char*,uint32_t) override {std::abort();}
        void Free(void*,void*) override {std::abort();}
        void* DefaultContext() override {std::abort();}  //native caller supplies the actual retained context in this fixture
    } assetDefaultsEnv;
    uint64_t assetParses=0,assetWarnings=0;int32_t installedActorAssets=0;
    const auto* nativeAssetType=exe.at(0x9ffca60);const auto* nativeAssetLeaf=exe.at(0x9ffc910);
    const int32_t actorAssetIndex=FieldIndex(nativeAssetType,NameHash("Actor"));
    const int32_t maxCountIndex=FieldIndex(nativeAssetLeaf,NameHash("MaxCount"));
    if(actorAssetIndex<0 || maxCountIndex<0 ||
       FieldAddress(nativeAssetType,uint32_t(actorAssetIndex),exe.at(0xc143090))!=exe.at(0xc143118)) {
        std::puts("FAIL original asset capacity table/schema linkage");return 1;
    }
    for(unsigned c=0;c<16;++c) {
        profiles.clear();
        for(unsigned p=0;p<std::size(sourceProfiles);++p)if(c%8!=p+1)profiles.push_back(ProfileHash(sourceProfiles[p],std::strlen(sourceProfiles[p])));
        std::sort(profiles.begin(),profiles.end());*statementProfileCount=profiles.size();
        std::memcpy(statementProfiles,profiles.data(),profiles.size()*4);
        std::memset(&parsedAssets,0,sizeof parsedAssets);nativeAssetCtor(&parsedAssets);
        Write(parsedAssets.b+0x168,assetContext.data());nativeAssetDefaults(&parsedAssets);
        const auto savedAssets=parsedAssets;
        std::memset(&nativeRegistry,0,sizeof nativeRegistry);mapMutation=0;allocationFails=false;
        nativeTypeRegister(nullptr,const_cast<uint8_t*>(nativeAssetType));nativeTypeRegister(nullptr,const_cast<uint8_t*>(nativeAssetLeaf));
        assetContainer.metadata=const_cast<uint8_t*>(nativeAssetType);
        fatal=false;fatalText.clear();notices.clear();parserRunMode=1;tse::simd::setcsr(0x1f80);
        const int32_t expected=nativeLoadBuffer(reinterpret_cast<const char*>(decoded.data()),embeddedSize,"embedded",nullptr,nullptr,c/8,nullptr);
        const auto expectedAssets=parsedAssets;const auto expectedNotices=notices;
        const bool expectedFatal=fatal;const auto expectedText=fatalText;
        std::memset(&parsedAssets,0,sizeof parsedAssets);ConstructAssetManagerSettings(parsedAssets);
        Write(parsedAssets.b+0x168,assetContext.data());ResetAssetManagerSettings(parsedAssets,assetDefaultsEnv);
        if(std::memcmp(&parsedAssets,&savedAssets,sizeof parsedAssets)) {std::puts("FAIL installed asset defaults composition");return 1;}
        std::memset(&nativeRegistry,0,sizeof nativeRegistry);
        RegisterStruct(nativeRegistry,registryStorage,const_cast<void*>(installedSettings.assetManagerSelectorMetadata()),reader,mapServices);
        RegisterStruct(nativeRegistry,registryStorage,const_cast<void*>(installedSettings.assetTypeSelectorMetadata()),reader,mapServices);
        assetContainer.metadata=const_cast<void*>(installedSettings.assetManagerSelectorMetadata());
        fatal=false;fatalText.clear();notices.clear();parserRunMode=2;tse::simd::setcsr(0x1f80);
        const int32_t got=LoadBuffer(reinterpret_cast<const char*>(installedSettings.text().data()),installedSettings.text().size(),"embedded",nullptr,nullptr,c/8,nullptr,assetParser);
        auto sourceNotices=notices;
        for(auto& notice:sourceNotices) {
            const uintptr_t begin=uintptr_t(installedSettings.text().data()),address=uintptr_t(notice.name);
            if(address>=begin && address-begin<installedSettings.text().size()) {
                const uint64_t offset=address-begin;
                if(notice.length>installedSettings.text().size()-offset || std::memcmp(notice.name,decoded.data()+offset,notice.length)) {
                    std::puts("FAIL installed asset notice source extent/content");return 1;
                }
                notice.name=reinterpret_cast<const char*>(decoded.data()+offset);++sourceNoticePointers;
            }
        }
        void* actorField=FieldAddress(nativeAssetType,uint32_t(actorAssetIndex),parsedAssets.b);
        const int32_t capacity=Read<int32_t>(FieldAddress(nativeAssetLeaf,uint32_t(maxCountIndex),actorField));
        checks+=7;
        if(got!=expected || std::memcmp(&parsedAssets,&expectedAssets,sizeof parsedAssets) || sourceNotices!=expectedNotices ||
           fatal!=expectedFatal || fatalText!=expectedText || installedSettings.actorAssetMax(parsedAssets)!=capacity) {
            std::printf("FAIL installed AssetManager parse%u result%d/%d data+%zx notices%zu/%zu fatal%d/%d\n",c,got,expected,
                Difference(parsedAssets.b,expectedAssets.b,sizeof parsedAssets),notices.size(),expectedNotices.size(),fatal,expectedFatal);return 1;
        }
        if(c==8)installedActorAssets=capacity;
        ++assetParses;assetWarnings+=notices.size();
        std::printf("settings installed AssetManager case%u result%d Actor.MaxCount%d warnings%zu fatal%d\n",c,got,capacity,notices.size(),fatal);
    }
    std::printf("settings installed AssetManager:%llu full91265B parses/%llu exact notices0,Actor.MaxCount%d vs Scene.ActorMax%d;required registry/context only in fixture\n",
        (unsigned long long)assetParses,(unsigned long long)assetWarnings,installedActorAssets,installedActorMax);
    parserRunMode=0;tse::simd::setcsr(savedCsr);
    //30f7ef0 profile assembly uses unchanged3154000 +native extension/basename/lowercase bodies.
    //Only actual platform filename, UCRT observer and required system/parser services are boundaries.
    originalBootstrapLower=reinterpret_cast<LowerCaseFn>(crt.export_va("tolower"));
    unsigned bootstrapImports=0;
    for(const auto& [name,address]:exe.iat) {
        if(address==exe.base+0x529a530) {exe.set_import(name,reinterpret_cast<void*>(&NativeBootstrapModule));++bootstrapImports;}
        if(address==exe.base+0x529bc10) {exe.set_import(name,reinterpret_cast<void*>(&NativeBootstrapLower));++bootstrapImports;}
    }
    if(bootstrapImports!=2) {std::puts("FAIL bootstrap platform/ctype IAT contract");return 1;}
    exe.patch_jump(0x31543f0,reinterpret_cast<void*>(&NativeBootstrapSystem));
    exe.patch_jump(0x3154060,reinterpret_cast<void*>(&NativeBootstrapLoad));
    BootstrapState bootstrapState{exe.ref<uint8_t>(0xa022340),exe.ref<uint8_t>(0xc1b3d58),exe.ref<int32_t>(0xc1c3f78),
        reinterpret_cast<uint32_t*>(exe.at(0xc1c3f80)),exe.ref<uint8_t>(0xc1b10a4)};
    bootstrapping=&bootstrapState;
    using NativeBootstrap=void(MSABI*)(const char* const*,int32_t,const char*,uint64_t);
    const auto nativeBootstrap=reinterpret_cast<NativeBootstrap>(exe.at(0x30f7ef0));
    constexpr const char* bootstrapPaths[]={"", "C:\\FOLDER.Ext\\Spider-Man2.ExE", "path/to/SERVER.MODE.EXE", "///",
        "dir.x/NAME", "dir/.hidden", "a\\b../", "a.b/", "./.x", "UPPER.EXE", "name", "\x80\xff.EXE"};
    constexpr const char* bootstrapProfiles[]={"i30", "final", "PROD", "Windows", "nixxes", "", "foo.bar", "Delta", "\x80\xff"};
    std::array<uint8_t,8+64*4> bootstrapSaved,bootstrapExpected;
    std::array<uint8_t,128> bootstrapText;
    uint64_t bootstrapRoots=0,bootstrapModuleFailures=0,bootstrapLowerBytes=0,bootstrapInputProfiles=0,bootstrapGates=0;
    for(unsigned c=0;c<60000;++c) {
        Dirty(bootstrapSaved.data(),bootstrapSaved.size());
        std::memcpy(exe.at(0xc1c3f78),bootstrapSaved.data(),bootstrapSaved.size());
        bootstrapState.profileCount=c%17;
        for(uint32_t i=0;i<64;++i)bootstrapState.profiles[i]=i%3?uint32_t(Random()):ProfileHash("final",5);
        const uint8_t enabled=c%7==0?0:1,initialized=c%11==0?1:0,complete=uint8_t(Random());
        const_cast<uint8_t&>(bootstrapState.enabled)=enabled;const_cast<uint8_t&>(bootstrapState.initialized)=initialized;
        bootstrapState.complete=complete;
        bootstrapModule.fill(char(0x67));
        const char* path=bootstrapPaths[c%std::size(bootstrapPaths)];
        std::memcpy(bootstrapModule.data(),path,std::strlen(path)+1);
        for(unsigned i=0;i<bootstrapNames.size();++i)bootstrapNames[i]=bootstrapProfiles[(c+i)%std::size(bootstrapProfiles)];
        const auto savedNames=bootstrapNames;Dirty(bootstrapText.data(),bootstrapText.size());
        const bool installedSource=c<64;
        const char* installedNames[]{"game",installedProfile};
        const int32_t count=installedSource?2:c%19==0?INT32_MIN:int32_t(c%19)-3;
        const char* const* names=installedSource?installedNames:count<=0?reinterpret_cast<const char* const*>(1):bootstrapNames.data();
        const char* text=installedSource?reinterpret_cast<const char*>(installedSettings.text().data()):c%13==0?nullptr:reinterpret_cast<const char*>(bootstrapText.data());
        const uint64_t bytes=installedSource?installedSettings.text().size():c%17==0?UINT64_MAX:uint64_t(c)*7;
        bootstrapMutation=c%8;bootstrapFilenameAvailable=c%5!=0;
        std::memcpy(bootstrapSaved.data(),exe.at(0xc1c3f78),bootstrapSaved.size());
        bootstrapCalls.clear();bootstrapLowerCalls=0;
        nativeBootstrap(names,count,text,bytes);
        std::memcpy(bootstrapExpected.data(),exe.at(0xc1c3f78),bootstrapExpected.size());
        const auto expectedCalls=bootstrapCalls;const auto expectedNames=bootstrapNames;
        const uint8_t expectedEnabled=bootstrapState.enabled,expectedInitialized=bootstrapState.initialized,expectedComplete=bootstrapState.complete;
        const unsigned expectedLower=bootstrapLowerCalls;
        std::memcpy(exe.at(0xc1c3f78),bootstrapSaved.data(),bootstrapSaved.size());bootstrapNames=savedNames;
        const_cast<uint8_t&>(bootstrapState.enabled)=enabled;const_cast<uint8_t&>(bootstrapState.initialized)=initialized;
        bootstrapState.complete=complete;bootstrapCalls.clear();bootstrapLowerCalls=0;
        if(installedSource)installedSettings.bootstrap(bootstrapState,bootstrapServices);
        else Bootstrap(names,count,text,bytes,bootstrapState,bootstrapServices);
        checks+=7;
        if(std::memcmp(exe.at(0xc1c3f78),bootstrapExpected.data(),bootstrapExpected.size()) ||
           bootstrapCalls!=expectedCalls || bootstrapNames!=expectedNames || bootstrapLowerCalls!=expectedLower ||
           bootstrapState.enabled!=expectedEnabled || bootstrapState.initialized!=expectedInitialized || bootstrapState.complete!=expectedComplete) {
            std::printf("FAIL module bootstrap%u mutation%u profile+%zx calls%zu/%zu lowercase%u/%u\n",
                c,bootstrapMutation,Difference(exe.at(0xc1c3f78),bootstrapExpected.data(),bootstrapExpected.size()),
                bootstrapCalls.size(),expectedCalls.size(),bootstrapLowerCalls,expectedLower);return 1;
        }
        ++bootstrapRoots;bootstrapModuleFailures+=!bootstrapFilenameAvailable;bootstrapLowerBytes+=expectedLower;
        bootstrapInputProfiles+=count>0?count:0;bootstrapGates+=!enabled || initialized;
    }
    if(!bootstrapLowerBytes || !bootstrapModuleFailures || !bootstrapGates) {std::puts("FAIL bootstrap coverage");return 1;}
    //Restore the decoder's endpoint instruction; stop only after its actual30f7ef0 CALL.
    if(*exe.at(0x322e0d0)!=0xc3 || *exe.at(0x322e0ea)!=0x48) {std::puts("FAIL embedded caller endpoints");return 1;}
    *exe.at(0x322e0d0)=0x41;
    constexpr uint8_t embeddedReturn[]{0x41,0xff,0xe7};  //jmp r15; only the slice's return boundary
    std::memcpy(exe.at(0x322e0ea),embeddedReturn,sizeof embeddedReturn);
    if(std::strcmp(installedProfile,"i30")) {std::puts("FAIL installed startup profile identity");return 1;}
    uint64_t embeddedBootstrapRoots=0,embeddedBootstrapBytes=0;
    std::vector<uint8_t> embeddedInput(embeddedSize),embeddedExpected(embeddedSize);
    std::array<uint8_t,32> embeddedKey,embeddedExpectedKey;
    for(unsigned c=0;c<201;++c) {
        embeddedInput=installed;embeddedKey=installedKey;
        if(c) {Dirty(embeddedInput.data(),embeddedInput.size());Dirty(embeddedKey.data(),embeddedKey.size());}
        std::memcpy(exe.at(0xa0282f0),embeddedInput.data(),embeddedInput.size());
        std::memcpy(exe.at(0xa0282d0),embeddedKey.data(),embeddedKey.size());
        Dirty(bootstrapSaved.data(),bootstrapSaved.size());
        std::memcpy(exe.at(0xc1c3f78),bootstrapSaved.data(),bootstrapSaved.size());
        bootstrapState.profileCount=c%9;
        const uint8_t enabled=c==0?1:c%7==0?0:1,initialized=c==0?0:c%11==0?1:0,complete=uint8_t(Random());
        const_cast<uint8_t&>(bootstrapState.enabled)=enabled;const_cast<uint8_t&>(bootstrapState.initialized)=initialized;
        bootstrapState.complete=complete;
        bootstrapModule.fill(char(0x65));const char* path=bootstrapPaths[c==0?1:c%std::size(bootstrapPaths)];
        std::memcpy(bootstrapModule.data(),path,std::strlen(path)+1);
        const auto savedNames=bootstrapNames;
        bootstrapMutation=c%8;bootstrapFilenameAvailable=c==0 || c%5!=0;
        const char* profile=c?bootstrapProfiles[c%std::size(bootstrapProfiles)]:installedProfile;
        std::memcpy(bootstrapSaved.data(),exe.at(0xc1c3f78),bootstrapSaved.size());
        bootstrapCalls.clear();bootstrapLowerCalls=0;
        OriginalEmbeddedBootstrap(exe.base+0x322e066,profile);
        std::memcpy(embeddedExpected.data(),exe.at(0xa0282f0),embeddedExpected.size());
        std::memcpy(embeddedExpectedKey.data(),exe.at(0xa0282d0),embeddedExpectedKey.size());
        std::memcpy(bootstrapExpected.data(),exe.at(0xc1c3f78),bootstrapExpected.size());
        const auto expectedCalls=bootstrapCalls;const auto expectedNames=bootstrapNames;
        const uint8_t expectedEnabled=bootstrapState.enabled,expectedInitialized=bootstrapState.initialized,expectedComplete=bootstrapState.complete;
        const unsigned expectedLower=bootstrapLowerCalls;
        std::memcpy(exe.at(0xa0282f0),embeddedInput.data(),embeddedInput.size());
        std::memcpy(exe.at(0xa0282d0),embeddedKey.data(),embeddedKey.size());
        std::memcpy(exe.at(0xc1c3f78),bootstrapSaved.data(),bootstrapSaved.size());bootstrapNames=savedNames;
        const_cast<uint8_t&>(bootstrapState.enabled)=enabled;const_cast<uint8_t&>(bootstrapState.initialized)=initialized;
        bootstrapState.complete=complete;bootstrapCalls.clear();bootstrapLowerCalls=0;
        BootstrapEmbedded(std::span<uint8_t,0x16481>(exe.at(0xa0282f0),0x16481),exe.ref<std::array<uint8_t,32>>(0xa0282d0),
            profile,bootstrapState,bootstrapServices);
        checks+=9;
        if(std::memcmp(exe.at(0xa0282f0),embeddedExpected.data(),embeddedExpected.size()) ||
           std::memcmp(exe.at(0xa0282d0),embeddedExpectedKey.data(),embeddedExpectedKey.size()) ||
           std::memcmp(exe.at(0xc1c3f78),bootstrapExpected.data(),bootstrapExpected.size()) ||
           bootstrapCalls!=expectedCalls || bootstrapNames!=expectedNames || bootstrapLowerCalls!=expectedLower ||
           bootstrapState.enabled!=expectedEnabled || bootstrapState.initialized!=expectedInitialized || bootstrapState.complete!=expectedComplete) {
            std::printf("FAIL embedded bootstrap%u text+%zx key+%zx profile+%zx calls%zu/%zu\n",c,
                Difference(exe.at(0xa0282f0),embeddedExpected.data(),embeddedExpected.size()),
                Difference(exe.at(0xa0282d0),embeddedExpectedKey.data(),embeddedExpectedKey.size()),
                Difference(exe.at(0xc1c3f78),bootstrapExpected.data(),bootstrapExpected.size()),bootstrapCalls.size(),expectedCalls.size());return 1;
        }
        ++embeddedBootstrapRoots;embeddedBootstrapBytes+=embeddedInput.size()+embeddedKey.size();
    }
    //Append after every retained settings input/RNG. Original312d1a0 and all
    //Allocate/Free/Size/Contains parents stay intact; only declared services are controlled.
    const auto nativeReallocate=reinterpret_cast<void*(MSABI*)(Heap*,uint64_t,const char*,uint64_t,void*)>(exe.at(0x312d1a0));
    uint64_t reallocationRoots=0,reallocationChecks=0,reallocationBackendCalls=0,reallocationFailures=0;
    uint64_t reallocationNullOld=0,reallocationZero=0,reallocationMutations=0;
    actualAllocationBackend=true;
    for(unsigned c=0;c<128;++c) {
        Dirty(&heapFixture,sizeof heapFixture);Dirty(arenaBytes.data(),arenaBytes.size());
        allocatingHeap=&heapFixture.heap;
        InitializeTlsfHeap(*allocatingHeap,arenaBytes.data()+32,0x10000,backingServices);
        Write(allocatingHeap->b,allocationType.data());Write<uint64_t>(allocatingHeap->b+0x40,8);
        Write<void*>(allocatingHeap->b+0x48,nullptr);Write<void*>(allocatingHeap->b+0x50,nullptr);
        Write(allocatingHeap->b+0x64,allocationFlags[c%std::size(allocationFlags)]);
        Write<int32_t>(allocatingHeap->b+0x60,c%7==0?4:1);
        Write<uint32_t>(allocatingHeap->b+0xb0,0);Write<uint64_t>(allocatingHeap->b+0xc8,0);
        allocationState.failed=uint8_t(Random());allocationRandomValue=uint32_t(Random());
        void* current=nullptr;
        for(unsigned step=0;step<24;++step) {
            const uint64_t bytes=step%9==0?0:step%11==0?0x20000:1+Random()%8192;
            const uint64_t alignment=step%5==0?0:uint64_t(1)<<(3+Random()%5);
            const char* name=step%7==0?nullptr:"Dynamic Array Struct Reserve";
            heapSaved=heapFixture;arenaSaved=arenaBytes;const uint8_t savedFailure=allocationState.failed;
            allocationCalls.clear();void* expected=nativeReallocate(allocatingHeap,bytes,name,alignment,current);
            heapExpected=heapFixture;arenaExpected=arenaBytes;const auto expectedCalls=allocationCalls;
            const uint8_t expectedFailure=allocationState.failed;
            heapFixture=heapSaved;arenaBytes=arenaSaved;allocationState.failed=savedFailure;allocationCalls.clear();
            void* got=ReallocateHeap(*allocatingHeap,bytes,name,alignment,current,allocationState,allocationServices);
            if(got!=expected || std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture) || arenaBytes!=arenaExpected ||
               allocationCalls!=expectedCalls || allocationState.failed!=expectedFailure) {
                std::printf("FAIL retained heap reallocation%u/%u flags%x return%p/%p calls%zu/%zu heap+%zx arena+%zx\n",c,step,
                    allocationFlags[c%16],got,expected,allocationCalls.size(),expectedCalls.size(),
                    Difference(reinterpret_cast<uint8_t*>(&heapFixture),reinterpret_cast<uint8_t*>(&heapExpected),sizeof heapFixture),
                    Difference(arenaBytes.data(),arenaExpected.data(),arenaBytes.size()));return 1;
            }
            ++reallocationRoots;reallocationChecks+=5;reallocationNullOld+=!current;reallocationZero+=!bytes;
            reallocationFailures+=bytes&&!got;
            if(got || !bytes)current=got;
        }
        heapSaved=heapFixture;arenaSaved=arenaBytes;allocationCalls.clear();nativeFreeHeap(allocatingHeap,current);
        heapExpected=heapFixture;arenaExpected=arenaBytes;const auto expectedCalls=allocationCalls;
        heapFixture=heapSaved;arenaBytes=arenaSaved;allocationCalls.clear();FreeHeap(*allocatingHeap,current,allocationServices);
        if(std::memcmp(&heapFixture,&heapExpected,sizeof heapFixture) || arenaBytes!=arenaExpected || allocationCalls!=expectedCalls) {
            std::printf("FAIL reallocation retained teardown%u\n",c);return 1;
        }
        reallocationChecks+=3;
    }
    actualAllocationBackend=false;allocationResult=arenaBytes.data()+512;allocationSizeValue=0x900;
    for(reallocationTrial=0;reallocationTrial<20000;++reallocationTrial) {
        const unsigned c=reallocationTrial;
        Dirty(routingHeaps.data(),sizeof routingHeaps);Dirty(arenaBytes.data(),arenaBytes.size());
        allocatingHeap=&routingHeaps[0];
        for(auto& heap:routingHeaps) {
            Write(heap.b,allocationType.data());Write<uint64_t>(heap.b+0x40,8);
            Write<void*>(heap.b+0x48,c%5==0?arenaBytes.data()+16:nullptr);Write<void*>(heap.b+0x50,nullptr);
            Write(heap.b+0x64,allocationFlags[(c/3)%std::size(allocationFlags)]);
            Write<int32_t>(heap.b+0x60,c%7==0?4:1);Write<uint64_t>(heap.b+0x58,c%3==0?0:0x2000);
            Write(heap.b+0xb0,uint32_t(c%4));Write<uint64_t>(heap.b+0xc8,0);
        }
        if(c%7!=0)Write(routingHeaps[0].b+0x50,&routingHeaps[1]);
        Write<void*>(allocationType.data()+0x28,c%4==0?nullptr:reinterpret_cast<void*>(&NativeReallocationBackend));
        allocationBackendFails=(c/4)%2;allocationPoolSucceeds=(c/11)%2;allocationMember=(c/13)%2;
        reallocationMutate=c%2;allocationRandomValue=uint32_t(Random());
        void* old=c%17==0?nullptr:arenaBytes.data()+0x8000;
        const uint64_t bytes=c%19==0?0:1+Random()%4096,alignment=c%13==0?0:16;
        const char* name=c%23==0?nullptr:"Dynamic Array Struct Reserve";
        allocationState.failed=uint8_t(Random());const uint8_t savedFailure=allocationState.failed;
        routingSaved=routingHeaps;arenaSaved=arenaBytes;allocationCalls.clear();
        void* expected=nativeReallocate(allocatingHeap,bytes,name,alignment,old);
        routingExpected=routingHeaps;arenaExpected=arenaBytes;const auto expectedCalls=allocationCalls;
        const uint8_t expectedFailure=allocationState.failed;
        routingHeaps=routingSaved;arenaBytes=arenaSaved;allocationState.failed=savedFailure;allocationCalls.clear();
        void* got=ReallocateHeap(*allocatingHeap,bytes,name,alignment,old,allocationState,allocationServices);
        if(got!=expected || std::memcmp(routingHeaps.data(),routingExpected.data(),sizeof routingHeaps) || arenaBytes!=arenaExpected ||
           allocationCalls!=expectedCalls || allocationState.failed!=expectedFailure) {
            std::printf("FAIL routed heap reallocation%u return%p/%p calls%zu/%zu heaps+%zx arena+%zx\n",c,got,expected,
                allocationCalls.size(),expectedCalls.size(),
                Difference(reinterpret_cast<uint8_t*>(routingHeaps.data()),reinterpret_cast<uint8_t*>(routingExpected.data()),sizeof routingHeaps),
                Difference(arenaBytes.data(),arenaExpected.data(),arenaBytes.size()));return 1;
        }
        ++reallocationRoots;reallocationChecks+=5;reallocationNullOld+=!old;reallocationZero+=!bytes;
        reallocationFailures+=bytes&&!got;reallocationMutations+=reallocationMutate;
        for(const auto& call:allocationCalls)reallocationBackendCalls+=call.kind==12;
    }
    reallocationMutate=false;
    if(!reallocationBackendCalls || !reallocationFailures || !reallocationNullOld || !reallocationZero) {
        std::puts("FAIL heap reallocation branch coverage");return 1;
    }
    std::printf("settings reallocation original: %llu roots/%llu whole-state-payload-order checks0/%llu backend calls/%llu failures/%llu null old/%llu zero bytes/%llu mutated cases;128 retained TLSF chains,original parents intact\n",
        (unsigned long long)reallocationRoots,(unsigned long long)reallocationChecks,(unsigned long long)reallocationBackendCalls,
        (unsigned long long)reallocationFailures,(unsigned long long)reallocationNullOld,(unsigned long long)reallocationZero,
        (unsigned long long)reallocationMutations);
    std::printf("settings parse boundary original: %llu callbacks/%llu bound roots/%llu loads/%llu failures/%llu actual native register restores;partial Reader+ordered providers+result+failure FPcontrol0\n",
        (unsigned long long)parseRoots,(unsigned long long)parseBoundRoots,(unsigned long long)parseLoads,
        (unsigned long long)parseFailures,(unsigned long long)parseRestoreCalls);
    std::printf("settings installed Scene original: %llu complete-buffer parses/%llu missing-container notices0;actual profile ActorMax%d\n",
        (unsigned long long)sceneParses,(unsigned long long)sceneParseWarnings,installedActorMax);
    std::printf("settings installed PE data: %zu native ranges/%llu bytes0;address/section rejects%u\n",std::size(installedRanges),
        (unsigned long long)installedRangeBytes,installedRangeRejects);
    std::printf("settings installed owned source: %zu decoded bytes/5 rebased tables/%u fields/64 bootstrap roots;16 full Scene outputs+%llu exact notice source offsets+ActorMax0,moved lifetimes preserved\n",
        installedSettings.text().size(),sceneFields,(unsigned long long)sourceNoticePointers);
    std::printf("settings array root original: %llu calls/%llu fatals/%llu resets/%llu appends/%llu warnings/%llu substitutions/%llu strings;whole reader+array+owner+ordered typed services0\n",
        (unsigned long long)arrayRoots,(unsigned long long)arrayFatals,(unsigned long long)arrayResets,(unsigned long long)arrayAppends,
        (unsigned long long)arrayWarnings,(unsigned long long)arraySubstitutions,(unsigned long long)arrayStringWrites);
    std::printf("settings array element original: %llu calls/%llu strings/%llu aliased tokens/%llu unsupported pairs;whole array+token+reader+ordered context/string services0\n",
        (unsigned long long)arrayElements,(unsigned long long)arrayElementStrings,(unsigned long long)arrayElementAliases,
        (unsigned long long)arrayElementNoWrites);
    std::printf("settings embedded bootstrap original: %llu caller slices/%llu decoded text+key bytes;actual mutable decoder+profiles+flags+ordered module/system/parser services0\n",
        (unsigned long long)embeddedBootstrapRoots,(unsigned long long)embeddedBootstrapBytes);
    std::printf("settings module bootstrap original: %llu roots/%llu failed filenames/%llu native UCRT lowercase bytes/%llu supplied profiles/%llu initialgates;whole profile table+caller array+enabled/completion+ordered services0\n",
        (unsigned long long)bootstrapRoots,(unsigned long long)bootstrapModuleFailures,(unsigned long long)bootstrapLowerBytes,
        (unsigned long long)bootstrapInputProfiles,(unsigned long long)bootstrapGates);
    std::printf("settings context lifecycle original: %llu initializes/%llu destroys/%llu DIV faults/%llu static begins/%llu constructors/%llu fallback configurations/%llu owned releases/%llu argument aliases;whole globals+entries+TLS+heap+guards+ordered platform calls0\n",
        (unsigned long long)contextInitializations,(unsigned long long)contextDestructions,(unsigned long long)contextFaults,
        (unsigned long long)contextStaticBegins,(unsigned long long)contextConstructs,(unsigned long long)contextFallbackConfigurations,
        (unsigned long long)contextOwnedReleases,(unsigned long long)contextArgumentAliases);
    std::printf("settings input original: decode201/%llu bytes0, profile60000/%llu checks0; lexer%llu number%llu string%llu unit%llu filter%llu/%llu whole-reader/value/return checks0; units%llu accepted/%llu null/%llu alias, fatalfilters%llu\n",
        (unsigned long long)decodedBytes,(unsigned long long)profileChecks,(unsigned long long)lexerCalls,(unsigned long long)numberCalls,
        (unsigned long long)stringCalls,(unsigned long long)unitCalls,(unsigned long long)filterCalls,(unsigned long long)checks,
        (unsigned long long)acceptedUnits,(unsigned long long)nullUnits,(unsigned long long)aliasUnits,(unsigned long long)fatalFilters);
    std::printf("settings bootstrap original: initialize%llu/%llu filenamealiases/%llu inputaliases; profileadds%llu/%llu gated/%llu duplicate; containerlookups%llu/%llu objectaliases/%llu countaliases/%llu hits; all whole-buffer/return checks0\n",
        (unsigned long long)initializations,(unsigned long long)filenameAliases,(unsigned long long)inputAliases,
        (unsigned long long)profileAdds,(unsigned long long)gatedAdds,(unsigned long long)duplicateAdds,
        (unsigned long long)lookups,(unsigned long long)containerAliases,(unsigned long long)countAliases,(unsigned long long)hits);
    std::printf("lexer observed kinds:");for(unsigned i=0;i<kinds.size();++i)if(kinds[i])std::printf(" %u:%llu",i,(unsigned long long)kinds[i]);std::puts("");
    std::printf("settings Scene original: %llu calls0\n",(unsigned long long)sceneCalls);
    for(unsigned family=0;family<2;++family) {
        std::printf("settings assignment original: %s%llu/%llu fatals/%llu DIV faults/%llu null/%llu aliased destinations; all retained-buffer/error comparisons0 SIMD%s\n",
            family?"double":"integer",(unsigned long long)assignmentCalls[family],(unsigned long long)assignmentFatals[family],
            (unsigned long long)assignmentDivisions[family],(unsigned long long)assignmentNulls[family],(unsigned long long)assignmentAliases[family],TSE_SIMD_NATIVE?"native":"portable");
        std::printf("assignment observed kinds:");for(unsigned i=0;i<assignmentKinds[family].size();++i)if(assignmentKinds[family][i])std::printf(" %u:%llu",i,(unsigned long long)assignmentKinds[family][i]);std::puts("");
    }
    std::printf("settings selector original: %llu field calls/%llu selectors/%llu fatal/%llu warning/%llu struct/%llu namealiases; installed Scene%u fields/%llu selectors; retained reader/metadata/object/notice checks0\n",
        (unsigned long long)fieldCalls,(unsigned long long)selectors,(unsigned long long)selectorFatals,
        (unsigned long long)selectorWarnings,(unsigned long long)selectorStructs,(unsigned long long)selectorAliases,
        sceneFields,(unsigned long long)installedSceneSelectors);
    std::printf("settings type registry original: %llu queries/%llu hits/%llu DIV faults/%llu ready-key-null gates; retained reader/registry/keys/rows/return checks0\n",
        (unsigned long long)typeQueries,(unsigned long long)typeHits,(unsigned long long)typeDivisions,(unsigned long long)typeGates);
    std::printf("settings container registration original: %llu/%llu gates/%llu count-head aliases, retained node/global checks0\n",
        (unsigned long long)registrations,(unsigned long long)registrationGates,(unsigned long long)registrationAliases);
    std::printf("settings skipped filters original: %llu/%llu fatal/%llu gated calls, retained reader/token/error checks0\n",
        (unsigned long long)skipCalls,(unsigned long long)skipFatals,(unsigned long long)skipGates);
    std::printf("settings map original: ctor%llu/setup%llu/slot%llu/insert%llu/%llu DIV faults/%llu allocations/%llu frees, retained map/storage/order/return0\n",
        (unsigned long long)mapConstructors,(unsigned long long)mapSetups,(unsigned long long)mapSlots,(unsigned long long)mapInserts,
        (unsigned long long)mapFaults,(unsigned long long)mapAllocations,(unsigned long long)mapFrees);
    std::printf("settings type registration original: %llu/%llu first-use, actual Scene metadata+retained registry/storage/order0\n",
        (unsigned long long)typeRegistrations,(unsigned long long)typeInitializations);
    std::printf("settings system original: %llu initializations/%llu gated callback lists/%llu custom/%llu default/%llu mutated lifetimes, native sorted table+profiles and whole state/order0\n",
        (unsigned long long)systemInitializations,(unsigned long long)systemGates,(unsigned long long)systemCustomCalls,
        (unsigned long long)systemDefaultCalls,(unsigned long long)systemMutations);
    std::printf("settings sort original: %llu tables/%llu entries/%llu gated/%llu unaligned, both native strides and whole-buffer tie/order0\n",
        (unsigned long long)hashSorts,(unsigned long long)sortEntries,(unsigned long long)sortGates,(unsigned long long)sortUnaligned);
    std::printf("settings statement original: %llu roots/%llu selector calls/%llu assignments/%llu fatals/%llu alias allocations/%llu mutated alias lifetimes/%llu retained-map cases, whole reader+heap+map+chains+service order0\n",
        (unsigned long long)statementRoots,(unsigned long long)statementScopes,(unsigned long long)statementAssignments,
        (unsigned long long)statementFatals,(unsigned long long)statementAliasCalls,
        (unsigned long long)statementAliasMutations,(unsigned long long)statementExistingAliases);
    std::printf("settings token hash original: %llu calls/%llu null-empty gates/%llu raw, token/input/hash0\n",
        (unsigned long long)tokenHashes,(unsigned long long)tokenHashGates,(unsigned long long)tokenHashRaw);
    std::printf("settings expression original: %llu roots/%llu fatals/%llu named indices/%llu expected-token errors/%llu notices, whole reader+map+ordered-calls0\n",
        (unsigned long long)expressionRoots,(unsigned long long)expressionFatals,(unsigned long long)expressionIndices,
        (unsigned long long)expressionExpectedTokens,(unsigned long long)expressionWarnings);
    std::printf("settings named index original: %llu calls/%llu fatals/%llu notices/%llu appends/%llu found/%llu skipped/%llu raw writes, retained reader+array+DDL+ordered lifecycle0\n",
        (unsigned long long)namedIndices,(unsigned long long)namedIndexFatals,(unsigned long long)namedIndexWarnings,
        (unsigned long long)namedIndexAppends,(unsigned long long)namedIndexFound,(unsigned long long)namedIndexSkipped,(unsigned long long)namedIndexRawWrites);
    std::printf("settings context original: %llu default/%llu struct/%llu local shortcuts/%llu table hits/%llu fallbacks/%llu callback-mutated states, whole tables+objects+identity order0\n",
        (unsigned long long)defaultContexts,(unsigned long long)structContexts,(unsigned long long)contextShortcuts,
        (unsigned long long)contextHits,(unsigned long long)contextFallbacks,(unsigned long long)contextMutations);
    std::printf("settings full assignment original: %llu roots/%llu skip/%llu fatal/%llu DIV faults/%llu service callbacks/%llu argument state changes;input %llu substitutes/%llu restarts;whole parser+destination+service order0\n",
        (unsigned long long)assignmentRoots,(unsigned long long)assignmentSkipped,(unsigned long long)assignmentFatal,
        (unsigned long long)fullAssignmentDivisions,(unsigned long long)assignmentCallbacks,(unsigned long long)assignmentArguments,
        (unsigned long long)inputSubstitutions,(unsigned long long)inputRestarts);
    std::printf("settings enum/bitfield original: %llu lookups/%llu hits/%llu output aliases;%llu assignments/%llu fatal edges;whole metadata+hashes+masks+Reader+destination+errors0\n",
        (unsigned long long)nameLookups,(unsigned long long)nameLookupHits,(unsigned long long)nameLookupAliases,
        (unsigned long long)nameAssignments,(unsigned long long)nameAssignmentFatals);
    std::printf("settings string original: %llu copies/%llu nullable gates/%llu ordered aliases;%llu writers/%llu fatal edges/%llu terminal calls;whole buffers+Reader+token+destination+order0\n",
        (unsigned long long)stringCopies,(unsigned long long)stringCopyGates,(unsigned long long)stringCopyAliases,
        (unsigned long long)stringAssignments,(unsigned long long)stringAssignmentFatals,(unsigned long long)stringServiceCalls);
    std::printf("settings string storage original: %llu clears/%llu sets/%llu heap frees/%llu allocations/%llu allocation aliases/%llu wrapped lengths;whole field+text+allocation+ordered heap calls0\n",
        (unsigned long long)stringClears,(unsigned long long)stringSets,(unsigned long long)stringStorageFrees,
        (unsigned long long)stringStorageAllocations,(unsigned long long)stringStorageAliases,(unsigned long long)stringWrappedLengths);
    std::printf("settings heap original: %llu lifetimes/%llu reserves/%llu critical sections/%llu thread identities/%llu backend inits/%llu snapshots/%llu failures/%llu mode4/%llu aliases/%llu mutated chains;whole heap+guards+memory+types+globals+ordered services0\n",
        (unsigned long long)heapRoots,(unsigned long long)heapReserves,(unsigned long long)heapCriticalSections,
        (unsigned long long)heapThreadIds,(unsigned long long)heapBackends,(unsigned long long)heapSnapshots,
        (unsigned long long)heapFailures,(unsigned long long)heapMode4,(unsigned long long)heapAliases,(unsigned long long)heapMutations);
    std::printf("settings TLSF original: %llu inits/%llu diagnostics/%llu retained chains/%llu allocations/%llu allocation failures/%llu frees/%llu null frees;whole arena+guards+free-lists+user data+returns+size0\n",
        (unsigned long long)arenaInits,(unsigned long long)arenaErrors,(unsigned long long)arenaChains,
        (unsigned long long)arenaAllocations,(unsigned long long)arenaAllocationFailures,(unsigned long long)arenaFrees,(unsigned long long)arenaNullFrees);
    std::printf("settings DDL configure original: %llu roots/%llu state/order checks0/%llu failures/%llu reserves;312cb60→312d3b0 equals canonical null-memory InitializeHeap,prior inputs/RNG retained\n",
        (unsigned long long)configuredHeaps,(unsigned long long)configuredHeapChecks,(unsigned long long)configuredHeapFailures,
        (unsigned long long)configuredHeapReserves);
    std::printf("settings TLSF backend original: %llu initializes/%llu whole heap roots/%llu failed backing/%llu resets/%llu destroys/%llu OS backings/%llu backing frees/%llu snapshots/%llu output aliases/%llu retained operations/%llu accounting;whole heap+arena+guards+ordered platform calls0\n",
        (unsigned long long)backendInits,(unsigned long long)backendRootInits,(unsigned long long)backendFailures,
        (unsigned long long)backendResets,(unsigned long long)backendDestroys,(unsigned long long)backendBackings,
        (unsigned long long)backendBackingFrees,(unsigned long long)backendSnapshots,(unsigned long long)backendSnapshotAliases,
        (unsigned long long)backendOperations,(unsigned long long)backendRecords);
    std::printf("settings whole heap original: %llu allocations/%llu releases/%llu null returns/%llu real size queries/%llu child-pool-backend routing cases;whole heap+arena+guards+platform order0\n",
        (unsigned long long)heapAllocationRoots,(unsigned long long)heapAllocationReleases,(unsigned long long)heapAllocationNulls,
        (unsigned long long)heapAllocationQueries,(unsigned long long)heapAllocationControlled);
}
