// Installed class declarations through original static writers, then the same
// real registry services used by runtime callers. No executable input is run by
// InstalledComponentTypes; only this differential test maps the original code.
#include "msm2/component_source.h"
#include "msm2/installed_image.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t rng=0x496e7374616c6c65;
uint64_t Random() {rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);for(size_t i=0;i<n;i+=8)Write(b+i,Random());}
std::vector<std::string> duplicates;
struct Services final : msm2::components::StaticTypeServices {
  void DuplicateClass(const char* name) override {duplicates.emplace_back(name);}
} services;
void MSABI Duplicate(const char*,const char* name) {services.DuplicateClass(name);}
bool Same(const std::array<uint8_t,0xe8>& expected,const void* record,
          const msm2::components::InstalledComponentTypes::Class& input,
          std::span<const msm2::components::InstalledComponentTypes::Class> classes,ts::PeImage& exe) {
  auto actual=expected;std::memcpy(actual.data(),record,actual.size());
  const auto* name=Read<const char*>(actual.data()+0x60);
  const auto* wanted=Read<const char*>(expected.data()+0x60);
  if(name!=wanted) {
    if(!name || !wanted || std::strcmp(name,wanted))return false;
    Write(actual.data()+0x60,wanted);
  }
  const void* parent=Read<void*>(actual.data()+0x80);
  for(const auto& c:classes)if(parent==c.record)Write(actual.data()+0x80,exe.at(c.recordRva));
  if(actual==expected)return true;
  for(size_t i=0;i<actual.size();++i)if(actual[i]!=expected[i]) {
    std::fprintf(stderr,"class %.*s root%x byte%zx original%02x port%02x\n",int(input.name.size()),input.name.data(),input.initializerRva,i,expected[i],actual[i]);break;
  }
  return false;
}
}
int main() {
  const std::string dir=std::string(std::getenv("HOME"))+"/Games/MSM2";
  msm2::assets::InstalledImage installed(dir);
  msm2::components::InstalledComponentTypes source(installed);
  auto exe=ts::PeImage::load(dir+"/Spider-Man2.exe");
  exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Duplicate));
  const auto classes=source.classes();
  auto& gate=exe.ref<uint8_t>(0x9f017b8);auto& nativeHead=exe.ref<void*>(0xbae4930);
  auto& nativeCount=exe.ref<int32_t>(0xbae4938);auto& dependencies=exe.ref<void*>(0xbae4940);
  auto& nativeSequence=exe.ref<uint16_t>(0xbae4924);
  uint64_t checks=0,disabled=0,duplicateCount=0,created=0;
  for(size_t index=0;index<classes.size();++index) {
    const auto& input=classes[index];
    for(unsigned trial=0;trial<1000;++trial) {
      Dirty(input.record,0xe8);
      // Cold PE class names are NULL. Duplicate cases supply the actual installed
      // declaration name, preserving original diagnostics and untouched bytes.
      const auto instruction=installed.bytes(input.initializerRva+0x1b,7);
      const uint32_t nameRva=input.initializerRva+0x22+Read<int32_t>(instruction.data()+3);
      Write(static_cast<uint8_t*>(input.record)+0x60,exe.at(nameRva));
      if(trial%5==1)Write(static_cast<uint8_t*>(input.record)+0x7c,msm2::settings::NameHash(input.name.data()));
      std::array<uint8_t,0xe8> initial;std::memcpy(initial.data(),input.record,initial.size());
      std::memcpy(exe.at(input.recordRva),initial.data(),initial.size());
      gate=trial%5?uint8_t(Random()|1):0;
      const uint16_t sequence=uint16_t(Random());nativeSequence=sequence;
      nativeHead=nullptr;dependencies=nullptr;nativeCount=int32_t(Random());const int32_t count=nativeCount;
      duplicates.clear();reinterpret_cast<void(MSABI*)()>(exe.at(input.initializerRva))();
      const auto expectedDuplicates=duplicates;
      std::array<uint8_t,0xe8> expected;std::memcpy(expected.data(),exe.at(input.recordRva),expected.size());
      const int32_t expectedCount=nativeCount;const uint16_t expectedSequence=nativeSequence;
      const bool expectedHead=nativeHead==exe.at(input.recordRva);
      void* head=nullptr;void* deps=nullptr;int32_t portCount=count;uint16_t portSequence=sequence;
      msm2::components::TypeRegistrationState state{head,portCount,deps,gate,&portSequence};
      duplicates.clear();source.initialize(index,state,services);
      const bool okay=Same(expected,input.record,input,classes,exe) && expectedCount==portCount &&
        expectedSequence==portSequence && expectedHead==(head==input.record) && !deps && duplicates==expectedDuplicates;
      ++checks;
      if(!okay) {std::fprintf(stderr,"installed class trial%u root%x failed\n",trial,input.initializerRva);return 1;}
      if(!gate)++disabled;else if(!duplicates.empty())++duplicateCount;else ++created;
    }
  }
  // All cold records come from installed data, not a captured initialization
  // snapshot. Execute the real parents in precisely the public call sequence.
  msm2::components::InstalledComponentTypes cold(installed);
  nativeHead=nullptr;nativeCount=0;dependencies=nullptr;nativeSequence=0;gate=1;
  for(const auto& c:cold.classes()) {
    const auto original=installed.bytes(c.recordRva,0xe8);std::memcpy(exe.at(c.recordRva),original.data(),original.size());
  }
  for(const auto& c:cold.classes())reinterpret_cast<void(MSABI*)()>(exe.at(c.initializerRva))();
  void* head=nullptr;void* deps=nullptr;int32_t count=0;uint16_t sequence=0;
  msm2::components::TypeRegistrationState state{head,count,deps,gate,&sequence};
  cold.initialize(state,services);
  if(count!=nativeCount || sequence!=nativeSequence)return 1;
  for(const auto& c:cold.classes()) {
    std::array<uint8_t,0xe8> expected;std::memcpy(expected.data(),exe.at(c.recordRva),expected.size());
    auto actual=expected;std::memcpy(actual.data(),c.record,actual.size());
    const void* next=Read<void*>(actual.data()+0x88);
    for(const auto& other:cold.classes())if(next==other.record)Write(actual.data()+0x88,exe.at(other.recordRva));
    if(!Same(expected,actual.data(),c,cold.classes(),exe))return 1;
    if(cold.find(msm2::settings::NameHash(c.name.data()))!=c.record)return 1;
    ++checks;
  }
  std::printf("installed BODY declarations %zu classes/%llu checks/0 differences,disabled%llu duplicate%llu created%llu,property IDs%u\n",classes.size(),(unsigned long long)checks,(unsigned long long)disabled,(unsigned long long)duplicateCount,(unsigned long long)created,sequence);
}
