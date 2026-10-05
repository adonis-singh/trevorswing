#include "msm2/asset_queue_identity.h"
#include "msm2/assets.h"
#include "msm2/installed_image.h"
#include "msm2/strings.h"
#include <array>
#include <cstring>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace msm2::assets {
namespace {
template<class T> T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
void* Identity(void* output,const char* path){
    if(!path||!*path){Write<uint64_t>(output,0);return output;}
    std::string_view text(path);
    //307b1e0 omits leading/trailing separators before the canonical path CRC.
    auto separator=[](char c){return c=='/'||c=='\\';};
    while(!text.empty()&&separator(text.front()))text.remove_prefix(1);
    while(!text.empty()&&separator(text.back()))text.remove_suffix(1);
    const uint64_t id=AssetId(text);
    Write<uint32_t>(output,uint32_t(id));
    Write<uint32_t>(static_cast<uint8_t*>(output)+4,uint32_t(id>>32));
    return output;
}
[[noreturn]] void Schema(){throw std::runtime_error("MSM2 installed queue identity source changed");}
uint32_t LeaTarget(InstalledImage& image,uint32_t instruction,std::array<uint8_t,3> opcode){
    const auto code=image.bytes(instruction,7);
    if(std::memcmp(code.data(),opcode.data(),3))Schema();
    const int64_t target=int64_t(instruction)+7+Read<int32_t>(code.data()+3);
    if(target<0||target>UINT32_MAX)Schema();
    return uint32_t(target);
}
std::vector<char> InstalledString(InstalledImage& image,uint32_t rva){
    std::vector<char> text;
    for(uint32_t i=0;i<1u<<20;++i){
        const auto byte=image.bytes(rva+i,1);text.push_back(char(byte[0]));
        if(!byte[0])return text;
    }
    Schema();
}
}
void* PathIdentity(void* output,const char* path){return Identity(output,path);}
void* EventBankIdentity(void* output,const AssetQueueIdentityPaths& paths){return Identity(output,paths.eventBank);}
const char* LocalizationAssetPath(LocalizationPathState state,const AssetQueueIdentityPaths& paths){
    if(!state.initialized){
        uint64_t length=CopyBounded(state.path.data(),511,paths.localizationDirectory);
        for(const char* piece:{paths.separator,paths.localizationFilename}){
            if(!piece)break;
            length+=CopyBounded(state.path.data()+length,511-length,piece);
        }
        state.initialized=1;
    }
    return state.path.data();
}
void* LocalizationIdentity(void* output,LocalizationPathState state,const AssetQueueIdentityPaths& paths){
    return Identity(output,LocalizationAssetPath(state,paths));
}
struct AssetQueueIdentities::Impl {
    std::vector<char> event,directory,separator,filename;
    std::array<char,512> path;
    uint8_t initialized;
    explicit Impl(InstalledImage& image){
        event=InstalledString(image,LeaTarget(image,0x2d54736,{0x48,0x8d,0x15}));
        filename=InstalledString(image,LeaTarget(image,0x2adc21f,{0x48,0x8d,0x05}));
        separator=InstalledString(image,LeaTarget(image,0x2adc23e,{0x4c,0x8d,0x0d}));
        directory=InstalledString(image,LeaTarget(image,0x2adc245,{0x4c,0x8d,0x05}));
        const uint32_t buffer=LeaTarget(image,0x2adc22f,{0x48,0x8d,0x1d});
        const auto cold=image.bytes(buffer,path.size());std::memcpy(path.data(),cold.data(),cold.size());
        const auto flag=image.bytes(0x2adc216,7);
        constexpr uint8_t cmp[]{0x80,0x3d};if(std::memcmp(flag.data(),cmp,2)||flag[6])Schema();
        const int64_t target=int64_t(0x2adc216)+7+Read<int32_t>(flag.data()+2);
        if(target<0||target>UINT32_MAX)Schema();
        initialized=image.bytes(uint32_t(target),1)[0];
    }
    AssetQueueIdentityPaths paths() const{return {event.data(),directory.data(),separator.data(),filename.data()};}
    LocalizationPathState state(){return {path,initialized};}
};
AssetQueueIdentities::AssetQueueIdentities(InstalledImage& image):impl_(std::make_unique<Impl>(image)){}
AssetQueueIdentities::~AssetQueueIdentities()=default;
void* AssetQueueIdentities::eventBankIdentity(void* output) const{return EventBankIdentity(output,impl_->paths());}
void* AssetQueueIdentities::localizationIdentity(void* output){return LocalizationIdentity(output,impl_->state(),impl_->paths());}
const char* AssetQueueIdentities::localizationPath(){return LocalizationAssetPath(impl_->state(),impl_->paths());}
} // namespace msm2::assets
