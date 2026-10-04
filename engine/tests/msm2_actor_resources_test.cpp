// Actual installed Actor manager/heap creation and pending-record teardown.
#include "msm2_actor_resources.h"
#include "msm2_actor_heaps.h"
#include "msm2_settings_host.h"
#include "msm2_settings.h"
#include "msm2/assets.h"
#include "msm2/installed_image.h"
#include "msm2/archive_language.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

namespace {
template<class T> T Read(const void* memory) {T value;std::memcpy(&value,memory,sizeof value);return value;}
uint64_t checks=0;
void Require(bool value,const char* reason) {++checks;if(!value)throw std::runtime_error(reason);}
}
int main() {
    try {
        const char* home=std::getenv("HOME");
        if(!home)throw std::runtime_error("HOME is needed to locate the installed test data");
        const std::string dir=std::string(home)+"/Games/MSM2";
        tse::Msm2SettingsHost settings(dir);
        Require(settings.initializeSettings(),"actual settings startup");
        tse::Msm2ActorHeaps heaps(settings);
        Require(heaps.initialize(),"actual Actor heap startup");
        msm2::assets::Archives archives(dir);
        const std::array<const char*,2> names={"actors/HRM_BDY_firstHero/Hero_SpiderMan.actor",
                                             "actors/HRM_BDY_firstHero/Hero_MilesMorales.actor"};
        for(const char* name:names) {
            const auto body=archives.Extract(name);const msm2::assets::Dat1 dat1(body);
            Require(Read<uint32_t>(dat1.base+4)==0x521beeb8,"installed Actor DAT1 version");
            Require(!dat1.Find(0x135832c8).empty(),"installed BODY authored components");
        }
        {
            tse::Msm2ActorResources resources(settings,heaps);
            Require(resources.initialize(),"actual registered Actor resource manager");
            const auto* manager=static_cast<const uint8_t*>(resources.manager());
            Require(Read<int32_t>(manager+0x68)==settings.settings().actorAssetCapacity(),"authored resource capacity");
            Require(Read<uint64_t>(manager+0x48)==0x90,"native Actor resource stride");
            Require(resources.create(0,"invalid")==nullptr,"native zero AssetId rejection");
            void* first=nullptr;
            for(unsigned cycle=0;cycle<16;++cycle) {
                for(const char* name:names) {
                    const uint64_t id=msm2::assets::AssetId(name);
                    auto* record=static_cast<uint8_t*>(resources.create(id,name));
                    Require(record!=nullptr,"native resource creation");
                    if(!first)first=record;
                    if(name==names[0])Require(record==first,"bitmap freed slot reuse");
                    const uintptr_t offset=uintptr_t(record)-uintptr_t(Read<void*>(manager+0x40));
                    Require(offset<uint64_t(Read<uint32_t>(manager+0x68))*0x90&&offset%0x90==0,"manager-backed record identity");
                    Require(resources.record(id)==record,"real UID storage lookup");
                    Require(record[0]==2&&Read<uint32_t>(record+4)==1,"native pending status/refcount");
                    Require(Read<uint64_t>(record+8)==id,"installed BODY AssetId");
                    Require(record[3]&8,"actual owned name allocation");
                    Require(std::strcmp(Read<const char*>(record+0x10),name)==0,"actual path bytes");
                    Require(Read<void*>(record+0x30)==nullptr,"pending resource not fabricated as loaded");
                }
                Require(Read<int32_t>(manager+0x6c)==2,"live resource count");
                for(const char* name:names) {
                    const uint64_t id=msm2::assets::AssetId(name);
                    Require(resources.discard(id),"active native cancellation/removal");
                    Require(resources.record(id)==nullptr,"UID removed on cancellation");
                    Require(!resources.discard(id),"missing record discard");
                }
                Require(Read<int32_t>(manager+0x6c)==0,"bitmap count after real teardown");
            }
            //Exercise manager shutdown with one remaining owned pending record.
            Require(resources.create(msm2::assets::AssetId(names[0]),names[0])==first,"pending shutdown record");
        }
        {
            //This startup stage retains the actual installed cold locale. A
            //live locale producer supplies these references when it is bound;
            //the resource owner itself supplies no chosen language.
            auto installed=[&]<class T>(uint32_t rva) {
                const auto bytes=settings.image().bytes(rva,sizeof(T));return Read<T>(bytes.data());
            };
            const int32_t primary=installed.operator()<int32_t>(0xa0160d8);
            const int32_t secondary=installed.operator()<int32_t>(0xa0160d4);
            const uint64_t localized=installed.operator()<uint64_t>(0xbd0ef80);
            const uint32_t initialSequence=installed.operator()<uint32_t>(0xbaa0ed0);
            const msm2::assets::ArchiveLanguageState languages{primary,secondary,localized};
            tse::Msm2ActorResources resources(settings,heaps);
            Require(resources.initialize(),"actual Acquire resource manager startup");
            const auto* manager=static_cast<const uint8_t*>(resources.manager());
            Require(resources.acquire(0,"invalid",archives,languages)==nullptr,"native Acquire zero AssetId rejection");
            Require(Read<uint16_t>(manager+0xc0)==0,"zero ID did not enqueue a record");
            uint32_t sequence=initialSequence;
            for(const char* name:names) {
                const uint64_t id=msm2::assets::AssetId(name);
                const uint16_t before=Read<uint16_t>(manager+0xc0);
                auto* record=static_cast<uint8_t*>(resources.acquire(id,name,archives,languages));
                Require(record&&resources.record(id)==record,"Acquire returned actual UID-backed record");
                Require(record[0]==2&&Read<uint32_t>(record+4)==1,"Acquire preserved native pending status and owner");
                Require(Read<void*>(record+0x30)==nullptr,"Acquire did not fabricate placed data");
                Require(std::strcmp(Read<const char*>(record+0x10),name)==0,"Acquire retained authored name");
                Require(Read<uint16_t>(manager+0xc0)==uint16_t(before+1),"available BODY entered actual queue");
                const uint16_t index=Read<uint16_t>(Read<const uint8_t*>(manager+0xb8)+uint32_t(before)*2);
                Require(Read<const uint8_t*>(manager+0x40)+uint64_t(index)*0x90==record,"queue contains actual record index");
                Require(Read<uint32_t>(Read<const uint8_t*>(manager+0x88)+uint32_t(index)*4)==++sequence,
                        "Acquire retained native priority sequence");
                Require(Read<void*>(Read<const uint8_t*>(manager+0xa0)+uint32_t(index)*8)==nullptr,
                        "Acquire retains actual null consumer");
                Require(resources.acquire(id,name,archives,languages)==record,"resident Acquire preserves identity");
                Require(Read<uint32_t>(record+4)==2,"resident Acquire added actual reference");
                Require(Read<uint16_t>(manager+0xc0)==uint16_t(before+1),"resident Acquire did not duplicate queue work");
            }
            for(const char* name:names)Require(resources.discard(msm2::assets::AssetId(name)),"queued pending discard");
            Require(Read<uint16_t>(manager+0xc0)==0&&Read<int32_t>(manager+0x6c)==0,
                    "actual cancellation removed pending queue and bitmap records");
            //The original explicit '*' description path creates a pending
            //record without a FileSystem call, preserving deferred loading.
            const uint64_t id=msm2::assets::AssetId(names[0]);
            auto* deferred=static_cast<uint8_t*>(resources.acquire(id,"*deferred",archives,languages));
            Require(deferred&&deferred[0]==2,"authored deferred path is pending");
            Require(Read<uint16_t>(manager+0xc0)==0,"deferred path did not enqueue loading");
            Require(resources.discard(id),"deferred native teardown");
        }
        {
            msm2::assets::ArchiveLanguages languages(settings.image());
            languages.initialize(settings.settings().assetManager());
            const auto state=languages.state();
            Require(state.primary==Read<int32_t>(settings.settings().assetManager().b+0x12c),"normal text language from parsed settings");
            Require(state.secondary==Read<int32_t>(settings.settings().assetManager().b+0x128),"normal audio language from parsed settings");
            Require(languages.tag()[3]==0,"native archive tag terminated");
            tse::Msm2ActorResources resources(settings,heaps);
            Require(resources.initialize(),"normal authored-language resource startup");
            const auto* manager=static_cast<const uint8_t*>(resources.manager());
            for(const char* name:names) {
                const uint64_t id=msm2::assets::AssetId(name);
                const uint16_t before=Read<uint16_t>(manager+0xc0);
                auto* record=static_cast<uint8_t*>(resources.acquire(id,name,archives,state));
                Require(record&&resources.record(id)==record,"normal language Acquire preserves real record/UID identity");
                Require(record[0]==2&&Read<uint32_t>(record+4)==1,"normal language Acquire retains pending state/refcount");
                Require(Read<void*>(record+0x30)==nullptr,"normal language Acquire did not fabricate loaded data");
                Require(Read<uint16_t>(manager+0xc0)==uint16_t(before+1),"normal language BODY enters actual load queue");
            }
            for(const char* name:names)Require(resources.discard(msm2::assets::AssetId(name)),"normal language queued teardown");
            Require(Read<uint16_t>(manager+0xc0)==0&&Read<int32_t>(manager+0x6c)==0,"normal language Acquire shutdown is empty");
        }
        std::printf("actual Actor resource startup/create/discard/shutdown: %llu checks, 0 failures\n",
                    static_cast<unsigned long long>(checks));
        return 0;
    } catch(const std::exception& error) {
        std::fprintf(stderr,"Actor resource runtime: %s\n",error.what());return 1;
    }
}
