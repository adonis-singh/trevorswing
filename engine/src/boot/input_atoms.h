// Installed GE-Proton11-3 atom parents1b240..1bd2d and NLS case-map7e987..7ea5d.
#pragma once
#include "input_classes.h"
#include <filesystem>
#include <span>
#include <vector>

namespace tse::boot {
struct InputCaseMapReadServices {
    std::function<int64_t(int32_t fd,uint64_t buffer,uint64_t bytes,uint64_t offset)> read;
    std::function<uint64_t(uint64_t bytes)> allocate;
    std::function<void(const char* path)> fatal; // native invalid-file diagnostic, must not return
};
// Native7e993..7ea57: three headers, malloc, live casemap write, then payload read.
uint32_t readInputCaseMap(int32_t fd,const char* path,uint64_t& caseMap,InputCaseMapReadServices&);
class InputCaseMap {
public:
    // Decode the actual installed l_intl.nls data consumed by load_intl_file.
    explicit InputCaseMap(std::span<const uint8_t> file);
    explicit InputCaseMap(std::span<const uint16_t> decodedWords);
    static InputCaseMap load(const std::filesystem::path&);
    uint16_t upper(uint16_t) const;
    std::span<const uint16_t> words() const {return words_;}
private:
    std::vector<uint16_t> words_;
    void validate() const;
};
uint32_t hashInputUnicode(InputUnicodeString,uint32_t buckets,const InputCaseMap&);
int32_t compareInputUnicode(uint64_t left,uint64_t right,uint32_t bytes,const InputCaseMap&);
uint32_t integerInputAtom(InputUnicodeString);

struct InputAtomServices {
    std::function<uint64_t(uint64_t ops)> allocateObject;
    std::function<uint64_t(uint64_t bytes)> allocateMemory; // canonical mem_alloc, including55 fill/error
    std::function<uint64_t(uint64_t)> grabObject;
    std::function<void(uint64_t)> freeMemory;
};
uint64_t createInputAtomTable(uint64_t atomOps,InputAtomServices&);
void setInputUserAtomTable(uint64_t table,uint64_t atomOps,uint64_t& userTable,
                          InputObjectState&,const InputCaseMap&,InputAtomServices&);
uint32_t addInputAtom(uint64_t table,InputUnicodeString,InputObjectState&,const InputCaseMap&,InputAtomServices&);
uint32_t findInputAtom(uint64_t table,InputUnicodeString,InputObjectState&,const InputCaseMap&);
uint32_t grabInputAtom(uint64_t table,uint32_t atom,InputObjectState&);
void releaseInputAtom(uint64_t table,uint32_t atom,InputObjectState&,InputAtomServices&);
void destroyInputAtomTable(uint64_t table,uint64_t atomOps,InputAtomServices&);
class InputAtomStorage {
public:
    uint64_t userTable() const {return userTable_;} // native get_user_atom_table1b440
    void setUserTable(uint64_t table,uint64_t atomOps,InputObjectState& state,
                      const InputCaseMap& map,InputAtomServices& services){
        setInputUserAtomTable(table,atomOps,userTable_,state,map,services);
    }
private:
    uint64_t userTable_=0; // native cold linker global, written only by the original setter
};
}
