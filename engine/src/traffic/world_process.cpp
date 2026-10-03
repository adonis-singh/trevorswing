#include "tse/world_process.h"
#include <bit>
#include "../core/lifted/runtime.h"

namespace tse::traffic {

void WorldProcess(uint64_t rsp, WorldServices& services) {
    // c4fde0 sub rsp,28; each non-tail call pushes its own return address below that reservation.
    const auto call = [&](uint64_t target, uint32_t returnRva, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0) {
        wr<uint64_t>(rsp - 0x30, G(returnRva));
        services.call(rsp - 0x30, target, a, b, c);
    };
    if (rd<uint8_t>(G(0x3d7a591))) {
        call(G(0xc4ff50), 0xc4fdf6);
        call(G(0xc50940), 0xc4fdfb);
        if (rd<uint8_t>(G(0x42e6b5d))) {
            const auto kind = rd<uint32_t>(G(0x42e6b60));
            if (kind == 0) call(G(0xc3f010), 0xc4fe1f, G(0x42e6b50));
            else if (kind == 1) {
                const auto object = rd<uint64_t>(G(0x42e6b90));
                if (object && rd<uint8_t>(object + 0x28) == 3)
                    call(G(0xc3f950), 0xc4fe3f, G(0x42e6b50));
            }
        }
        call(G(0xd8cc60), 0xc4fe44);
        call(G(0xc50bf0), 0xc4fe49);
        call(G(0x1409300), 0xc4fe4e);
        call(G(0x135da20), 0xc4fe53);
        call(G(0x136a580), 0xc4fe58);
        // c4fe58..c4fe90: encoded pool, rotate order differs from the ped/intelligence pool encodings.
        (void)rd<uint8_t>(G(0x42e4220));
        const auto key = std::rotl(rd<uint64_t>(G(0x42e4230)), 28);
        auto pool = rd<uint64_t>(G(0x42e4228)) ^ key;
        pool = ~std::rotl(std::rotl(pool, int(key & 31) + 4), 32);
        if (!(rd<uint8_t>(G(0x42e4220)) & 1)) pool = 0;
        call(G(0x15a420), 0xc4fea6, pool, G(0xc1fa70), 0);
        call(G(0xf4ff60), 0xc4feb2, G(0x4426e10));
        if (rd<uint8_t>(G(0x42e2c10)))
            call(rd<uint64_t>(rd<uint64_t>(G(0x42e2c00)) + 0x18), 0xc4fecc, G(0x42e2c00));
        if (rd<uint8_t>(G(0x42e2d90)))
            call(rd<uint64_t>(rd<uint64_t>(G(0x42e2d80)) + 0x18), 0xc4fee6, G(0x42e2d80));
        call(G(0x112cef0), 0xc4feeb);
        call(G(0x1a72ef0), 0xc4fef0);
        call(G(0x12c5d30), 0xc4fef5);
        call(G(0x1027a40), 0xc4fefa);
        call(G(0x1f90), 0xc4feff);
        call(G(0x1f90), 0xc4ff04);
        call(G(0x3d6200), 0xc4ff09);
    }
    if (!rd<uint8_t>(G(0x2e9e7d1))) {
        call(G(0x941fb0), 0xc4ff17);
        call(G(0x3101e0), 0xc4ff23, G(0x2ed3ec0));
    }
    call(G(0x2aade0), 0xc4ff28);
    // Native re-reads this gate; a callback may have changed it since entry.
    if (rd<uint8_t>(G(0x3d7a591))) {
        call(G(0x1f90), 0xc4ff3d, G(0x2fa2d00));
        call(G(0x11192d0), 0xc4ff42);
    }
    services.call(rsp, G(0x135ec40));
}

}  // namespace tse::traffic
