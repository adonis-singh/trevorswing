#include "msm2/settings.h"
#include <algorithm>
#include <bit>
#include <cstring>

namespace msm2::settings {
namespace {
template<class T> T Read(const void* p) { T v; std::memcpy(&v,p,sizeof v); return v; }
template<class T> void Write(void* p,T v) { std::memcpy(p,&v,sizeof v); }
const uint8_t* Bytes(const void* p) { return static_cast<const uint8_t*>(p); }
//308e490 reads four descending keys, then scans the first matching group/tail in order.
int64_t ContextIndex(uint64_t id,const uint64_t* ids,int64_t count) {
    const uintptr_t base=reinterpret_cast<uintptr_t>(ids);
    uintptr_t current=base,end=base+uint64_t(count)*8;
    const int64_t groups=count>>2;
    const uintptr_t groupedEnd=base+uint64_t(groups)*32;
    if(groups) {
        for(;;) {
            const uint64_t last=Read<uint64_t>(reinterpret_cast<void*>(current+24));
            const uint64_t third=Read<uint64_t>(reinterpret_cast<void*>(current+16));
            const uint64_t second=Read<uint64_t>(reinterpret_cast<void*>(current+8));
            const uint64_t first=Read<uint64_t>(reinterpret_cast<void*>(current));
            const uintptr_t prior=current;current+=32;
            if(first==id || second==id || third==id || last==id) {end=current;current=prior;break;}
            if(current==groupedEnd) break;
        }
    }
    while(current!=end) {
        if(Read<uint64_t>(reinterpret_cast<void*>(current))==id)
            return std::bit_cast<int64_t>(uint64_t(current-base))>>3;
        current+=8;
    }
    return -1;
}
}

void* DefaultContext(const ContextState& state,ContextEnv& env) {
    const uint64_t id=env.ThreadId();
    const int64_t count=state.count;
    const uint64_t* ids=state.threadIds;
    const int64_t index=ContextIndex(id,ids,count);
    if(index>=0) {
        const uintptr_t entry=reinterpret_cast<uintptr_t>(state.entries)+uint64_t(index)*0xf8;
        if(entry) return Read<void*>(reinterpret_cast<void*>(entry+0xf0));
    }
    return state.fallback;
}
void* StructContext(void* object,const void* metadata,const ContextState& state,ContextEnv& env) {
    const int32_t offset=Read<int32_t>(Bytes(metadata)+0x48);
    if(offset>=0) {
        void* context=Read<void*>(reinterpret_cast<void*>(uintptr_t(object)+uint64_t(offset)));
        if(context) return context;
    }
    return DefaultContext(state,env);
}

int32_t FieldIndex(const void* metadata,uint32_t hash) {
    const uint16_t count=Read<uint16_t>(Bytes(metadata)+0x18);
    if(count) {
        const auto* hashes=Read<const uint8_t*>(Bytes(metadata)+0x58);
        for(uint32_t i=0;i<count;++i) if(Read<uint32_t>(hashes+uint64_t(i)*4)==hash) return int32_t(i);
    }
    return -1;
}
void* FieldAddress(const void* metadata,uint32_t index,void* object) {
    const auto* offsets=Read<const uint8_t*>(Bytes(metadata)+0x88);
    const uint32_t offset=Read<uint32_t>(offsets+uint64_t(index)*4);
    return reinterpret_cast<void*>(uintptr_t(object)+offset);
}

void* LookupStruct(const void* registry,uint32_t hash,Reader& reader,Errors& errors) {
    const auto* bytes=Bytes(registry);
    if(!bytes[2]) return nullptr;
    void* slot=FindMap(*reinterpret_cast<const HashMap*>(bytes+0x10),hash,reader,errors);
    return slot?Read<void*>(slot):nullptr;
}
void* FindMap(const HashMap& map,uint32_t hash,Reader& reader,Errors& errors) {
    const auto* bytes=map.b;
    if(!hash) return nullptr;
    const auto* keys=Read<const uint8_t*>(bytes);
    if(!keys) return nullptr;
    const uint32_t capacity=Read<uint32_t>(bytes+0x14);
    const uint64_t product=uint64_t(hash)*0x9e3779b1;
    const uint32_t mixed=uint32_t(product)^uint32_t(product>>32);
    if(!capacity) errors.DivisionFault(reader);
    uint32_t index=mixed%capacity;
    for(;;) {
        const uint32_t key=Read<uint32_t>(keys+int64_t(std::bit_cast<int32_t>(index))*4);
        if(key==hash) break;
        if(!key) return nullptr;
        const uint32_t next=index+1;
        index=std::bit_cast<int32_t>(next)<std::bit_cast<int32_t>(capacity)?next:next-capacity;
    }
    if(std::bit_cast<int32_t>(index)<0) return nullptr;
    const uint32_t offset=index*Read<uint32_t>(bytes+0x1c);
    const auto* rows=Read<const uint8_t*>(bytes+8);
    return const_cast<uint8_t*>(rows)+offset;
}

HashMap* ConstructMap(HashMap& map) {
    Write<uint64_t>(map.b,0);
    Write<uint64_t>(map.b+8,0);
    Write<uint64_t>(map.b+0x10,0);
    Write<uint64_t>(map.b+0x28,0);
    Write<uint32_t>(map.b+0x1c,0);
    return &map;
}
bool SetupMap(HashMap& map,void* storage,uint64_t bytes,uint64_t stride,Reader& reader,Errors& errors) {
    const uint64_t divisor=stride+4;
    if(!divisor) errors.DivisionFault(reader);
    const uint32_t capacity=uint32_t(bytes/divisor)&0xfffffffe;
    if(std::bit_cast<int32_t>(capacity)<8) {
        ConstructMap(map);
        return false;
    }
    const uint64_t entries=uint64_t(int64_t(std::bit_cast<int32_t>(capacity)));
    Write(map.b,storage);
    Write<uint32_t>(map.b+0x1c,uint32_t(stride));
    Write(map.b+8,reinterpret_cast<void*>(uintptr_t(storage)+entries*4));
    std::memset(storage,0,size_t(entries*4));
    std::memset(Read<void*>(map.b+8),0,size_t(entries*stride));
    Write<uint32_t>(map.b+0x10,0);
    Write<uint64_t>(map.b+0x28,0);
    Write<uint32_t>(map.b+0x18,0);
    Write(map.b+0x14,capacity);
    return true;
}
int32_t MapSlot(const HashMap& map,uint32_t hash,Reader& reader,Errors& errors) {
    const int32_t capacity=Read<int32_t>(map.b+0x14);
    const auto base=reinterpret_cast<uintptr_t>(Read<const void*>(map.b));
    const uint64_t product=uint64_t(hash)*0x9e3779b1;
    const uint32_t mixed=uint32_t(product)^uint32_t(product>>32);
    if(!capacity) errors.DivisionFault(reader);
    const uintptr_t end=base+uint64_t(int64_t(capacity))*4;
    const uint32_t remainder=mixed%uint32_t(capacity);
    const uintptr_t first=base+uint64_t(int64_t(std::bit_cast<int32_t>(remainder)))*4;
    for(uintptr_t p=first;p<end;p+=4) {
        const uint32_t key=Read<uint32_t>(reinterpret_cast<const void*>(p));
        if(!key || key==hash) return int32_t(std::bit_cast<int64_t>(uint64_t(p-base))>>2);
    }
    for(uintptr_t p=base;p<first;p+=4) {
        const uint32_t key=Read<uint32_t>(reinterpret_cast<const void*>(p));
        if(!key || key==hash) return int32_t(std::bit_cast<int64_t>(uint64_t(p-base))>>2);
    }
    return -1;
}
void* InsertMap(HashMap& map,uint32_t hash,Reader& reader,MapEnv& env) {
    if(!hash || !Read<void*>(map.b)) return nullptr;
    void* heap=Read<void*>(map.b+0x28);
    if(heap) {
        const uint32_t count4=Read<uint32_t>(map.b+0x10)<<2;
        const int32_t oldCapacity=Read<int32_t>(map.b+0x14);
        const uint32_t capacity3=uint32_t(oldCapacity)*3;
        if(std::bit_cast<int32_t>(count4)>std::bit_cast<int32_t>(capacity3)) {
            const uint32_t nextCapacity=uint32_t(oldCapacity)*2;
            const uint64_t entries=uint64_t(int64_t(std::bit_cast<int32_t>(nextCapacity)));
            const uint64_t bytes=(uint64_t(Read<uint32_t>(map.b+0x1c))+4)*entries;
            void* allocation=env.Allocate(heap,bytes,Read<const char*>(map.b+0x20),16);
            if(allocation) {
                auto* oldRows=Read<const uint8_t*>(map.b+8);
                auto* oldKeys=Read<const uint8_t*>(map.b);
                Write(map.b+8,reinterpret_cast<void*>(uintptr_t(allocation)+entries*4));
                Write<uint32_t>(map.b+0x10,0);
                Write(map.b+0x14,nextCapacity);
                Write(map.b,allocation);
                std::memset(allocation,0,size_t(entries*4));
                const uint32_t rowBytes=nextCapacity*Read<uint32_t>(map.b+0x1c);
                std::memset(Read<void*>(map.b+8),0,rowBytes);
                for(int64_t i=0;i<oldCapacity;++i) {
                    const uint32_t key=Read<uint32_t>(oldKeys+i*4);
                    if(!key) continue;
                    const uint32_t offset=uint32_t(i)*Read<uint32_t>(map.b+0x1c);
                    const auto* row=oldRows+offset;
                    void* inserted=InsertMap(map,key,reader,env);
                    if(inserted) std::memcpy(inserted,row,Read<uint32_t>(map.b+0x1c));
                }
                env.Free(Read<void*>(map.b+0x28),const_cast<uint8_t*>(oldKeys));
            }
        }
    }
    const uint32_t limit=Read<uint32_t>(map.b+0x14)-1;
    if(Read<int32_t>(map.b+0x10)>=std::bit_cast<int32_t>(limit)) return nullptr;
    const int32_t index=MapSlot(map,hash,reader,env);
    if(index<0) return nullptr;
    auto* key=reinterpret_cast<uint8_t*>(Read<void*>(map.b))+int64_t(index)*4;
    if(Read<uint32_t>(key)!=hash) {
        Write(key,hash);
        Write<uint32_t>(map.b+0x10,Read<uint32_t>(map.b+0x10)+1);
    }
    const uint32_t offset=uint32_t(index)*Read<uint32_t>(map.b+0x1c);
    return reinterpret_cast<void*>(uintptr_t(Read<void*>(map.b+8))+offset);
}
void RegisterStruct(TypeRegistry& registry,void* storage,void* metadata,Reader& reader,MapEnv& env) {
    auto& map=*reinterpret_cast<HashMap*>(registry.b+0x10);
    if(!registry.b[2]) {
        std::memset(map.b,0,sizeof map.b);
        ConstructMap(map);
        SetupMap(map,storage,0x4b000,8,reader,env);
        registry.b[2]=1;
    }
    void* slot=InsertMap(map,Read<uint32_t>(Bytes(metadata)+8),reader,env);
    if(slot) Write(slot,metadata);
}

int32_t SelectExpression(Reader& reader,const int32_t& count,
                         const ContainerEntry* const& table,ExpressionEnv& env) {
    auto* token=reader.b+0x118;
    uint32_t selected=0;
    for(;;) {
        uint32_t kind=Read<uint32_t>(token);
        if(!kind) {
            std::array<uint8_t,32> name;
            std::memcpy(name.data(),token,name.size());
            NextToken(reader,token);
            ++selected;
            Select(reader,Read<const char*>(name.data()+0x10),Read<uint32_t>(name.data()+0x18),count,table,env);
            kind=Read<uint32_t>(token);
            if(kind==1) {NextToken(reader,token);continue;}
        }
        if(kind!=15) return std::bit_cast<int32_t>(selected);
        std::array<uint8_t,32> bracket;
        std::memcpy(bracket.data(),token,bracket.size());
        NextToken(reader,token);
        kind=Read<uint32_t>(token);
        if(!kind) {
            Token index;
            std::memcpy(index.b,token,sizeof index.b);
            NextToken(reader,token);
            if(Read<uint32_t>(token)!=2) env.ExpectedToken(reader,2);
            NextToken(reader,token);
            env.Index(reader,index);
        } else {
            if(kind!=5) env.Fatal(reader,"Unsupported indexer");
            Token key;
            std::memcpy(key.b,token,sizeof key.b);
            NextToken(reader,token);
            const int32_t depth=Read<int32_t>(reader.b+0x144);
            if(!depth) env.Fatal(reader,"No map selected");
            if(depth==64) env.Fatal(reader,"Too many nested selectors in scope");
            auto* parent=reader.b+int64_t(depth)*32+0x128;
            if(parent[1]!=3) env.Fatal(reader,"Object is not a map");
            if(parent[4]!=10) env.Fatal(reader,"Only string map keys supported right now");
            auto* child=parent+32;
            std::memcpy(child,parent,32);
            child[1]=0;
            void* value=nullptr;
            if(!reader.b[0x140]) {
                const uint32_t hash=TokenHash(key);
                value=env.Insert(*Read<HashMap*>(parent+0x10),hash,reader);
            }
            Write(child+0x10,value);
            Write<uint32_t>(reader.b+0x144,uint32_t(depth)+1);
        }
        if(Read<uint32_t>(token)!=16) env.ExpectedToken(reader,16);
        NextToken(reader,token);
        const auto end=Read<uintptr_t>(reader.b+0x120);
        const int32_t previous=int32_t(std::strlen(reinterpret_cast<const char*>(reader.b+0x948)));
        //Native R15 is relative to the expression's own pushes, even inside an existing scope.
        Write(reader.b+uint64_t(selected)*32+0x150,previous);
        if(previous<1023) reader.b[0x948+int64_t(previous)]='.';
        const uintptr_t begin=Read<uintptr_t>(bracket.data()+8);
        const int64_t length=std::bit_cast<int64_t>(uint64_t(end-begin));
        const int32_t room=1022-previous;
        const int32_t copied=int64_t(room)<length?room:std::bit_cast<int32_t>(uint32_t(length));
        std::memcpy(reader.b+0x949+int64_t(previous),reinterpret_cast<const void*>(begin),size_t(int64_t(copied)));
        const int64_t total=std::bit_cast<int64_t>(uint64_t(int64_t(previous))+uint64_t(end-begin)+1);
        const int32_t offset=total>1023?1023:std::bit_cast<int32_t>(uint32_t(total));
        ++selected;
        reader.b[0x948+int64_t(offset)]=0;
        if(Read<uint32_t>(token)!=1) return std::bit_cast<int32_t>(selected);
        NextToken(reader,token);
    }
}

void SelectNamedIndex(Reader& reader,const Token& name,IndexEnv& env) {
    const int32_t depth=Read<int32_t>(reader.b+0x144);
    if(depth<1) env.Fatal(reader,"No selector active");
    if(depth==64) env.Fatal(reader,"Too many selectors");
    auto* parent=reader.b+int64_t(depth)*32+0x128;
    void* array=Read<void*>(parent+0x10);
    auto* child=parent+32;
    auto* token=reader.b+0x118;
    if(!array) {
        std::memset(child,0,32);
        Write<uint32_t>(reader.b+0x144,uint32_t(depth)+1);
        if(Read<uint32_t>(token)!=5) env.ExpectedToken(reader,5);
        NextToken(reader,token);
        return;
    }
    if(parent[1]!=2 || parent[0]!=13)
        env.Fatal(reader,"Only dynamic arrays or structs are supported for find-based indexing");
    if(Read<uint32_t>(token)!=5)
        env.Fatal(reader,"Unsupported find type (only strings are supported currently)");
    Token key;
    std::memcpy(key.b,token,sizeof key.b);
    NextToken(reader,token);
    std::memset(child,0,32);
    if(!reader.b[0x140]) {
        const uint32_t hash=NameHash(Read<const char*>(name.b+0x10),Read<uint32_t>(name.b+0x18));
        auto* metadata=Read<uint8_t*>(parent+0x18);
        const int32_t field=FieldIndex(metadata,hash);
        if(field==-1) env.Warning(reader,"No such field: \"%.*s\"",Read<uint32_t>(name.b+0x18),Read<const char*>(name.b+0x10));
        else {
            if(Read<const uint8_t*>(metadata+0x68)[uint32_t(field)]!=10)
                env.FatalName(reader,"Field has non-string type: %.*s",Read<uint32_t>(name.b+0x18),Read<const char*>(name.b+0x10));
            if(depth<2) env.Fatal(reader,"No parent struct");
            auto* previous=reader.b+int64_t(depth-2)*32;
            void* context=env.StructContext(Read<void*>(previous+0x158),Read<void*>(previous+0x160));
            auto* header=static_cast<uint8_t*>(array);
            auto* fieldAddress=static_cast<uint8_t*>(FieldAddress(metadata,uint32_t(field),Read<void*>(header)));
            const uint32_t keyHash=TokenHash(key);
            const uint32_t size=Read<uint32_t>(header+8);
            uint32_t index=UINT32_MAX;
            for(uint32_t i=0;i<size;++i) {
                if(Read<uint32_t>(fieldAddress+0xc)==keyHash) {index=i;break;}
                fieldAddress+=Read<int32_t>(metadata+0x14);
            }
            bool created=false;
            if(index==UINT32_MAX) {
                index=env.Append(array,reinterpret_cast<uint32_t*>(header+8),reinterpret_cast<uint32_t*>(header+0xc),
                    Read<uint32_t>(metadata+0x14),Read<void*>(parent+0x18),context);
                created=true;
            }
            std::memcpy(child,parent,32);
            child[1]=0;
            const uint32_t byteOffset=index*Read<uint32_t>(metadata+0x14);
            void* element=reinterpret_cast<void*>(uintptr_t(Read<void*>(header))+uint64_t(int64_t(std::bit_cast<int32_t>(byteOffset))));
            Write(child+0x10,element);
            if(created) {
                env.Construct(Read<void*>(metadata+0xc8),element);
                env.Initialize(Read<void*>(metadata+0x100),Read<void*>(child+0x10),context);
                void* destination=FieldAddress(metadata,uint32_t(field),Read<void*>(child+0x10));
                void* stringContext=env.StructContext(Read<void*>(child+0x10),Read<void*>(child+0x18));
                const uint32_t stringHash=TokenHash(key);
                env.String(destination,Read<const char*>(key.b+0x10),Read<uint32_t>(key.b+0x18),stringHash,stringContext,key.b[0x20]!=0);
            }
        }
    }
    Write<uint32_t>(reader.b+0x144,uint32_t(depth)+1);
}

//3153360 writes only selected fields on hits, zeroes unknown children and retains name-path offsets.
void Select(Reader& reader,const char* name,uint32_t length,const int32_t& containerCount,
            const ContainerEntry* const& table,SelectorEnv& env) {
    const int32_t depth=Read<int32_t>(reader.b+0x144);
    if(depth==64) env.Fatal(reader,"Too many nested selectors in scope");
    const uint32_t hash=NameHash(name,length);
    const int64_t slot=int64_t(depth)*32;
    auto* child=reader.b+slot+0x148;
    if(depth<=0) {
        Binding binding;
        FindContainer(&binding,hash,containerCount,table);
        Write<uint16_t>(child,13);
        Write<uint32_t>(child+8,0);
        Write(child+0x10,Read<uint64_t>(binding.b));
        Write(child+0x18,Read<uint64_t>(binding.b+8));
        const int32_t copied=std::min(std::bit_cast<int32_t>(length),1023);
        std::memcpy(reader.b+0x948,name,size_t(int64_t(copied)));
        reader.b[0x948+int64_t(copied)]=0;
        if(!Read<void*>(child+0x10) && !reader.b[0x140])
            env.Warning(reader,"No such container: \"%.*s\"",length,name);
    } else {
        const auto* parent=reader.b+slot+0x128;
        if(!Read<void*>(parent+0x10)) std::memset(child,0,32);
        else {
            if(parent[1]!=0 || parent[0]!=13)
                env.FatalName(reader,"Parent is not a structure while trying to look up field '%.*s'",length,name);
            const int32_t previous=int32_t(std::strlen(reinterpret_cast<const char*>(reader.b+0x948)));
            Write<int32_t>(child+8,previous);
            if(previous<1023) reader.b[0x948+int64_t(previous)]='.';
            const int32_t copied=std::min(std::bit_cast<int32_t>(length),1022-previous);
            std::memcpy(reader.b+0x949+int64_t(previous),name,size_t(int64_t(copied)));
            const int32_t end=std::min<int32_t>(std::bit_cast<int32_t>(uint32_t(previous)+length+1),1023);
            reader.b[0x948+int64_t(end)]=0;
            const int32_t index=FieldIndex(Read<void*>(parent+0x18),hash);
            if(index==-1) {
                env.Warning(reader,"No such field: \"%.*s\"",length,name);
                const uint32_t offset=Read<uint32_t>(child+8);
                std::memset(child,0,32);
                Write(child+8,offset);
            } else {
                Write(child+0x10,FieldAddress(Read<void*>(parent+0x18),uint32_t(index),Read<void*>(parent+0x10)));
                const auto* metadata=Read<const uint8_t*>(parent+0x18);
                const uint8_t kind=Read<const uint8_t*>(metadata+0x68)[index];
                child[0]=kind;
                child[1]=Read<const uint8_t*>(metadata+0x70)[index];
                if(kind==13) {
                    const auto* typeHashes=Read<const uint8_t*>(metadata+0x90);
                    void* type=env.StructType(Read<uint32_t>(typeHashes+uint64_t(index)*4));
                    Write(child+0x18,type);
                    if(!type) env.FatalName(reader,"Field has unknown struct type: %.*s - did it register correctly in g_DDLRegistry?",length,name);
                } else if(kind==11 || kind==12) {
                    const auto* descriptors=Read<const uint8_t*>(metadata+0x50);
                    const auto* descriptor=Read<const uint8_t*>(descriptors+uint64_t(index)*8);
                    Write(child+0x18,kind==11?Read<const uint8_t*>(descriptor):descriptor);
                }
                const uint8_t group=child[1];
                if(group==1) {
                    const auto* counts=Read<const uint8_t*>(metadata+0x80);
                    Write(child+4,Read<uint32_t>(counts+uint64_t(index)*4));
                } else if(group==2) Write<uint32_t>(child+4,UINT32_MAX);
                else if(group==3) child[4]=Read<const uint8_t*>(metadata+0x78)[index];
            }
        }
    }
    Write<uint32_t>(reader.b+0x144,uint32_t(depth)+1);
}
}  //namespace msm2::settings
