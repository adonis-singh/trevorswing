// Original settings bootstrap decoder, profile matcher, lexer, units and filters.
// Imported character/string operations use the installed Wine UCRT; its locale provider is controlled.
#include "msm2/settings.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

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
std::jmp_buf failureJump;
bool fatal;
std::string fatalText;
struct Env final : Errors {
    [[noreturn]] void Fatal(Reader&,const char* message) override { fatal=true; fatalText=message; std::longjmp(failureJump,1); }
} errors;
[[noreturn]] void MSABI NativeFatal(Reader* r,const char* text) { errors.Fatal(*r,text); }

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
}

int main() {
    const std::string home=std::getenv("HOME");
    auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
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
        if(!setjmp(failureJump))expected=nativeFilter(&reader);
        const bool expectedFatal=fatal;const std::string expectedMessage=fatalText;
        expectedReader=reader;expectedToken=token;reader=savedReader;token=savedToken;
        fatal=false;fatalText.clear();bool got=false;
        if(!setjmp(failureJump))got=ReadFilter(reader,profiles,errors);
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
    std::printf("settings input original: decode201/%llu bytes0, profile60000/%llu checks0; lexer%llu number%llu string%llu unit%llu filter%llu/%llu whole-reader/value/return checks0; units%llu accepted/%llu null/%llu alias, fatalfilters%llu\n",
        (unsigned long long)decodedBytes,(unsigned long long)profileChecks,(unsigned long long)lexerCalls,(unsigned long long)numberCalls,
        (unsigned long long)stringCalls,(unsigned long long)unitCalls,(unsigned long long)filterCalls,(unsigned long long)checks,
        (unsigned long long)acceptedUnits,(unsigned long long)nullUnits,(unsigned long long)aliasUnits,(unsigned long long)fatalFilters);
    std::printf("settings bootstrap original: initialize%llu/%llu filenamealiases/%llu inputaliases; profileadds%llu/%llu gated/%llu duplicate; containerlookups%llu/%llu objectaliases/%llu countaliases/%llu hits; all whole-buffer/return checks0\n",
        (unsigned long long)initializations,(unsigned long long)filenameAliases,(unsigned long long)inputAliases,
        (unsigned long long)profileAdds,(unsigned long long)gatedAdds,(unsigned long long)duplicateAdds,
        (unsigned long long)lookups,(unsigned long long)containerAliases,(unsigned long long)countAliases,(unsigned long long)hits);
    std::printf("lexer observed kinds:");for(unsigned i=0;i<kinds.size();++i)if(kinds[i])std::printf(" %u:%llu",i,(unsigned long long)kinds[i]);std::puts("");
}
