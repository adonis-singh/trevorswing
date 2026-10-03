// Native GS-relative accesses use the caller's actual TEB, or the boot thread's default storage.
#pragma once
#include <cstdint>

namespace tse {
const uint8_t* nativeTeb() noexcept;
// Borrows the entire TEB without copying it or changing its TLS slots. Nested calls
// restore the previous owner on normal and exceptional exits; never share a mutable
// TEB across concurrently executing guests. The caller retains its storage.
class NativeTebScope {
public:
    explicit NativeTebScope(const uint8_t* teb);
    ~NativeTebScope();
    NativeTebScope(const NativeTebScope&)=delete;
    NativeTebScope& operator=(const NativeTebScope&)=delete;
private:
    const uint8_t* prior_;
};
}
