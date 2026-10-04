#include "msm2/settings.h"
#include "tse/simd.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cstring>

namespace msm2::settings {
namespace {
template<class T> T Read(const void* p) { T v; std::memcpy(&v,p,sizeof v); return v; }
template<class T> void Write(void* p,T v) { std::memcpy(p,&v,sizeof v); }
// The installed UCRT C-locale classifications used by314ff30 (signed char arguments).
bool Space(int8_t c) { return c==' ' || (c>=9 && c<=13); }
bool Digit(int8_t c) { return c>='0' && c<='9'; }
constexpr auto CrcTable() {
    std::array<uint32_t,256> table{};
    for (uint32_t i=0;i<256;++i) {
        uint32_t value=i;
        for (unsigned bit=0;bit<8;++bit) value=(value>>1)^((value&1)?0xedb88320u:0u);
        table[i]=value;
    }
    return table;
}
constexpr auto profileCrc=CrcTable();
uint32_t ProfileByte(uint32_t hash,uint8_t c) {
    if (uint8_t(c-'A')<=25) c+=32;
    return (hash>>8)^profileCrc[c^uint8_t(hash)];
}
//307f6a0: median/pseudomedian pivot, equal-key partitions, insertion fallback and tail recursion.
int64_t CompareHash(const uint8_t* a,const uint8_t* b) {
    return int64_t(Read<uint32_t>(a))-int64_t(Read<uint32_t>(b));
}
uint8_t* MedianHash(uint8_t* a,uint8_t* b,uint8_t* c) {
    if(CompareHash(a,b)<0) {
        if(CompareHash(b,c)<0) return b;
        return CompareHash(a,c)<0?c:a;
    }
    if(CompareHash(b,c)>0) return b;
    return CompareHash(a,c)<0?a:c;
}
void SwapHashBytes(uint8_t* a,uint8_t* b,uint64_t bytes,bool words) {
    if(words) {
        for(uint64_t i=0;i<bytes;i+=4) {
            const uint32_t left=Read<uint32_t>(a+i),right=Read<uint32_t>(b+i);
            Write(a+i,right);Write(b+i,left);
        }
    } else {
        for(uint64_t i=0;i<bytes;++i) {
            const uint8_t left=a[i],right=b[i];a[i]=right;b[i]=left;
        }
    }
}
void InsertHashes(uint8_t* base,uint64_t count,uint64_t stride,bool words) {
    const auto* end=base+count*stride;
    for(auto* entry=base+stride;entry<end;entry+=stride) {
        auto* p=entry;
        while(p>base && CompareHash(p-stride,p)>0) {
            SwapHashBytes(p-stride,p,stride,words);
            p-=stride;
        }
    }
}
void QuickHashes(uint8_t* base,uint64_t count,uint64_t stride) {
    const bool words=((uintptr_t(base)|stride)&3)==0;
    for(;;) {
        if(count<7) {InsertHashes(base,count,stride,words);return;}
        auto* pivot=base+(count/2)*stride;
        if(count>7) {
            auto* left=base;
            auto* right=base+(count-1)*stride;
            if(count>40) {
                const uint64_t step=(count/8)*stride;
                left=MedianHash(left,left+step,left+step*2);
                pivot=MedianHash(pivot-step,pivot,pivot+step);
                right=MedianHash(right-step*2,right-step,right);
            }
            pivot=MedianHash(left,pivot,right);
        }
        SwapHashBytes(base,pivot,stride,words);
        auto* a=base+stride;
        auto* b=a;
        auto* c=base+(count-1)*stride;
        auto* d=c;
        bool swapped=false;
        for(;;) {
            while(b<=c) {
                const int64_t compared=CompareHash(b,base);
                if(compared>0) break;
                if(!compared) {SwapHashBytes(a,b,stride,words);a+=stride;swapped=true;}
                b+=stride;
            }
            while(b<=c) {
                const int64_t compared=CompareHash(c,base);
                if(compared<0) break;
                if(!compared) {SwapHashBytes(c,d,stride,words);d-=stride;swapped=true;}
                c-=stride;
            }
            if(b>c) break;
            SwapHashBytes(b,c,stride,words);
            b+=stride;c-=stride;swapped=true;
        }
        if(!swapped) {InsertHashes(base,count,stride,words);return;}
        auto* end=base+count*stride;
        const uint64_t left=uint64_t(b-a),right=uint64_t(d-c);
        const uint64_t leftSwap=std::min(uint64_t(a-base),left);
        SwapHashBytes(base,b-leftSwap,leftSwap,words);
        const uint64_t rightSwap=std::min(right,uint64_t(end-d-stride));
        SwapHashBytes(b,end-rightSwap,rightSwap,words);
        if(left>stride) QuickHashes(base,left/stride,stride);
        if(right<=stride) return;
        base=end-right;count=right/stride;
    }
}
}

void DecodeEmbedded(std::span<uint8_t> text,std::array<uint8_t,32>& key) {
    unsigned previous=0,index=0;
    for (auto& byte:text) {
        const uint8_t saved=byte;
        byte=key[previous]^key[index]^saved;
        key[(previous+index)&31]=saved;
        index=(index+1)&31;
        previous=saved&31;
    }
}
uint32_t ProfileHash(const char* name,uint32_t length) {
    if (!name || !length) return 0;
    uint32_t hash=0xedb88320;
    while (length--) hash=ProfileByte(hash,uint8_t(*name++));
    return hash;
}
uint32_t NameHash(const char* name,uint32_t length) {
    if(!name || std::bit_cast<int32_t>(length)<=0) return 0;
    uint32_t hash=0xedb88320;
    while(length--) hash=(hash>>8)^profileCrc[uint8_t(*name++)^uint8_t(hash)];
    return hash;
}
uint32_t NameHash(const char* name) {
    if(!name || !*name) return 0;
    uint32_t hash=0xedb88320;
    while(*name) hash=(hash>>8)^profileCrc[uint8_t(*name++)^uint8_t(hash)];
    return hash;
}
uint32_t TokenHash(const Token& token) {
    const auto* text=Read<const uint8_t*>(token.b+0x10);
    uint64_t remaining=Read<uint64_t>(token.b+0x18);
    if(!text || !remaining) return 0;
    if(token.b[0x20]) return NameHash(reinterpret_cast<const char*>(text),uint32_t(remaining));
    uint32_t hash=0xedb88320;
    uint8_t previous=0;
    do {
        uint8_t c=*text++;
        const uint64_t prior=remaining--;
        if(c=='\\') {
            if(previous!=c) {remaining=prior;previous=c;continue;}
            previous=0;
        } else if(previous=='\\') {
            switch(c) {
                case '"':break;
                case 'n':c='\n';break;
                case 'r':c='\r';break;
                case 't':c='\t';break;
                default:hash=(hash>>8)^profileCrc[uint8_t(hash)^'\\'];--remaining;break;
            }
            previous=0;
        }
        hash=(hash>>8)^profileCrc[uint8_t(hash)^c];
    } while(remaining);
    return hash;
}
bool ProfileActive(const char* name,uint32_t length,std::span<const uint32_t> profiles) {
    return std::binary_search(profiles.begin(),profiles.end(),ProfileHash(name,length));
}
void AddProfile(const char* name,uint8_t enabled,uint8_t initialized,int32_t& count,uint32_t* hashes) {
    if (!enabled || initialized) return;
    uint32_t hash=0;
    if (name && *name) {
        hash=0xedb88320;
        while (*name) hash=ProfileByte(hash,uint8_t(*name++));
    }
    const int32_t saved=count;
    for (int64_t i=0;i<saved;++i) if (hashes[i]==hash) return;
    hashes[int64_t(saved)]=hash;
    count=std::bit_cast<int32_t>(uint32_t(saved)+1);
}
void RegisterContainer(Container* container,uint8_t enabled,uint8_t initialized,int32_t& count,Container*& head) {
    if(!enabled || initialized) return;
    Container* saved=Read<Container*>(&head);
    Write<uint32_t>(&count,Read<uint32_t>(&count)+1);
    Write(reinterpret_cast<uint8_t*>(container)+0x18,saved);
    Write(&head,container);
}
void InitializeSystem(SystemState& s,SystemEnv& env) {
    s.initialized=1;
    env.HeapInitialize(s.heap,s.memory,0x10000,"Settings Heap",0x2040,8,nullptr,1);
    const uint64_t bytes=uint64_t(int64_t(s.containerCount))<<4;
    auto* allocated=static_cast<ContainerEntry*>(env.Allocate(s.heap,bytes,"Settings::InitSystem",0));
    Container* container=Read<Container*>(&s.containers);
    Write(&s.table,allocated);
    int64_t remaining=s.containerCount;
    ContainerEntry* sortData=allocated;
    if(remaining>0) {
        uint64_t offset=0;
        do {
            const uint32_t hash=NameHash(Read<const char*>(container));
            sortData=Read<ContainerEntry*>(&s.table);
            auto* entry=reinterpret_cast<uint8_t*>(sortData)+offset;
            Write(entry,hash);
            Write(entry+8,container);
            container=Read<Container*>(reinterpret_cast<const uint8_t*>(container)+0x18);
            offset+=16;
        } while(--remaining);
    }
    env.Sort(sortData,int64_t(s.containerCount),16,SortKey::Container);
    env.Sort(s.profiles,int64_t(s.profileCount),4,SortKey::Profile);
    remaining=s.containerCount;
    if(remaining>0) {
        uint64_t offset=0;
        do {
            const auto* table=Read<const uint8_t*>(&s.table);
            const auto* node=Read<const uint8_t*>(table+offset+8);
            const auto* metadata=Read<const uint8_t*>(node+0x10);
            void* object=Read<void*>(node+8);
            void* initialize=Read<void*>(metadata+0x100);
            if(initialize) env.Initialize(initialize,object,s.heap);
            else env.Reset(Read<void*>(metadata+0xd8),object);
            offset+=16;
        } while(--remaining);
    }
}
void SortHashes(void* data,int64_t count,SortKey key) {
    if(count<=0) return;
    QuickHashes(static_cast<uint8_t*>(data),uint64_t(count),key==SortKey::Container?16:4);
}
Binding* FindContainer(Binding* out,uint32_t hash,const int32_t& count,const ContainerEntry* const& table) {
    //31546e6 captures count before zeroing the output; table is loaded afterwards and reread on hit.
    uint32_t remaining=uint32_t(count);
    Write<uint64_t>(out->b,0);
    Write<uint64_t>(out->b+8,0);
    const auto* entries=table;
    uint32_t first=0;
    while (remaining) {
        const uint32_t middle=remaining>>1;
        const uint32_t found=first+middle;
        if (entries[found].hash>hash) remaining=middle;
        else if (entries[found].hash<hash) { first=found+1; remaining=(remaining-1)>>1; }
        else {
            const auto* container=table[found].container;
            Write(out->b,Read<void*>(reinterpret_cast<const uint8_t*>(container)+8));
            Write(out->b+8,Read<void*>(reinterpret_cast<const uint8_t*>(container)+0x10));
            break;
        }
    }
    return out;
}
bool InitializeReader(Reader& reader,const char* text,uint64_t bytes,const char* filename,uint8_t mode,void* context) {
    std::memset(reader.b,0,sizeof reader.b);
    reader.b[0xd88]=mode;
    Write(reader.b+0xd90,context);
    Write(reader.b+8,text+bytes);
    Write(reader.b,text);
    Write<uint32_t>(reader.b+0x10,1);
    if (filename) {
        const size_t length=std::min<size_t>(std::strlen(filename),255);
        std::memcpy(reader.b+0x14,filename,length);
        reader.b[0x14+length]=0;
    } else reader.b[0x14]=0;
    reader.b[0x140]=0;
    Write<uint32_t>(reader.b+0xd48,0);
    return NextToken(reader,reader.b+0x118);
}
void RestartStringInput(Reader& reader) {
    const char* current=Read<const char*>(reader.b);
    const char* end=Read<const char*>(reader.b+8);
    while(current!=end && Space(int8_t(*current))) {
        if(*current=='\n')Write<uint32_t>(reader.b+0x10,Read<uint32_t>(reader.b+0x10)+1);
        ++current;
    }
    Write(reader.b,current);
}
InputState* SubstituteInput(Reader& reader,InputState& saved,const char* text,int32_t length) {
    //3153d40 saves0x118 bytes, then the distinct40-byte current token before redirecting input.
    for(unsigned offset=0;offset<0x110;offset+=16) {
        std::array<uint8_t,16> word;
        std::memcpy(word.data(),reader.b+offset,16);std::memcpy(saved.b+offset,word.data(),16);
    }
    Write(saved.b+0x110,Read<uint64_t>(reader.b+0x110));
    std::array<uint8_t,32> token;
    std::memcpy(token.data(),reader.b+0x118,32);std::memcpy(saved.b+0x118,token.data(),32);
    Write(saved.b+0x138,Read<uint64_t>(reader.b+0x138));
    Write(reader.b,text);
    Write(reader.b+8,reinterpret_cast<const char*>(uintptr_t(text)+uint64_t(int64_t(length))));
    Write<uint32_t>(reader.b+0x10,1);
    const auto* filename=reinterpret_cast<const char*>(saved.b+0x14);
    const size_t bytes=std::min<size_t>(std::strlen(filename),255);
    std::memcpy(reader.b+0x14,filename,bytes);reader.b[0x14+bytes]=0;
    NextToken(reader,reader.b+0x118);
    return &saved;
}

bool ReadNumber(Reader& reader,void* out) {
    auto* token=static_cast<uint8_t*>(out);
    const auto* p=Read<const char*>(reader.b);
    Write(token+8,p);
    const bool negative=*p=='-';
    if (negative) Write(reader.b,++p);
    uint64_t remaining=uint64_t(Read<const char*>(reader.b+8)-p);
    uint64_t number=0;
    if (remaining>1 && p[0]=='0' && (p[1]=='X' || p[1]=='x')) {
        p+=2;
        Write(reader.b,p);
        Write(token+8,p);
        for (;;) {
            const uint8_t c=*p;
            unsigned digit;
            if (uint8_t(c-'0')<=9) digit=c-'0';
            else if (uint8_t(c-'a')<=5) digit=c-'a'+10;
            else if (uint8_t(c-'A')<=5) digit=c-'A'+10;
            else break;
            number=(number<<4)|digit;
            Write(reader.b,++p);
        }
        Write<uint32_t>(token,8);
        Write<uint64_t>(token+0x10,negative?uint64_t(0)-number:number);
        return true;
    }
    while (remaining && Digit(int8_t(*p))) {
        number=number*10+uint8_t(*p)-'0';
        Write(reader.b,++p);
        --remaining;
    }
    if (!remaining || *p!='.') {
        Write<uint64_t>(token+0x10,negative?uint64_t(0)-number:number);
        Write<uint32_t>(token,8);
        return true;
    }
    Write(reader.b,++p);
    --remaining;
    //315182c uses the native unsigned64->double split for values with bit63 set.
    double value=(number>>63)?double(int64_t((number>>1)|(number&1)))*2.0:double(int64_t(number));
    double multiplier=0.1;
    while (remaining && Digit(int8_t(*p))) {
        const double add=double(uint8_t(*p)-'0')*multiplier;
        value=value+add;
        multiplier=multiplier*0.1;
        Write(reader.b,++p);
        --remaining;
    }
    uint64_t bits=std::bit_cast<uint64_t>(value);
    if (negative) bits^=uint64_t(1)<<63;
    Write(token+0x10,bits);
    Write<uint32_t>(token,9);
    return true;
}

bool ReadString(Reader& reader,void* out,uint32_t mode) {
    auto* token=static_cast<uint8_t*>(out);
    const auto* p=Read<const char*>(reader.b);
    const auto* end=Read<const char*>(reader.b+8);
    Write(token+8,p);
    bool multi=false;
    if (mode==1) {
        if (*p=='"') {
            if (p[1]=='$') {
                if (end-p<4) { Write<uint32_t>(token,24); return false; }
                if (uint8_t(p[2]-'1')>8 || p[3]!='"') { Write<uint32_t>(token,23); return false; }
                Write<uint32_t>(token,7);
                Write<uint32_t>(token+0x10,uint32_t(int8_t(p[2]))-'0');
                Write(reader.b,p+4);
                return true;
            }
            if (end-p<2) { Write<uint32_t>(token,24); return false; }
            ++p;
        } else if (*p=='|') {
            if (end-p<4) { Write<uint32_t>(token,24); return false; }
            if (p[1]!='|') { Write<uint32_t>(token,23); return false; }
            multi=true;
            p+=2;
        } else if (*p=='$') {
            if (end-p<2) { Write<uint32_t>(token,24); return false; }
            if (uint8_t(p[1]-'1')>8) { Write<uint32_t>(token,23); return false; }
            Write<uint32_t>(token,6);
            Write<uint32_t>(token+0x10,uint32_t(int8_t(p[1]))-'0');
            Write(reader.b,p+2);
            return true;
        } else { Write<uint32_t>(token,23); return false; }
    }
    Write<uint32_t>(token,5);
    Write(token+0x10,p);
    Write<uint8_t>(token+0x20,multi);
    const char* stop=nullptr;
    uint32_t escapes=0;
    uint8_t previous=0;
    if (multi || mode==2) {
        while (p!=end) {
            const uint8_t c=*p++;
            if (previous=='|' && c=='|' && (p==end || *p!='|')) { stop=p-2; break; }
            previous=c;
        }
    } else {
        while (p!=end) {
            const auto* character=p;
            const uint8_t c=*p++;
            if (previous=='\\') {
                const unsigned bit=uint8_t(c-'\\');
                if ((bit<=24 && ((0x1440001u>>bit)&1)) || c=='"') ++escapes;
                previous=0;
            } else {
                if ((mode==1 && c=='"') || (mode!=1 && !c)) { stop=character; break; }
                previous=c;
            }
        }
    }
    if (mode!=1 && p==end && !stop) stop=end;
    if (!stop) { Write<uint32_t>(token,24); return false; }
    const uint64_t length=uint64_t(stop-Read<const char*>(token+0x10))-uint64_t(int64_t(int32_t(escapes)));
    Write(token+0x18,length);
    Write(reader.b,p);
    return true;
}

bool NextToken(Reader& reader,void* out) {
    auto* token=static_cast<uint8_t*>(out);
    for (;;) {
        const auto* p=Read<const char*>(reader.b);
        const auto* end=Read<const char*>(reader.b+8);
        while (p!=end && Space(int8_t(*p))) {
            if (*p=='\n') Write<uint32_t>(reader.b+0x10,Read<uint32_t>(reader.b+0x10)+1);
            ++p;
        }
        Write(reader.b,p);
        Write<uint32_t>(token+4,Read<uint32_t>(reader.b+0x10));
        Write(token+8,Read<const char*>(reader.b));
        p=Read<const char*>(reader.b);
        const uint64_t remaining=uint64_t(Read<const char*>(reader.b+8)-p);
        if (!remaining) { Write<uint32_t>(token,24); return true; }
        const uint8_t c=*p;
        const uint8_t next=remaining>1?uint8_t(p[1]):0;
        const unsigned letter=uint8_t(c-'A');
        if (letter<=57 && ((0x3ffffff43ffffffull>>letter)&1)) {
            Write(token+8,p);
            Write(token+0x10,Read<const char*>(reader.b));
            uint64_t length=1;
            Write(token+0x18,length);
            ++p;
            const auto* identifierEnd=Read<const char*>(reader.b+8);
            while (p!=identifierEnd) {
                const uint8_t ch=*p;
                const unsigned bit=uint8_t(ch-'0');
                if (!((bit<=42 && ((0x7fffffe03ffull>>bit)&1)) || uint8_t(ch-'a')<=25 || ch=='_')) break;
                ++p;
                Write(token+0x18,++length);
            }
            Write<uint32_t>(token,0);
            const auto* start=Read<const char*>(reader.b);
            if (length==4 && std::memcmp(start,"true",4)==0) {
                Write<uint8_t>(token+0x10,1); Write<uint32_t>(token,10);
            } else if (length==5 && std::memcmp(start,"false",5)==0) {
                Write<uint8_t>(token+0x10,0); Write<uint32_t>(token,10);
            }
            Write(reader.b,p);
            return true;
        }
        if (Digit(int8_t(c)) || ((c=='-' || c=='.') && Digit(int8_t(next))) ||
            (remaining>2 && c=='-' && next=='.' && Digit(int8_t(p[2])))) return ReadNumber(reader,out);
        uint32_t kind=0;
        switch (c) {
            case '!':kind=3;break;
            case '"':return ReadString(reader,out,1);
            case '&':kind=18;break;
            case '(':kind=11;break;
            case ')':kind=12;break;
            case ',':kind=21;break;
            case '.':kind=1;break;
            case '=':kind=2;Write<uint32_t>(token+0x10,0);break;
            case '?':kind=4;break;
            case '[':kind=15;break;
            case ']':kind=16;break;
            case '^':kind=20;break;
            case '{':kind=13;break;
            case '|':if(next=='|')return ReadString(reader,out,1);kind=19;break;
            case '}':kind=14;break;
        }
        if (kind) { Write(token,kind); Write(reader.b,Read<const char*>(reader.b)+1); return true; }
        if (c=='-' && next=='-') { Write<uint32_t>(token,22); Write(reader.b,p+2); return true; }
        if (c=='$' && uint8_t(next-'1')<=8) {
            Write<uint32_t>(token,17); Write<uint32_t>(token+0x10,uint32_t(int8_t(next))-'0');
            Write(reader.b,p+2); return true;
        }
        if (next=='=' && (c=='*' || c=='+' || c=='-' || c=='/')) {
            Write<uint32_t>(token,2);
            Write<uint32_t>(token+0x10,c=='+'?1:c=='-'?2:c=='*'?3:4);
            Write(reader.b,p+2); return true;
        }
        if (c=='#' || (c=='/' && next=='/')) {
            while (p!=end && *p!='\n') Write(reader.b,++p);
            continue;
        }
        if (c=='%' && remaining>4 && std::memcmp(p+1,"file",4)==0) {
            p+=5;
            Write(reader.b,p);
            while (p!=end && Space(int8_t(*p))) {
                if (*p=='\n') Write<uint32_t>(reader.b+0x10,Read<uint32_t>(reader.b+0x10)+1);
                ++p;
            }
            Write(reader.b,p);
            const auto* lineEnd=static_cast<const char*>(std::memchr(p,'\n',Read<const char*>(reader.b+8)-p));
            if (lineEnd) {
                Write<uint32_t>(token,24);
                const size_t length=std::min<size_t>(lineEnd-Read<const char*>(reader.b),255);
                Write<uint32_t>(reader.b+0x10,1);
                std::memcpy(reader.b+0x14,Read<const char*>(reader.b),length);
                reader.b[0x14+length]=0;
                Write(reader.b,lineEnd+1);
                continue;
            }
        }
        if (!c) { Write<uint32_t>(token,24); return true; }
        Write<uint32_t>(token,23);
        Write(reader.b,Read<const char*>(reader.b)+1);
        return true;
    }
}

bool ReadUnit(Reader& reader,void* value) {
    if (Read<uint32_t>(reader.b+0x118)) return false;
    const auto* text=Read<const char*>(reader.b+0x128);
    const uint64_t n=Read<uint64_t>(reader.b+0x130);
    unsigned shift=0;
    if (n==2 && std::memcmp(text,"MB",2)==0) shift=20;
    else if (n==1 && text[0]=='M') shift=20;
    else if (n==2 && std::memcmp(text,"KB",2)==0) shift=10;
    else if (n==1 && text[0]=='K') shift=10;
    else if (n==2 && std::memcmp(text,"GB",2)==0) shift=30;
    else if (n==1 && text[0]=='G') shift=30;
    if (!shift) return false;
    NextToken(reader,reader.b+0x118);
    if (value) {
        auto* bytes=static_cast<uint8_t*>(value);
        Write<uint64_t>(bytes+0x10,Read<uint64_t>(bytes+0x10)<<shift);
    }
    return true;
}
void SkipFilters(Reader& reader,Errors& errors) {
    if(!reader.b[0x140] && !Read<uint32_t>(reader.b+0xd48)) return;
    auto* token=reader.b+0x118;
    while(Read<uint32_t>(token)==4) {
        NextToken(reader,token);
        if(Read<uint32_t>(token)==3) {
            NextToken(reader,token);
            if(Read<uint32_t>(token)!=0) errors.Fatal(reader,"A filter name must follow a !");
        } else if(Read<uint32_t>(token)!=0) errors.Fatal(reader,"A filter name or ! must follow a ?");
        NextToken(reader,token);
    }
}
bool ReadFilter(Reader& reader,std::span<const uint32_t> profiles,Errors& errors) {
    const bool invert=Read<uint32_t>(reader.b+0x118)==3;
    if (invert) NextToken(reader,reader.b+0x118);
    if (Read<uint32_t>(reader.b+0x118)!=0) errors.Fatal(reader,"Filter does not have a valid name");
    std::array<uint8_t,32> saved;
    std::memcpy(saved.data(),reader.b+0x118,saved.size());
    NextToken(reader,reader.b+0x118);
    return ProfileActive(Read<const char*>(saved.data()+0x10),uint32_t(Read<uint64_t>(saved.data()+0x18)),profiles)^invert;
}
void ParseStatement(Reader& reader,StatementEnv& env) {
    const uint8_t savedSkip=reader.b[0x140];
    SkipFilters(reader,env);
    auto* token=reader.b+0x118;
    while(Read<uint32_t>(token)==4) {
        NextToken(reader,token);
        const bool inverted=Read<uint32_t>(token)==3;
        if(inverted) NextToken(reader,token);
        if(Read<uint32_t>(token)!=0) env.Fatal(reader,"Filter does not have a valid name");
        std::array<uint8_t,32> filter;
        std::memcpy(filter.data(),token,filter.size());
        NextToken(reader,token);
        if(env.IsProfileActive(Read<const char*>(filter.data()+0x10),Read<uint32_t>(filter.data()+0x18))==inverted) {
            reader.b[0x140]=1;
            SkipFilters(reader,env);
            break;
        }
    }
    const bool alias=Read<uint32_t>(token)==22;
    if(alias) {
        NextToken(reader,token);
        if(Read<uint32_t>(token)!=0) env.Fatal(reader,"Found a command alias (--) without an identifier");
        std::array<uint8_t,32> name;
        std::memcpy(name.data(),token,name.size());
        NextToken(reader,token);
        if(!reader.b[0x140]) {
            if(Read<uint32_t>(reader.b+0xd48))
                env.Fatal(reader,"Defining a command alias inside a command alias is not supported");
            const auto* text=Read<const char*>(name.data()+0x10);
            const uint32_t length=Read<uint32_t>(name.data()+0x18);
            uint32_t hash=0;
            if(std::bit_cast<int32_t>(length)>0) {
                hash=0xedb88320;
                for(uint32_t i=0;i<length;++i) hash=ProfileByte(hash,uint8_t(text[i]));
            }
            Write(reader.b+0xd48,hash);
            Write(reader.b+0xd50,reinterpret_cast<const void*>(uintptr_t(text)+uint64_t(int64_t(std::bit_cast<int32_t>(length)))));
        }
    }
    SkipFilters(reader,env);
    const int32_t selected=env.SelectExpression(reader);
    if(Read<uint32_t>(token)==13) {
        NextToken(reader,token);
        while(Read<uint32_t>(token)!=14) ParseStatement(reader,env);
        NextToken(reader,token);
    } else env.Assignment(reader);
    const uint32_t depth=Read<uint32_t>(reader.b+0x144)-uint32_t(selected);
    Write(reader.b+0x144,depth);
    const int64_t offset=Read<int32_t>(reader.b+int64_t(std::bit_cast<int32_t>(depth))*32+0x150);
    reader.b[0x948+offset]=0;
    if(alias && Read<uint32_t>(reader.b+0xd48)) {
        if(Read<void*>(reader.b+0xd60) && Read<void*>(reader.b+0xd58)) {
            auto* record=static_cast<uint8_t*>(env.AllocateAlias(Read<void*>(reader.b+0xd58),40,0,0));
            const auto* path=reinterpret_cast<const char*>(reader.b+0x948);
            const uint64_t capacity=std::strlen(path)+1;
            void* copy=env.AllocateAlias(Read<void*>(reader.b+0xd58),capacity,0,0);
            //30822a0 re-reads the source after allocation; a callback may have changed it.
            const uint64_t copied=std::min<uint64_t>(std::strlen(path),capacity-1);
            std::memcpy(copy,path,size_t(copied));
            static_cast<uint8_t*>(copy)[copied]=0;
            Write(record,copy);
            Write(record+0x10,Read<uint64_t>(reader.b+0xd50));
            Write(record+0x18,Read<uint64_t>(reader.b+0x120));
            Write<uint64_t>(record+0x20,0);
            auto& map=*Read<HashMap*>(reader.b+0xd60);
            void* slot=FindMap(map,Read<uint32_t>(reader.b+0xd48),reader,env);
            if(slot) {
                auto* tail=Read<uint8_t*>(slot);
                while(auto* next=Read<uint8_t*>(tail+0x20)) tail=next;
                Write(tail+0x20,record);
            } else {
                //Lookup or allocation callbacks may have changed the map/hash.
                slot=InsertMap(*Read<HashMap*>(reader.b+0xd60),Read<uint32_t>(reader.b+0xd48),reader,env);
                if(slot) Write(slot,record);
            }
        }
        Write<uint32_t>(reader.b+0xd48,0);
    }
    reader.b[0x140]=savedSkip;
}
void ParseAll(Reader& reader,StatementEnv& env) {
    while(Read<uint32_t>(reader.b+0x118)!=24) ParseStatement(reader,env);
}
bool ParserEnv::IsProfileActive(const char* text,uint32_t length) {
    return ProfileActive(text,length,{profiles_,size_t(profileCount_)});
}
int32_t ParserEnv::SelectExpression(Reader& reader) {
    return settings::SelectExpression(reader,containerCount_,table_,*this);
}
void ParserEnv::Assignment(Reader& reader) {ParseAssignment(reader,*this);}
void ParserEnv::Index(Reader& reader,const Token& token) {SelectNamedIndex(reader,token,*this);}
void* ParserEnv::Insert(HashMap& map,uint32_t hash,Reader& reader) {return InsertMap(map,hash,reader,*this);}
void ParserEnv::String(void* field,const char* text,uint32_t length,uint32_t hash,void* context,bool raw) {
    StringField(field,text,length,hash,context,raw);
}
bool RunParser(ParseCallback callback,Reader& reader,void* context) {
    const uint32_t csr=tse::simd::getcsr();
    try {callback(reader,context);return true;}
    catch(const ParseFailure&) {tse::simd::setcsr(csr);return false;}
}
bool ParseBuffer(Reader& reader,void* map,void* heap,StatementEnv& env) {
    Write(reader.b+0xd60,map);Write(reader.b+0xd58,heap);
    return RunParser([](Reader& r,void* context) {ParseAll(r,*static_cast<StatementEnv*>(context));},reader,&env);
}
int32_t LoadBuffer(const char* text,uint64_t bytes,const char* filename,void* map,void* heap,
                   uint8_t mode,void* context,StatementEnv& env) {
    Reader reader;
    InitializeReader(reader,text,bytes,filename,uint8_t(mode*2)|1,context);
    return !ParseBuffer(reader,map,heap,env);
}
void InitializeContexts(void* const* fallback,ContextLifecycleState& s,ContextLifecycleEnv& env) {
    const uint32_t count=s.capacity;
    const uint64_t entryBytes=uint64_t(count)*0xf8,identityBytes=uint64_t(count)*8;
    const uint64_t pageBytes=s.pageBytes;
    if(!pageBytes)env.DivisionFault();
    const uint64_t pages=(entryBytes-1+identityBytes+pageBytes)/pageBytes;
    auto* entries=static_cast<uint8_t*>(env.AllocatePages(pageBytes,pages,0,"DDL::Init()"));
    for(uint32_t i=0;i<count;++i) {
        auto* entry=entries+uint64_t(i)*0xf8;
        //30a412f..418c writes every entry byte;30f9700 installs the actual heap allocator.
        std::memset(entry,0,0xf8);
        Write<uint64_t>(entry+0xa0,8);Write(entry+0xc8,s.linearType);Write(entry+0xe0,s.heapType);
    }
    auto* identities=reinterpret_cast<uint64_t*>(uintptr_t(entries)+entryBytes);
    std::memset(identities,0,size_t(identityBytes));
    s.entries=entries;s.threadIds=identities;s.count=std::bit_cast<int32_t>(count);
    std::atomic_ref<uint32_t>(s.spin).exchange(0,std::memory_order_seq_cst);  //3083330 XCHG
    void* heap=*fallback;
    if(heap)s.fallback=heap;
    else heap=s.fallback;
    if(!heap) {
        if(!s.createFallback)return;
        heap=&s.defaultHeap;
        if(s.staticGuard>env.ThreadEpoch()) {
            env.BeginStatic(s.staticGuard);
            if(s.staticGuard==-1) {
                env.ConstructHeap(s.defaultHeap);
                env.RegisterDestructor(s.destructor);
                env.EndStatic(s.staticGuard);
            }
        }
        env.ConfigureHeap(s.defaultHeap,s.fallbackBytes,"DDL Default Fallback Heap",0xc0,4,s.parent,4);
        s.fallback=heap;s.owned=1;
    }
    //30f9850 writes only +8; the shared allocator's type and remaining bytes are retained.
    Write(static_cast<uint8_t*>(s.sharedContext)+8,heap);
}
void DestroyContexts(ContextLifecycleState& s,ContextLifecycleEnv& env) {
    if(void* heap=s.fallback) {
        if(s.owned)env.DestroyHeap(heap);
        Write<uint64_t>(static_cast<uint8_t*>(s.sharedContext)+8,0);
        s.fallback=nullptr;s.owned=0;
    }
    env.FreePages(s.entries,s.pageBytes,"DDL");
    s.entries=nullptr;s.threadIds=nullptr;s.count=0;
}
void Bootstrap(const char* const* profiles,int32_t count,const char* text,uint64_t bytes,
                BootstrapState& s,BootstrapEnv& env) {
    auto add=[&](const char* name) {AddProfile(name,s.enabled,s.initialized,s.profileCount,s.profiles);};
    //3074b30(2) selects the native Windows data profile, independent of the port's host OS.
    add("windows");add("final");add("nixxes");add("prod");
    std::array<char,256> module;
    if(env.ModuleFilename(nullptr,module)) {
        //30d0c60 cuts the last extension only after the last slash;30cfaf0 preserves trailing slashes.
        char* extension=nullptr;
        for(char* p=module.data();*p;++p) {
            if(*p=='/' || *p=='\\')extension=nullptr;
            if(*p=='.')extension=p;
        }
        if(extension)*extension=0;
        char* basename=module.data();bool afterSlash=true;
        for(char* p=module.data();*p;++p) {
            if(*p=='/' || *p=='\\')afterSlash=true;
            else {if(afterSlash)basename=p;afterSlash=false;}
        }
        const uint64_t length=std::strlen(basename);
        for(uint64_t i=0;i<length;++i)basename[i]=char(uint8_t(env.LowerCase(int8_t(basename[i]))));
        add(basename);
    }
    for(int64_t i=0;i<int64_t(count);++i)add(profiles[i]);
    env.InitializeSystem();
    env.LoadBuffer(text,bytes,"embedded",nullptr,nullptr,1,nullptr);
    s.complete=1;  //Native completion is written even when the parser reports an error.
}
void BootstrapEmbedded(std::span<uint8_t,0x16481> text,std::array<uint8_t,32>& key,
                        const char* profile,BootstrapState& state,BootstrapEnv& env) {
    const char* profiles[]={"game",profile};
    DecodeEmbedded(text,key);
    Bootstrap(profiles,2,reinterpret_cast<const char*>(text.data()),text.size(),state,env);
}
}  // namespace msm2::settings
