// Original 29baad0 -> bounded names/CRC/30bc390/3093b20. Installed registry
// storage is supplied explicitly; original metadata and string bodies are intact.
#include "msm2/components.h"
#include "msm2/strings.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/mman.h>
#include <unistd.h>

#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t seed=0x507269757344444c;
uint64_t Random() {seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
alignas(16) std::array<uint8_t,4096> types;
std::array<std::array<char,512>,10> names;
std::array<uint32_t,64> keys;
std::array<void*,64> rows;
std::array<uint8_t,64> registryBefore,registryExpected;
msm2::settings::Reader reader;
sigjmp_buf failure;
volatile uint64_t lengthResult;
void Fault(int) {siglongjmp(failure,1);}
struct Errors final : msm2::settings::Errors {
  [[noreturn]] void Fatal(msm2::settings::Reader&,const char*) override {std::abort();}
  [[noreturn]] void DivisionFault(msm2::settings::Reader&) override {siglongjmp(failure,1);}
} errors;
}
int main() {
  std::setvbuf(stdout,nullptr,_IOLBF,0);
  const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
  const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
  exe.set_import("vcruntime140.dll!memcpy",reinterpret_cast<void*>(crt.export_va("memcpy")));
  const auto nativeLength=reinterpret_cast<uint64_t(MSABI*)(const char*,uint64_t)>(exe.at(0x3082be0));
  const auto nativeCopy=reinterpret_cast<uint64_t(MSABI*)(char*,uint64_t,const char*)>(exe.at(0x30822a0));
  const auto native=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x29baad0));
  auto* registry=exe.at(0xc14e4b0);auto& baseUid=exe.ref<uint32_t>(0xbae48ac);
  msm2::components::TypeMetadataState state{registry,baseUid};
  std::signal(SIGSEGV,Fault);std::signal(SIGFPE,Fault);
  uint64_t checks=0,empty=0,truncated=0,nulls=0,own=0,fallback=0,absent=0,skipped=0,divisions=0;
  std::array<char,512> source,destination;
  for(unsigned trial=0;trial<100000;++trial) {
    for(auto& ch:source)ch=char(1+Random()%255);
    const unsigned length=trial%512;source[length]=0;
    const char* input=trial%11==0?nullptr:source.data();
    const uint64_t bound=trial%513;
    const uint64_t expectedLength=nativeLength(input,bound),actualLength=msm2::BoundedLength(input,bound);
    Dirty(destination.data(),destination.size());const auto before=destination;
    const uint64_t capacity=input?1+(trial*71)%512:trial%513;
    const uint64_t expected=nativeCopy(destination.data(),capacity,input);const auto expectedBytes=destination;
    destination=before;const uint64_t actual=msm2::CopyBounded(destination.data(),capacity,input);checks+=3;
    if(actualLength!=expectedLength || actual!=expected || destination!=expectedBytes) {
      std::printf("FAIL component strings%u length%llu/%llu copy%llu/%llu bytes%d\n",trial,
        (unsigned long long)actualLength,(unsigned long long)expectedLength,(unsigned long long)actual,
        (unsigned long long)expected,destination!=expectedBytes);return 1;
    }
    empty+=!length;nulls+=!input;truncated+=input && length>=capacity;
  }
  const size_t page=size_t(sysconf(_SC_PAGESIZE));
  auto* guard=static_cast<char*>(mmap(nullptr,page*2,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0));
  if(guard==MAP_FAILED || mprotect(guard+page,page,PROT_NONE))std::abort();
  guard[page-1]='A';
  for(uint64_t bound=0;bound<=1;++bound) {
    const bool expectedFault=sigsetjmp(failure,1)!=0;
    if(!expectedFault)lengthResult=nativeLength(guard+page-1,bound);
    const bool actualFault=sigsetjmp(failure,1)!=0;
    if(!actualFault)lengthResult=msm2::BoundedLength(guard+page-1,bound);
    if(expectedFault!=actualFault || actualFault!=bool(bound)) {std::printf("FAIL bounded name guard%llu fault%d/%d\n",(unsigned long long)bound,actualFault,expectedFault);return 1;}
    ++checks;
  }
  munmap(guard,page*2);
  for(unsigned trial=0;trial<60000;++trial) {
    Dirty(types.data(),types.size());Dirty(registry,registryBefore.size());Dirty(&reader,sizeof reader);
    keys.fill(0);Dirty(rows.data(),sizeof rows);baseUid=uint32_t(Random());
    for(unsigned i=0;i<10;++i) {
      auto* type=types.data()+i*256;
      const unsigned length=(trial+i*13)%256;
      for(unsigned j=0;j<length;++j)names[i][j]=char('A'+(i+j)%26);
      names[i][length]=0;
      Write(type+0x60,trial%37==0?nullptr:names[i].data());
      Write<uint32_t>(type+0x7c,(trial+i)%3?uint32_t(Random()):baseUid);
      std::array<char,256> schemaName;
      const uint64_t used=msm2::BoundedLength(Read<const char*>(type+0x60),256);
      msm2::CopyBounded(schemaName.data(),256,Read<const char*>(type+0x60));
      msm2::CopyBounded(schemaName.data()+used,256-used,"Prius");
      const uint32_t hash=msm2::settings::NameHash(schemaName.data());
      if((i+trial)%4==0)continue;
      const uint64_t product=uint64_t(hash)*0x9e3779b1;
      uint32_t slot=(uint32_t(product)^uint32_t(product>>32))%64;
      while(keys[slot] && keys[slot]!=hash)slot=(slot+1)%64;
      keys[slot]=hash;rows[slot]=(i+trial)%5?types.data()+3072+i*16:nullptr;
    }
    const unsigned parents=trial%10;types[0xe6]=uint8_t(parents);
    for(unsigned i=0;i<parents;++i) {
      auto* parent=types.data()+(i+1)*256;Write(types.data()+0x80+i*8,parent);
      skipped+=Read<uint32_t>(parent+0x7c)==baseUid;
    }
    registry[2]=trial%17?1:0;
    Write(registry+0x10,trial%19?keys.data():nullptr);Write(registry+0x18,rows.data());
    Write<uint32_t>(registry+0x24,trial%53?64:0);Write<uint32_t>(registry+0x2c,8);
    const auto beforeTypes=types;const auto beforeNames=names;
    const auto beforeKeys=keys;const auto beforeRows=rows;
    const auto beforeReader=reader;std::memcpy(registryBefore.data(),registry,registryBefore.size());
    const bool expectedFault=sigsetjmp(failure,1)!=0;
    if(!expectedFault)native(types.data());
    const auto expectedTypes=types;const auto expectedReader=reader;
    std::memcpy(registryExpected.data(),registry,registryExpected.size());
    types=beforeTypes;reader=beforeReader;std::memcpy(registry,registryBefore.data(),registryBefore.size());
    const bool actualFault=sigsetjmp(failure,1)!=0;
    if(!actualFault)msm2::components::InitializeType(types.data(),state,reader,errors);checks+=7;
    if(actualFault!=expectedFault || types!=expectedTypes || names!=beforeNames || keys!=beforeKeys || rows!=beforeRows ||
        std::memcmp(&reader,&expectedReader,sizeof reader) || std::memcmp(registry,registryExpected.data(),registryExpected.size())) {
      std::printf("FAIL component metadata%u fault%d/%d types%d names%d keys%d rows%d reader%d registry%d\n",trial,
        actualFault,expectedFault,types!=expectedTypes,names!=beforeNames,keys!=beforeKeys,rows!=beforeRows,
        std::memcmp(&reader,&expectedReader,sizeof reader)!=0,std::memcmp(registry,registryExpected.data(),registryExpected.size())!=0);return 1;
    }
    divisions+=actualFault;
    if(!actualFault) {
      void* result=Read<void*>(types.data()+0xc8);
      absent+=!result;
      void* ownSchema=msm2::settings::LookupStruct(registry,[&] {
        std::array<char,256> schemaName;const auto* text=Read<const char*>(types.data()+0x60);
        const auto length=msm2::BoundedLength(text,256);msm2::CopyBounded(schemaName.data(),256,text);
        msm2::CopyBounded(schemaName.data()+length,256-length,"Prius");return msm2::settings::NameHash(schemaName.data());
      }(),reader,errors);
      own+=bool(ownSchema);fallback+=result && !ownSchema;
    }
  }
  std::printf("component metadata original:100000 string pairs+2 read-bound guards+60000 schemas/%llu buffer-registry-result-fault checks0;empty%llu null%llu truncated%llu own%llu fallback%llu absent%llu baseSkipped%llu DIV%llu\n",
    (unsigned long long)checks,(unsigned long long)empty,(unsigned long long)nulls,(unsigned long long)truncated,
    (unsigned long long)own,(unsigned long long)fallback,(unsigned long long)absent,(unsigned long long)skipped,(unsigned long long)divisions);
  if(!empty || !nulls || !truncated || !own || !fallback || !absent || !skipped || !divisions)std::abort();
}
