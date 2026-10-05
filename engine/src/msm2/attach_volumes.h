// MSM2's attach (swing hint) volumes from GTA's .tsvol (docs/re/world-queries.md "Attach volumes"). The records go
// into the SwingHintVolume sphere database the hero queries (GameplayBuiltVolumeSystem<SwingHintVolumeBuilt> at
// .data 0x99e9da0, database at +0x20 = 0x99e9dc0, storage from the system's Init 0x1469140 at application init)
// through the database's own insert 0x3159140, as the system's zone update 0x1469630 inserts a loaded zone's
// records: insert(db, record, record + 0x4c (center, radius), frame [0xc10e708]). A .tsvol record is the zone
// record's 0x74-byte layout (msm2/attach.h SwingVolume). The program's query 0x3159a10 (GatherVolumes 0xf423e0 /
// 0xf430b0) and everything after it then run unchanged.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <string>

#include "volume_index.h"

namespace tse {

class Msm2AttachVolumes final {
public:
    // The module the database lives in: its memory and calls of its own functions (the translation in the program,
    // the exe's machine code in the oracle).
    struct Module {
        virtual ~Module() = default;
        virtual uint8_t* at(uint64_t rva) = 0;
        virtual uint64_t call(uint32_t rva, std::initializer_list<uint64_t> args) = 0;
    };
    enum : uint32_t { kDatabase = 0x99e9dc0, kInsert = 0x3159140, kQuery = 0x3159a10, kFrame = 0xc10e708 };

    // Inserts every record of `tsvolPath`, record i in slot i; stops when a record gets another slot (the database
    // is not empty, full, or its Init has not run).
    Msm2AttachVolumes(Module& module, const std::string& tsvolPath);
    // The records the database points at (held here for the database's lifetime).
    msm2host::VolumeIndex& volumes() { return volumes_; }

private:
    msm2host::VolumeIndex volumes_;
};

}  // namespace tse
