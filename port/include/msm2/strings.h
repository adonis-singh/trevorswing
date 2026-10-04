#pragma once
namespace msm2 {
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
}  //namespace msm2
