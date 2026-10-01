// What the engine/tools/lift.py translations of src/ambient need besides their host calls: G and liftCode on the
// mapped GTA image (replay builds define liftImageBase and the liftMap forwarding instead) and the TEB of
// core/lifted/teb.h on its own TLS block. Include after core/lifted/runtime.h inside the namespace that holds the
// translations; core/lifted/teb.h goes at file scope before it.

#ifndef TSE_LIFT_REPLAY
uint64_t G(uint64_t rva) { return gtaAddr(rva); }
uint64_t liftCode(uint64_t p) { return p - kGtaImageBase; }
#endif
void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "lifted GTA code: call at %#llx reached unlifted %#llx\n", (unsigned long long)site,
                 (unsigned long long)target);
    std::abort();
}

// TLS block: +0x638 thread statics initialised, +0x7bc viewport index 0
const bool gTlsSet = (gTlsBlock[0x638] = 1, useTls(reinterpret_cast<uint64_t>(gTlsBlock)), true);
// the TEB as host memory the replay builds' translations may address
void liftHostTeb() {
    liftHostRange(gTeb, sizeof gTeb), liftHostRange(gTlsSlots, sizeof gTlsSlots);
    liftHostRange(gTlsBlock, sizeof gTlsBlock);
}
