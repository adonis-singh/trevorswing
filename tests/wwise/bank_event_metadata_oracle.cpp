// Unmodified complete2d32ff0 and policy2d331e0, real user banks plus retained optional/count/write-edge fixtures.
#include "msm2/event_lookup.h"
#include "msm2/assets.h"
#include "oracle.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::audio;
namespace {
template<class T> T Get(const uint8_t* p) { T v;std::memcpy(&v,p,sizeof v);return v; }
template<class T> void Put(uint8_t* p,T v) { std::memcpy(p,&v,sizeof v); }
}
int main(int argc,char** argv) {
  auto& o=ts::Oracle::get();
  const auto init=o.fn<MSABI bool (*)(void*,const uint8_t*)>(0x2d32ff0);
  const auto policy=o.fn<MSABI bool (*)(void*,EventPlayPolicy*,uint32_t)>(0x2d331e0);
  std::mt19937 rng(0x2d32ff0);
  size_t checks=0,bad=0,bankCount=0,events=0;
  const auto check=[&](bool good,unsigned n,const char* what) {
    ++checks;if(!good && bad++<12)std::printf("case%u %s differs\n",n,what);
  };
  alignas(8) std::array<uint8_t,0x90> native,port;
  const auto compare=[&](const msm2::assets::Dat1& d,unsigned n) {
    for(auto& b:native)b=uint8_t(rng());port=native;
    BankEventMetadataView view;std::memcpy(&view,port.data()+0x30,sizeof view);
    const bool a=init(native.data(),d.base),b=ReadBankEventMetadata(d,view);
    std::memcpy(port.data()+0x30,&view,sizeof view);
    check(a==b && native==port,n,"whole initializer/guards");return a;
  };
  std::array<uint8_t,512> fixture{};
  Put(fixture.data(),uint32_t(0x44415431));Put(fixture.data()+4,uint32_t(0x66350fbb));
  Put(fixture.data()+8,uint32_t(fixture.size()));Put(fixture.data()+12,uint16_t(5));
  constexpr std::array<uint32_t,5> tags{0x024a788b,0x0e19e37f,0x3e8490a3,0x4765351a,0x53f25238};
  for(unsigned n=0;n<100000;++n) {
    Put(fixture.data()+4,uint32_t(n%9?0x66350fbb:0x66350fba));
    for(size_t i=0;i<tags.size();++i) {
      auto* row=fixture.data()+16+12*i;
      Put(row,tags[i]+uint32_t(rng()%4==0));Put(row+4,uint32_t(128+32*i));Put(row+8,uint32_t(rng()));
      for(size_t j=0;j<32;++j)fixture[128+32*i+j]=uint8_t(rng());
    }
    const auto before=fixture;
    compare(msm2::assets::Dat1(fixture),n);
    check(fixture==before,n,"retained initializer input");
  }
  if(argc>1) {
    msm2::assets::Archives archives("/home/adityas/Games/MSM2");
    std::ifstream list(argv[1]);if(!list)return 2;std::string line;
    const size_t limit=argc>2?std::stoul(argv[2]):SIZE_MAX;
    while(std::getline(list,line) && bankCount<limit) {
      const size_t first=line.find('\t'),second=line.find('\t',first+1);
      if(first==std::string::npos || second==std::string::npos || line.substr(first+1,second-first-1)!="soundbank")continue;
      auto blob=archives.Extract(line.substr(0,first));msm2::assets::Dat1 d(blob);const auto before=blob;
      const bool ready=compare(d,unsigned(bankCount));++bankCount;
      if(ready) {
        BankEventMetadataView view;std::memcpy(&view,port.data()+0x30,sizeof view);
        const auto rows=std::span<const EventPolicyRow>(view.events,view.eventCount);
        for(const auto& row:rows) {
          alignas(8) std::array<uint8_t,40> expected,actual;
          for(auto& b:expected)b=uint8_t(rng());actual=expected;
          const bool a=policy(native.data(),reinterpret_cast<EventPlayPolicy*>(expected.data()+8),row.event);
          const bool b=ReadEventPlayPolicy(rows,view.resources,row.event,*reinterpret_cast<EventPlayPolicy*>(actual.data()+8));
          check(a==b && expected==actual,unsigned(bankCount),"authored policy result/guards");++events;
        }
      }
      check(blob==before,unsigned(bankCount),"complete installed bank input");
    }
  }
  std::printf("bank-event-metadata:100000 retained initializer cases/%zu installed banks/%zu authored event policies/%zu checks/%zu mismatches\n",bankCount,events,checks,bad);
  return bad?1:0;
}
