// Included after runtime.h: portable register/memory effects of the installed Wine UCRT.
#pragma once
// Installed Wine UCRT sse2_memmove RVA17160: preserve register and caller-stack side effects.
inline void liftCrtMemmove(LiftCpu& c,uint64_t rsp) {
    auto& g=c.g;
    wr<uint64_t>(rsp-8,g[6]); wr<uint64_t>(rsp-16,g[7]);
    uint64_t d=g[1],s=g[2];g[9]=d-s;
    const bool back=g[9]<g[8];
    if(back) { d+=g[8];s+=g[8]; }
    auto scalar=[&](unsigned n) {
        if(back) { s-=n;d-=n; }
        if(n==1)wr<uint8_t>(d,rd<uint8_t>(s));
        if(n==2)wr<uint16_t>(d,rd<uint16_t>(s));
        if(n==4)wr<uint32_t>(d,rd<uint32_t>(s));
        if(!back) { s+=n;d+=n; }
    };
    auto block=[&](unsigned n) {
        if(back) { s-=n*16;d-=n*16; }
        for(unsigned i=0;i<n;++i)c.x[i]=ld128(s+i*16);
        for(unsigned i=0;i<n;++i)st128(d+i*16,c.x[i]);
        if(!back) { s+=n*16;d+=n*16; }
    };
    auto shr=[](uint64_t& v,unsigned n) { bool bit=(v>>(n-1))&1;v>>=n;return bit; };
    if(g[8]>=4) {
        g[9]=d;
        if(shr(g[9],1)) { scalar(1);--g[8];if(!back)++g[9]; }
        if(shr(g[9],1)) { scalar(2);g[8]-=2;if(!back)++g[9]; }
        if(g[8]>=16) {
            if(shr(g[9],1)) { scalar(4);g[8]-=4;if(!back)++g[9]; }
            if(shr(g[9],1)) { scalar(4);scalar(4);g[8]-=8; }
            while(g[8]>=64) { block(4);g[8]-=64; }
            g[9]=g[8];g[8]&=15;
            if(shr(g[9],5))block(1);
            if(shr(g[9],1))block(2);
        }
        g[9]=g[8];g[8]&=3;
        if(shr(g[9],3))scalar(4);
        if(shr(g[9],1)) { scalar(4);scalar(4); }
    }
    if(shr(g[8],1))scalar(1);
    if(shr(g[8],1))scalar(2);
    g[0]=g[1];
    // Native POPs observe any destination alias of the saved-register slots.
    g[7]=rd<uint64_t>(rsp-16);g[6]=rd<uint64_t>(rsp-8);
}
// Installed Wine UCRT memset RVA5e520: small scalar and overlapping SIMD end stores.
inline void liftCrtMemset(LiftCpu& c,uint64_t) {
    auto& g=c.g;g[0]=g[1];g[2]&=255;g[1]=0x0101010101010101ull;g[2]*=g[1];
    if(g[8]<=15) {
        if(g[8]>7) { wr<uint64_t>(g[0],g[2]);wr<uint64_t>(g[0]+g[8]-8,g[2]); }
        else if(g[8]>3) { wr<uint32_t>(g[0],g[2]);wr<uint32_t>(g[0]+g[8]-4,g[2]); }
        else if(g[8]>1) { wr<uint16_t>(g[0],g[2]);wr<uint16_t>(g[0]+g[8]-2,g[2]); }
        else if(g[8])wr<uint8_t>(g[0],g[2]);
        return;
    }
    uint64_t lanes[2]={g[2],g[2]};std::memcpy(&c.x[0],lanes,16);
    st128(g[0],c.x[0]);st128(g[0]+g[8]-16,c.x[0]);
    if(g[8]<=32)return;
    st128(g[0]+16,c.x[0]);g[2]=g[8]-32;st128(g[0]+g[8]-32,c.x[0]);
    if(g[8]<=64)return;
    g[1]=g[0]&31;g[8]=(g[1]+g[2])&~31ull;g[2]=g[0]-g[1]+32;g[1]=g[2]+g[8];
    if(g[2]>=g[1])return;
    g[8]=((g[8]-1)>>5)+1;g[1]=0;
    do { ++g[1];st128(g[2],c.x[0]);g[2]+=32;st128(g[2]-16,c.x[0]); }while(g[1]<g[8]);
}
