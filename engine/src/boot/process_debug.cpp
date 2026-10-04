#include "process_debug.h"
#include <cstring>
#include <stdexcept>

namespace tse::boot {
uint32_t queryProcessDebug(uint64_t handle,uint32_t informationClass,uint64_t output,
                           uint32_t size,uint64_t returnLength,ProcessDebugServices& services) {
    if(informationClass!=31)throw std::invalid_argument("boot: unported NT process information class");
    uint32_t status=0xc0000004;
    if(size==4) {
        status=0xc0000005;
        if(output) {
            if(!services.information||!services.close)
                throw std::logic_error("boot: actual process debug-information/object services are required");
            // wine_server_obj_handle: values not representable as sign-extended
            // LONG use reserved handlefffffff0. Source3af10..3af37.
            const auto narrow=uint32_t(handle);
            const auto signedHandle=uint64_t(int64_t(int32_t(narrow)));
            const auto reply=services.information(handle==signedHandle?narrow:0xfffffff0);
            std::memcpy(reinterpret_cast<void*>(output),&reply.debugFlags,4);
            status=reply.status;
            if(!status) {
                (void)services.close(uint64_t(int64_t(int32_t(reply.debugObject))));
            }else if(status==0xc0000353)status=0; // Native STATUS_PORT_NOT_SET normalization.
        }
    }
    if(returnLength) {
        const uint32_t required=4;
        std::memcpy(reinterpret_cast<void*>(returnLength),&required,4);
    }
    return status;
}
}
