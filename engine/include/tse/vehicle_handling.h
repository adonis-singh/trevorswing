// GTA5_Enhanced model handling setup: 1337d50 called during model stream-in, 134b400 speed calculation.
#pragma once
#include <cstdint>
namespace tse::veh {
// Native CModelInfo/handling layouts. The handling list at G(4359470), 23 class statistics at
// G(471da34), class count G(471dc00), and trailers model hash G(4713cc0) belong to boot state.
// Requires a valid native model class (model+548 & 31 < class count), as the original caller.
// Stack ownership and size follow vehicle.h. This is separate from handling.meta parsing.
void setupModelHandling(uint64_t rsp, uint64_t model);
void handlingTopSpeed(uint64_t rsp, uint64_t model, uint64_t handling);
}
