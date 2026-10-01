// What the engine/tools/lift.py translations of src/ambient need besides their host calls: G and liftCode on the
// mapped GTA image (replay builds define liftImageBase and the liftMap forwarding instead), the Wine CRT math and a
// Windows TEB for gs operands. Include after core/lifted/runtime.h inside the namespace that holds the translations.

#ifndef TSE_LIFT_REPLAY
uint64_t G(uint64_t rva) { return gtaAddr(rva); }
uint64_t liftCode(uint64_t p) { return p - kGtaImageBase; }
#endif
void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "lifted GTA code: call at %#llx reached unlifted %#llx\n", (unsigned long long)site,
                 (unsigned long long)target);
    std::abort();
}

float crtSinf(float x) { return msm2::crt_sinf(x); }
float crtCosf(float x) { return msm2::crt_cosf(x); }
float crtAcosf(float x) { return msm2::crt_acosf(x); }
float crtAtan2f(float y, float x) { return msm2::crt_atan2f(y, x); }
float crtPowf(float x, float y) { return msm2::crt_powf(x, y); }

// Windows TEB for gs operands: +0x58 TLS array, every slot the same block; +0x638 thread statics initialised,
// +0x7bc viewport index 0
alignas(16) uint8_t gTeb[0x60], gTlsBlock[0x1000];
uint8_t* gTlsArray[64];
struct TebInit {
    TebInit() {
        for (uint8_t*& s : gTlsArray) s = gTlsBlock;
        uint8_t** a = gTlsArray;
        std::memcpy(gTeb + 0x58, &a, sizeof a);
        gTlsBlock[0x638] = 1;
    }
} gTebInit;
// the TEB as host memory the replay builds' translations may address
void liftHostTeb() {
    liftHostRange(gTeb, sizeof gTeb), liftHostRange(gTlsArray, sizeof gTlsArray);
    liftHostRange(gTlsBlock, sizeof gTlsBlock);
}
