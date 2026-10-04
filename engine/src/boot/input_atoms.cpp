#include "input_atoms.h"
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(F& f,A&&... a){
    if(!f)throw std::logic_error("input atom provider required");return f(std::forward<A>(a)...);
}
void error(InputObjectState& state,uint32_t value){state.error=value;if(state.currentThread)write(state.currentThread,0x170,value);}
void checkType(uint64_t p,uint64_t ops){
    if(!ops||read<uint64_t>(p,8)!=ops)throw std::logic_error("input atom table actual type required");
}
uint64_t atomEntry(uint64_t table,uint32_t atom){
    if(table&&atom<read<uint32_t>(table,0x48)+0xc000u)return read<uint64_t>(table,0x50+8u*(atom-0xc000u));
    return 0;
}
}
uint32_t readInputCaseMap(int32_t fd,const char* path,uint64_t& caseMap,InputCaseMapReadServices& services){
    auto fatal=[&](){call(services.fatal,path);throw std::logic_error("input NLS fatal provider returned");};
    std::array<uint8_t,2> header;
    auto word=[&](uint32_t offset){
        if(call(services.read,fd,reinterpret_cast<uint64_t>(header.data()),uint64_t(2),uint64_t(offset))!=2)fatal();
        const auto value=uint32_t(header[0]|uint16_t(header[1])<<8);if(!value)fatal();return value;
    };
    const uint32_t first=word(0),second=word(first*2),offset=(first+second)*2;
    const uint32_t bytes=word(offset)*2-2;
    caseMap=call(services.allocate,uint64_t(bytes));if(!caseMap)fatal();
    if(call(services.read,fd,caseMap,uint64_t(bytes),uint64_t(offset+2))!=int64_t(bytes))fatal();
    return bytes;
}
InputCaseMap::InputCaseMap(std::span<const uint8_t> file){
    std::unique_ptr<void,decltype(&std::free)> allocation(nullptr,&std::free);uint64_t decoded=0;
    InputCaseMapReadServices services{
        [&](int32_t,uint64_t buffer,uint64_t bytes,uint64_t offset)->int64_t{
            const auto available=offset<file.size()?std::min(bytes,uint64_t(file.size())-offset):0;
            if(available)std::memcpy(reinterpret_cast<void*>(buffer),file.data()+offset,size_t(available));return int64_t(available);
        },
        [&](uint64_t bytes){allocation.reset(std::malloc(size_t(bytes)));return reinterpret_cast<uint64_t>(allocation.get());},
        [](const char*){throw std::runtime_error("input l_intl.nls invalid");}
    };
    const auto bytes=readInputCaseMap(0,nullptr,decoded,services);words_.resize(bytes/2);
    if(bytes)std::memcpy(words_.data(),allocation.get(),bytes);validate();
}
InputCaseMap::InputCaseMap(std::span<const uint16_t> words):words_(words.begin(),words.end()){validate();}
void InputCaseMap::validate() const {
    if(words_.size()<256)throw std::runtime_error("input l_intl.nls case map index");
    for(uint32_t c=0;c<65536;++c){
        const auto a=uint32_t(words_[c>>8])+((c>>4)&15);
        if(a>=words_.size()||uint32_t(words_[a])+(c&15)>=words_.size())
            throw std::runtime_error("input l_intl.nls case map index");
    }
}
InputCaseMap InputCaseMap::load(const std::filesystem::path& path){
    std::ifstream stream(path,std::ios::binary);if(!stream)throw std::runtime_error("actual input l_intl.nls required");
    const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(stream),{}};
    return InputCaseMap(bytes);
}
uint16_t InputCaseMap::upper(uint16_t c) const {
    const auto a=uint32_t(words_[c>>8])+((c>>4)&15);
    const auto b=uint32_t(words_[a])+(c&15);
    return uint16_t(c+words_[b]);
}
uint32_t hashInputUnicode(InputUnicodeString name,uint32_t buckets,const InputCaseMap& map){
    uint32_t hash=0,count=name.bytes>>1;if(!count)return 0;
    for(uint32_t i=0;i<count;++i)hash=hash*0x1003fu+map.upper(read<uint16_t>(name.data,i*2));
    if(!buckets)throw std::logic_error("input Unicode hash division by zero");return hash%buckets;
}
int32_t compareInputUnicode(uint64_t left,uint64_t right,uint32_t bytes,const InputCaseMap& map){
    for(uint32_t i=0;i<(bytes>>1);++i){
        const auto difference=int32_t(map.upper(read<uint16_t>(left,i*2)))-int32_t(map.upper(read<uint16_t>(right,i*2)));
        if(difference)return difference;
    }
    return 0;
}
uint32_t integerInputAtom(InputUnicodeString name){
    if(read<uint16_t>(name.data)!=0x23)return 0;
    uint32_t value=0;for(uint32_t i=1;i<(name.bytes>>1);++i){
        const auto digit=uint16_t(read<uint16_t>(name.data,i*2)-0x30u);
        if(digit>9)return 0;value=value*10u+digit;if(value>0xbfff)return 0;
    }
    return value;
}
uint64_t createInputAtomTable(uint64_t ops,InputAtomServices& services){
    if(!ops)throw std::logic_error("input atom actual ops required");
    const auto table=call(services.allocateObject,ops);if(!table)return 0;
    std::memset(reinterpret_cast<void*>(table+0x50),0,0x20000);
    std::memset(reinterpret_cast<void*>(table+0x20050),0,37*8);write(table,0x48,uint32_t(1));return table;
}
uint32_t addInputAtom(uint64_t table,InputUnicodeString name,InputObjectState& state,const InputCaseMap& map,InputAtomServices& services){
    if(!name.bytes){error(state,0xc0000033);return 0;}
    if(name.bytes>0x1fe){error(state,0xc000000d);return 0;}
    if(const auto integer=integerInputAtom(name))return integer;
    const auto hash=uint16_t(hashInputUnicode(name,37,map));const auto bucket=table+0x20050+8u*hash;
    auto entry=read<uint64_t>(bucket);
    while(entry){
        if(read<uint16_t>(entry,0x1a)==name.bytes&&!compareInputUnicode(entry+0x1c,name.data,name.bytes,map)){
            write(entry,0x10,read<uint32_t>(entry,0x10)+1u);return read<uint32_t>(entry,0x14);
        }
        entry=read<uint64_t>(entry);
    }
    entry=call(services.allocateMemory,uint64_t(0x1c+2u*(name.bytes>>1)));if(!entry)return 0;
    const auto count=read<uint32_t>(table,0x48);uint32_t index=1;
    if(int32_t(count)>1)while(index<count&&read<uint64_t>(table,0x50+8u*index))++index;
    if(index==0x4000){error(state,0xc0000017);call(services.freeMemory,entry);return 0;}
    const auto atom=index+0xc000u;if(index==count)write(table,0x48,index+1u);
    write(entry,0x14,atom);write(table,0x50+8u*index,entry);
    const auto next=read<uint64_t>(bucket);write(entry,8,uint64_t(0));write(entry,0,next);
    if(next)write(next,8,entry);write(bucket,0,entry);write(entry,0x10,uint32_t(1));
    write(entry,0x18,uint32_t(name.bytes<<16)|hash);std::memcpy(reinterpret_cast<void*>(entry+0x1c),reinterpret_cast<void*>(name.data),name.bytes);
    return atom;
}
uint32_t findInputAtom(uint64_t table,InputUnicodeString name,InputObjectState& state,const InputCaseMap& map){
    if(!name.bytes){error(state,0xc0000033);return 0;}
    if(name.bytes>0x1fe){error(state,0xc000000d);return 0;}
    if(const auto integer=integerInputAtom(name))return integer;
    auto entry=read<uint64_t>(table,0x20050+8u*uint16_t(hashInputUnicode(name,37,map)));
    while(entry){
        if(read<uint16_t>(entry,0x1a)==name.bytes&&!compareInputUnicode(entry+0x1c,name.data,name.bytes,map))return read<uint32_t>(entry,0x14);
        entry=read<uint64_t>(entry);
    }
    error(state,0xc0000034);return 0;
}
uint32_t grabInputAtom(uint64_t table,uint32_t atom,InputObjectState& state){
    if(atom<=0xbfff)return atom;
    if(const auto entry=atomEntry(table,atom)){write(entry,0x10,read<uint32_t>(entry,0x10)+1u);return atom;}
    error(state,0xc0000008);return 0;
}
void releaseInputAtom(uint64_t table,uint32_t atom,InputObjectState& state,InputAtomServices& services){
    if(atom<=0xbfff)return;
    const auto entry=atomEntry(table,atom);if(!entry){error(state,0xc0000008);return;}
    const auto refs=read<uint32_t>(entry,0x10)-1u;write(entry,0x10,refs);if(refs)return;
    auto next=read<uint64_t>(entry);if(next){write(next,8,read<uint64_t>(entry,8));next=read<uint64_t>(entry);}
    const auto previous=read<uint64_t>(entry,8);
    if(previous)write(previous,0,next);else write(table,0x20050+8u*read<uint16_t>(entry,0x18),next);
    write(table,0x50+8u*(atom-0xc000u),uint64_t(0));call(services.freeMemory,entry);
}
void destroyInputAtomTable(uint64_t table,uint64_t ops,InputAtomServices& services){
    checkType(table,ops);for(uint32_t i=0;int32_t(i)<read<int32_t>(table,0x48);++i)call(services.freeMemory,read<uint64_t>(table,0x50+8u*i));
}
void setInputUserAtomTable(uint64_t table,uint64_t ops,uint64_t& userTable,InputObjectState& state,const InputCaseMap& map,InputAtomServices& services){
    checkType(table,ops);write(table,0x30,uint8_t(read<uint8_t>(table,0x30)|1u));userTable=table;call(services.grabObject,table);
    // Native1b8dc..1badd: all28 linker-authored names, including the suffix string.
    const char* names[]={"USER32","ObjectLink","OwnerLink","Native","Binary","FileName","FileNameW","NetworkName","DataObject",
        "Embedded Object","Embed Source","Custom Link Source","Link Source","Object Descriptor","Link Source Descriptor","OleDraw","PBrush","MSDraw",
        "Ole Private Data","Screen Picture","OleClipboardPersistOnFlush","MoreOlePrivateData","Button","Edit","Static","ListBox","ScrollBar","ComboBox"};
    for(const auto* ascii:names){
        std::array<uint16_t,256> unicode;const auto count=uint32_t(std::strlen(ascii))&0x7fffffffu;
        for(uint32_t i=0;i<count;++i)unicode[i]=uint16_t(int16_t(int8_t(ascii[i])));
        addInputAtom(userTable,{reinterpret_cast<uint64_t>(unicode.data()),count*2},state,map,services);
    }
}
}
