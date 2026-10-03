#include "teb.h"
#include <stdexcept>

namespace tse {
namespace { thread_local const uint8_t* currentTeb=nullptr; }
const uint8_t* nativeTeb() noexcept { return currentTeb?currentTeb:gTeb; }
NativeTebScope::NativeTebScope(const uint8_t* teb):prior_(currentTeb) {
    if(!teb)throw std::invalid_argument("native TEB scope requires actual storage");
    currentTeb=teb;
}
NativeTebScope::~NativeTebScope() { currentTeb=prior_; }
}
