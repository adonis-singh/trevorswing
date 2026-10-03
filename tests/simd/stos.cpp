// Native string stores against production lift.py emission: full state, flags and unaligned guards.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
struct State {
    std::array<uint64_t,16> g;
    std::array<uint32_t,64> x;
    uint64_t flags;
    bool operator==(const State&)const=default;
};
template<class T>void wr(uint64_t at,T value){std::memcpy((void*)at,&value,sizeof value);}
#include "stos.inc"
void native(State& state,unsigned bits) {
    uint64_t count=state.g[1],destination=state.g[7],value=state.g[0],before=0,after=0;
#define STORE(suffix) asm volatile("pushq %[flags]; popfq; pushfq; popq %[before]; rep stos" suffix "; pushfq; popq %[after]" \
    : "+D"(destination),"+c"(count),[before]"=&r"(before),[after]"=&r"(after) \
    : "a"(value),[flags]"r"(state.flags) : "memory","cc")
    switch(bits){case 8:STORE("b");break;case 16:STORE("w");break;case 32:STORE("l");break;case 64:STORE("q");break;}
#undef STORE
    if((before&0x8c5)!=(after&0x8c5))std::abort();
    state.g[1]=count;state.g[7]=destination;state.flags=after&0x8c5;
}
int main() {
    std::mt19937_64 rng(0x4dc0ebb);uint64_t checks=0,calls=0;
    for(unsigned bits:{8,16,32,64})for(unsigned i=0;i<100000;++i){
        std::array<uint8_t,2304> expected{},actual{};
        for(auto& value:expected)value=uint8_t(rng());actual=expected;
        State reference{},ported{};for(auto& value:reference.g)value=rng();for(auto& value:reference.x)value=uint32_t(rng());
        reference.flags=rng()&0x8c5;reference.g[1]=i%259;const auto offset=uint64_t(32+i%32);
        reference.g[7]=(uint64_t)expected.data()+offset;ported=reference;ported.g[7]=(uint64_t)actual.data()+offset;
        if(i%997==0){reference.g[1]=ported.g[1]=0;reference.g[7]=ported.g[7]=0;}
        native(reference,bits);++calls;
        switch(bits){case 8:stosb(ported);break;case 16:stosw(ported);break;case 32:stosd(ported);break;case 64:stosq(ported);break;}
        ++checks;if(actual!=expected)return std::fprintf(stderr,"REP STOS%u memory case%u\n",bits,i),1;
        ++checks;if(reference.g[7]!=ported.g[7]&&reference.g[7]-(uint64_t)expected.data()!=ported.g[7]-(uint64_t)actual.data())
            return std::fprintf(stderr,"REP STOS%u destination case%u\n",bits,i),1;
        reference.g[7]=ported.g[7];++checks;if(reference!=ported)return std::fprintf(stderr,"REP STOS%u state case%u\n",bits,i),1;
    }
    std::printf("stos_test:%llu native calls/%llu whole-buffer/register/flags checks/0; byte/word/dword/qword,unaligned,null-zero\n",
        (unsigned long long)calls,(unsigned long long)checks);
}
