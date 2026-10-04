#pragma once
#include <bit>
#include <cstdint>
#include <cstring>
namespace msm2 {
// 3098730: negative references use their signed low32 offset from this field.
inline const void* RelativeData(const void* field) {
    uint64_t value;std::memcpy(&value,field,sizeof value);
    if(std::bit_cast<int64_t>(value)<0)
        value=uintptr_t(field)+uint64_t(int64_t(std::bit_cast<int32_t>(uint32_t(value))));
    return reinterpret_cast<const void*>(uintptr_t(value));
}
//Native identical30cfaf0/30cfb30: last nonempty path component, retaining its start across trailing separators.
inline const char* PathBasename(const char* text) {
    if(!text)return nullptr;
    const char* name=text;bool afterSlash=true;
    for(const char* p=text;*p;++p) {
        if(*p=='/'||*p=='\\')afterSlash=true;
        else {if(afterSlash)name=p;afterSlash=false;}
    }
    return name;
}
// 3082be0: nullable source, reads through text[limit] when it has no earlier NUL.
inline uint64_t BoundedLength(const char* text,uint64_t limit) {
    if(!text)return 0;
    const volatile char* cursor=text;
    uint64_t length=0;
    if(!*cursor)return length;
    do {
        const uint64_t remaining=limit;
        ++cursor;--limit;
        if(!remaining)break;
        ++length;
    } while(*cursor);
    return length;
}
// 30822a0: nonnull sources require capacity >= 1; only copied bytes and NUL are written.
inline uint64_t CopyBounded(char* destination,uint64_t capacity,const char* source) {
    uint64_t length=0;
    if(source) {
        length=std::strlen(source);
        const int64_t last=std::bit_cast<int64_t>(capacity-1);
        if(std::bit_cast<int64_t>(length)>last)length=std::bit_cast<uint64_t>(last);
        std::memcpy(destination,source,size_t(length));
    }
    destination[length]=0;
    return length;
}
}  //namespace msm2
