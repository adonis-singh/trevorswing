// File system imports of the MSM2 program platform: Windows paths through Msm2Win32::hostPath, POSIX files behind
// handles. The install directory is read-only to the program.
#include "win32.h"
#include <algorithm>
#include <cerrno>
#include <dirent.h>
#include <map>
#include <mutex>
#include <vector>
#include <sys/xattr.h>
#include <cstring>
#include <fcntl.h>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
std::u16string WideAt(uint64_t p) {std::u16string s;if(!p)return s;for(char16_t ch;(ch=Rd<char16_t>(p))!=0;p+=2)s+=ch;return s;}
using Kind=Win32Objects::Object::Kind;
// errno -> Win32 error (Wine's FILE_GetNtStatus/RtlNtStatusToDosError for the cases files reach)
uint32_t Win32Error(int e) {
    switch(e) {
    case ENOENT: return 2;     // ERROR_FILE_NOT_FOUND
    case ENOTDIR: return 3;    // ERROR_PATH_NOT_FOUND
    case EACCES: case EPERM: case EROFS: return 5;
    case EEXIST: return 183;   // ERROR_ALREADY_EXISTS (80 ERROR_FILE_EXISTS for CREATE_NEW)
    case ENOSPC: return 112;
    default: return 31;        // ERROR_GEN_FAILURE
    }
}
// A directory search as kernelbase FindFirstFileExW (FindExInfoStandard) over ntdll's NtQueryDirectoryFile
// (FileBothDirectoryInformation): the directory's entries matching the mask, "." and ".." first, the rest sorted
// case-insensitively (init_cached_dir_data); each with its stat information when returned.
struct FindEntry {std::u16string longName,shortName;std::string unixPath;};
struct FindSearch {std::vector<FindEntry> entries;size_t next=0;bool isRoot=false;};
std::mutex findMutex;
std::map<uint64_t,FindSearch> findSearches;  // by the FIND_FIRST_INFO block's address (the handle)
char16_t Upper(char16_t c) {
    if(c>=0x80)Stop("a non-ASCII name in a directory search");
    return c>=u'a'&&c<=u'z'?char16_t(c-32):c;
}
bool IsWildcard(char16_t c) {return c==u'*'||c==u'?'||c==u'>'||c==u'<';}
// match_filename_part (case-insensitive)
bool MatchPart(const char16_t* name,const char16_t* nameEnd,const char16_t* mask,const char16_t* maskEnd) {
    while(name<nameEnd&&mask<maskEnd) {
        switch(*mask) {
        case u'*': {
            mask++;
            while(mask<maskEnd&&*mask==u'*')mask++;
            if(mask==maskEnd)return true;
            while(name<nameEnd) {
                const char16_t c=*mask==u'"'?u'.':*mask;
                if(!IsWildcard(c))while(name<nameEnd&&Upper(*name)!=Upper(c))name++;
                if(MatchPart(name,nameEnd,mask,maskEnd))return true;
                ++name;
            }
            break;
        }
        case u'<': {
            bool hadDot=false;
            ++mask;
            while(name<nameEnd) {
                const char16_t* nextDot=name;
                while(nextDot<nameEnd&&*nextDot!=u'.')++nextDot;
                if(nextDot==nameEnd&&hadDot)break;
                if(nextDot<nameEnd) {hadDot=true;++nextDot;}
                if(mask<maskEnd) {
                    while(name<nextDot) {
                        const char16_t c=*mask==u'"'?u'.':*mask;
                        if(!IsWildcard(c))while(name<nextDot&&Upper(*name)!=Upper(c))name++;
                        if(MatchPart(name,nameEnd,mask,maskEnd))return true;
                        ++name;
                    }
                }
                name=nextDot;
            }
            break;
        }
        case u'?':mask++;name++;break;
        case u'>':
            mask++;
            if(*name==u'.') {while(mask<maskEnd&&*mask==u'>')mask++;if(mask==maskEnd)name++;}
            else name++;
            break;
        default: {
            const char16_t c=*mask==u'"'?u'.':*mask;
            if(Upper(c)!=Upper(*name))return false;
            mask++;name++;
            break;
        }
        }
    }
    while(mask<maskEnd&&(*mask==u'*'||*mask==u'<'||*mask==u'"'||*mask==u'>'))mask++;
    return name==nameEnd&&mask==maskEnd;
}
bool MatchFilename(const std::u16string& name,const std::u16string& mask) {
    size_t length=name.size();
    if(length==2&&name[0]==u'.'&&name[1]==u'.')--length;
    return MatchPart(name.data(),name.data()+length,mask.data(),mask.data()+mask.size());
}
bool InvalidDosChar(char16_t c) {
    if(c>0x7f)return true;
    return std::u16string_view(u"*?<>|\"+=,;[] ~.").find(c)!=std::u16string_view::npos;
}
// is_legal_8dot3_name
bool Legal8dot3(const std::u16string& n) {
    const size_t len=n.size();
    if(len>12)return false;
    if(len>0&&n[0]==u'.')return len==1||(len==2&&n[1]==u'.');
    int dot=-1;
    for(size_t i=0;i<len;++i) {
        if(n[i]>0x7f)return false;
        if(std::u16string_view(u"*?<>|\"+=,;[] \u00e5:/\\").find(n[i])!=std::u16string_view::npos)return false;
        if(n[i]==u'.') {if(dot!=-1)return false;dot=int(i);}
    }
    if(dot==-1)return len<=8;
    if(dot>8)return false;
    return int(len)-dot>1&&int(len)-dot<5;
}
// hash_short_file_name (case-insensitive hash), then upper-cased as append_entry does
std::u16string HashShortName(const std::u16string& name) {
    static const char hashChars[33]="ABCDEFGHIJKLMNOPQRSTUVWXYZ012345";
    auto lower=[](char16_t c) {if(c>=0x80)Stop("a non-ASCII name in a directory search");return c>=u'A'&&c<=u'Z'?char16_t(c+32):c;};
    const char16_t* p=name.data();const char16_t* end=p+name.size();
    uint16_t hash=0xbeef;
    for(;p<end-1;p++)hash=uint16_t((hash<<3)^(hash>>5)^lower(*p)^(lower(p[1])<<8));
    hash=uint16_t((hash<<3)^(hash>>5)^lower(*p));
    const char16_t* ext=nullptr;
    p=name.data();
    while(*p==u'.')++p;
    for(p=p+1;p<end-1;p++)if(*p==u'.')ext=p;
    std::u16string out;
    int i=4;
    for(p=name.data();i>0;p++) {
        if(p==end||p==ext)break;
        if(*p==u'.')continue;
        out+=InvalidDosChar(*p)?u'_':*p;
        i--;
    }
    while(i-->=0)out+=u'~';
    out+=char16_t(hashChars[(hash>>10)&0x1f]);out+=char16_t(hashChars[(hash>>5)&0x1f]);out+=char16_t(hashChars[hash&0x1f]);
    if(ext) {
        out+=u'.';
        for(i=3,ext++;i>0&&ext<end;i--,ext++)out+=InvalidDosChar(*ext)?u'_':*ext;
    }
    for(char16_t& c:out)c=Upper(c);
    return out;
}
std::u16string Utf16Name(const char* s) {
    std::u16string r;
    for(;*s;++s) {if(uint8_t(*s)>=0x80)Stop("a non-ASCII name in a directory search");r+=char16_t(*s);}
    return r;
}
// append_entry: the entry when its long name, or its generated short name, matches the mask (null: no mask)
void AppendEntry(FindSearch& f,const std::string& dir,const char* unixName,const std::u16string* mask) {
    const std::u16string longName=Utf16Name(unixName);
    const std::u16string shortName=Legal8dot3(longName)?std::u16string():HashShortName(longName);
    if(mask&&!MatchFilename(longName,*mask)&&(shortName.empty()||!MatchFilename(shortName,*mask)))return;
    f.entries.push_back({longName,shortName,dir+"/"+unixName});
}
// fixup_mask
std::u16string FixupMask(std::u16string m) {
    size_t len=m.size();
    if(!len)return m;
    const bool noExt=m[len-1]==u'.';
    while(len&&(m[len-1]==u'.'||m[len-1]==u' '))--len;
    for(size_t i=0;i<len;++i) {
        if(m[i]==u'.'&&i+1<m.size()&&(m[i+1]==u'*'||m[i+1]==u'?'))m[i]=u'"';
        else if(m[i]==u'?')m[i]=u'>';
    }
    m.resize(len);
    if(noExt&&len&&m[len-1]==u'*')m[len-1]=u'<';
    return m;
}
uint64_t Ticks(const timespec& t) {return uint64_t(t.tv_sec+11644473600ll)*10000000ull+uint64_t(t.tv_nsec)/100;}
// ntdll's get_file_info + fill_file_info for a path: WIN32_FILE_ATTRIBUTE_DATA's attributes, creation / access / write
// times and size at `data` (the first 36 bytes of WIN32_FIND_DATAW too); false when the path does not exist (errno).
// Creation is the modification time (no birth time in struct stat). Reparse points (directory symlinks, mount points,
// WINEREPARSE) and devices stop.
bool FileInfo(const std::string& path,uint64_t data) {
    struct stat st;
    if(lstat(path.c_str(),&st))return false;
    uint32_t attr=0;
    if(S_ISLNK(st.st_mode)) {
        if(stat(path.c_str(),&st))return false;
        if(S_ISDIR(st.st_mode))Stop("a symbolic link to a directory (a reparse point): "+path);
    } else if(S_ISDIR(st.st_mode)) {
        struct stat parent;
        if(!stat((path+"/..").c_str(),&parent)&&(st.st_dev!=parent.st_dev||st.st_ino==parent.st_ino))
            Stop("a mount point (a reparse point): "+path);
    }
    if(!S_ISREG(st.st_mode)&&!S_ISDIR(st.st_mode))Stop("a device or pipe: "+path);
    attr|=S_ISDIR(st.st_mode)?0x10:0x20;
    if(!(st.st_mode&(S_IWUSR|S_IWGRP|S_IWOTH)))attr|=0x1;
    if(getxattr(path.c_str(),"user.WINEREPARSE",nullptr,0)>=0)Stop("a reparse point: "+path);
    char dos[65];
    const ssize_t n=getxattr(path.c_str(),"user.DOSATTRIB",dos,sizeof dos-1);
    const size_t slash=path.find_last_of('/');
    const std::string leaf=path.substr(slash==std::string::npos?0:slash+1);
    if(n>=0) {
        if(n>2&&dos[0]=='0'&&dos[1]=='x') {dos[n]=0;char* end;const long v=strtol(dos,&end,16);if(!*end)attr|=uint32_t(v)&0x6;}
    } else if(leaf.size()>1&&leaf[0]=='.'&&leaf!="..")attr|=0x2;  // is_hidden_file
    const uint64_t write=Ticks(st.st_mtim),access=Ticks(st.st_atim);
    const uint64_t size=S_ISDIR(st.st_mode)?0:uint64_t(st.st_size);
    Wr<uint32_t>(data,attr);
    Wr<uint64_t>(data+4,write);
    Wr<uint64_t>(data+12,access);
    Wr<uint64_t>(data+20,write);
    Wr<uint32_t>(data+28,uint32_t(size>>32));Wr<uint32_t>(data+32,uint32_t(size));
    return true;
}
// FindNextFileW's copy of the next entry (get_dir_data_entry + fill_file_info: get_file_info's attributes, times,
// size); an entry that no longer exists is skipped. false when none is left.
bool NextEntry(FindSearch& f,uint64_t data) {
    for(;f.next<f.entries.size();) {
        const FindEntry& e=f.entries[f.next++];
        if(f.isRoot&&(e.longName==u"."||e.longName==u".."))continue;
        if(!FileInfo(e.unixPath,data))continue;
        Wr<uint32_t>(data+36,0);Wr<uint32_t>(data+40,0);
        if(e.longName.size()>259)Stop("a directory entry name longer than MAX_PATH");
        for(size_t i=0;i<=e.longName.size();++i)Wr<char16_t>(data+44+2*i,i<e.longName.size()?e.longName[i]:0);
        for(size_t i=0;i<=e.shortName.size();++i)Wr<char16_t>(data+564+2*i,i<e.shortName.size()?e.shortName[i]:0);
        return true;
    }
    return false;
}
}  // namespace

void RegisterWin32Files(std::map<std::string,Win32Handler>& h) {
    auto K=[&](const char* name,Win32Handler f) {h[std::string("kernel32.dll!")+name]=std::move(f);};
    K("CreateFileW",[](Win32Call& c){
        const std::u16string name=WideAt(c.arg(0));
        const uint32_t access=uint32_t(c.arg(1)),disposition=uint32_t(c.arg(4));
        if(c.arg(6))Stop("CreateFileW with a template file");
        if(name.rfind(u"\\\\?\\",0)==0||name.rfind(u"\\\\.\\",0)==0) {  // a device (win32_input.cpp)
            uint64_t handle;uint32_t error;
            if(!Win32OpenDevice(c,name,handle,error)) {c.win.setLastError(error);c.ret(~0ull);return;}
            c.win.setLastError(0);c.ret(handle);return;
        }
        const std::string path=c.win.hostPath(name);
        const bool write=(access&0x40000000)||(access&0x10000000)||disposition!=3;
        if(write&&c.win.isInstallPath(path))Stop("a write to the install: "+path);
        int flags=(access&0x40000000)?((access&0x80000000)?O_RDWR:O_WRONLY):O_RDONLY;
        switch(disposition) {
        case 1: flags|=O_CREAT|O_EXCL;break;   // CREATE_NEW
        case 2: flags|=O_CREAT|O_TRUNC;break;  // CREATE_ALWAYS
        case 3: break;                         // OPEN_EXISTING
        case 4: flags|=O_CREAT;break;          // OPEN_ALWAYS
        case 5: flags|=O_TRUNC;break;          // TRUNCATE_EXISTING
        default: c.win.setLastError(87);c.ret(~0ull);return;
        }
        struct stat before;const bool existed=stat(path.c_str(),&before)==0;
        const int fd=open(path.c_str(),flags|O_CLOEXEC,0644);
        if(fd<0) {c.win.setLastError(errno==EEXIST&&disposition==1?80:Win32Error(errno));c.ret(~0ull);return;}
        struct stat st;fstat(fd,&st);
        if(S_ISDIR(st.st_mode)&&!(uint32_t(c.arg(5))&0x02000000)) {close(fd);c.win.setLastError(5);c.ret(~0ull);return;}
        Win32Objects::Object o{Kind::File};o.fd=fd;o.path=path;
        // CREATE_ALWAYS / OPEN_ALWAYS on an existing file succeed with ERROR_ALREADY_EXISTS
        c.win.setLastError((disposition==2||disposition==4)&&existed?183:0);
        c.ret(c.win.objects().add(o));});
    K("ReadFile",[](Win32Call& c){
        auto o=c.win.objects().get(c.arg(0));
        if(!o||o->kind!=Kind::File) {c.win.setLastError(6);c.ret(0);return;}
        if(c.arg(4))Stop("overlapped ReadFile");
        uint64_t done=0;const uint64_t want=uint32_t(c.arg(2));
        while(done<want) {
            const ssize_t n=read(o->fd,reinterpret_cast<void*>(c.arg(1)+done),want-done);
            if(n<0) {if(errno==EINTR)continue;c.win.setLastError(Win32Error(errno));if(c.arg(3))Wr<uint32_t>(c.arg(3),uint32_t(done));c.ret(0);return;}
            if(n==0)break;
            done+=uint64_t(n);
        }
        if(c.arg(3))Wr<uint32_t>(c.arg(3),uint32_t(done));
        c.ret(1);});
    K("WriteFile",[](Win32Call& c){
        auto o=c.win.objects().get(c.arg(0));
        if(!o||o->kind!=Kind::File) {c.win.setLastError(6);c.ret(0);return;}
        if(c.arg(4))Stop("overlapped WriteFile");
        uint64_t done=0;const uint64_t want=uint32_t(c.arg(2));
        while(done<want) {
            const ssize_t n=write(o->fd,reinterpret_cast<const void*>(c.arg(1)+done),want-done);
            if(n<0) {if(errno==EINTR)continue;c.win.setLastError(Win32Error(errno));if(c.arg(3))Wr<uint32_t>(c.arg(3),uint32_t(done));c.ret(0);return;}
            done+=uint64_t(n);
        }
        if(c.arg(3))Wr<uint32_t>(c.arg(3),uint32_t(done));
        c.ret(1);});
    K("SetFilePointerEx",[](Win32Call& c){
        auto o=c.win.objects().get(c.arg(0));
        if(!o||o->kind!=Kind::File) {c.win.setLastError(6);c.ret(0);return;}
        // (handle, distance, new position*, method)
        const int whence=c.arg(3)==0?SEEK_SET:c.arg(3)==1?SEEK_CUR:SEEK_END;
        const off_t at=lseek(o->fd,off_t(int64_t(c.arg(1))),whence);
        if(at<0) {c.win.setLastError(131);c.ret(0);return;}
        if(c.arg(2))Wr<int64_t>(c.arg(2),int64_t(at));
        c.ret(1);});
    // SetFilePointer(handle, low, high*, method): kernelbase's, over SetFilePointerEx: the distance is low (sign
    // extended) or high:low; INVALID_SET_FILE_POINTER on failure; a new position whose low half is 0xffffffff sets
    // last error 0.
    K("SetFilePointer",[](Win32Call& c){
        auto o=c.win.objects().get(c.arg(0));
        if(!o||o->kind!=Kind::File) {c.win.setLastError(6);c.ret(0xffffffff);return;}
        const uint64_t high=c.arg(2);
        const int64_t distance=high?int64_t(uint64_t(Rd<uint32_t>(high))<<32|uint32_t(c.arg(1))):int64_t(int32_t(c.arg(1)));
        const int whence=c.arg(3)==0?SEEK_SET:c.arg(3)==1?SEEK_CUR:SEEK_END;
        const off_t at=lseek(o->fd,off_t(distance),whence);
        if(at<0) {c.win.setLastError(131);c.ret(0xffffffff);return;}
        if(high)Wr<uint32_t>(high,uint32_t(uint64_t(at)>>32));
        if(uint32_t(at)==0xffffffffu)c.win.setLastError(0);
        c.ret(uint32_t(at));});
    // The current directory: the module's directory (the shipped game is started from its install directory).
    K("GetCurrentDirectoryW",[](Win32Call& c){
        const std::u16string dir=c.win.moduleDirectory();
        const uint64_t size=uint32_t(c.arg(0)),out=c.arg(1);
        if(dir.size()+1>size) {c.ret(dir.size()+1);return;}
        for(size_t i=0;i<dir.size();++i)Wr<char16_t>(out+2*i,dir[i]);
        Wr<char16_t>(out+2*dir.size(),0);
        c.ret(dir.size());});
    // SHCreateDirectoryExW(hwnd, path, security) as Wine's shell32: the directory, then its missing parents when it
    // failed for another reason than existing; returns the error (0, 183 when it exists), which is also last error.
    h["shell32.dll!SHCreateDirectoryExW"]=[](Win32Call& c){
        const std::u16string windows=WideAt(c.arg(1));
        if(windows.size()<3||windows[1]!=u':'||windows[2]!=u'\\') {c.win.setLastError(161);c.ret(161);return;}
        const std::string path=c.win.hostPath(windows);
        struct stat existing;
        // the install stays as it is: a directory that exists there is answered (183) without a write
        if(c.win.isInstallPath(path)&&(stat(path.c_str(),&existing)||!S_ISDIR(existing.st_mode)))
            Stop("a directory created in the install: "+path);
        auto make=[](const std::string& p)->uint32_t {return ::mkdir(p.c_str(),0777)?Win32Error(errno):0;};
        uint32_t r=make(path);
        if(r==80)r=183;
        if(r&&r!=183) {
            for(size_t at=path.find('/',1);at!=std::string::npos;at=path.find('/',at+1))::mkdir(path.substr(0,at).c_str(),0777);
            r=make(path);
            if(r==80)r=183;
        }
        c.win.setLastError(r);c.ret(r);};
    K("GetFileSizeEx",[](Win32Call& c){
        auto o=c.win.objects().get(c.arg(0));
        if(!o||o->kind!=Kind::File) {c.win.setLastError(6);c.ret(0);return;}
        struct stat st;fstat(o->fd,&st);Wr<int64_t>(c.arg(1),int64_t(st.st_size));c.ret(1);});
    K("FlushFileBuffers",[](Win32Call& c){
        auto o=c.win.objects().get(c.arg(0));
        if(!o||o->kind!=Kind::File) {c.win.setLastError(6);c.ret(0);return;}
        fsync(o->fd);c.ret(1);});
    // FindFirstFileW(pattern, data) = kernelbase FindFirstFileExW(FindExInfoStandard, FindExSearchNameMatch): the
    // pattern's directory (missing: ERROR_PATH_NOT_FOUND) and its last component as the mask; with a wildcard the
    // fixed-up mask over the whole directory, without one the name itself (stat on this case-sensitive host, else a
    // case-insensitive scan); no entry: ERROR_FILE_NOT_FOUND. The handle is the search's heap block.
    K("FindFirstFileW",[](Win32Call& c){
        const std::u16string pattern=WideAt(c.arg(0));
        const size_t slash=pattern.find_last_of(u"\\/");
        if(slash==std::u16string::npos)Stop("FindFirstFileW of a pattern without a directory");
        const std::u16string mask=pattern.substr(slash+1);
        if(mask.empty()) {c.win.setLastError(2);c.ret(~0ull);return;}
        const std::string dir=c.win.hostPath(pattern.substr(0,slash));
        struct stat st;
        if(stat(dir.c_str(),&st)||!S_ISDIR(st.st_mode)) {c.win.setLastError(3);c.ret(~0ull);return;}
        FindSearch f;
        f.isRoot=slash==2&&pattern[1]==u':';
        const bool wildcard=mask.find_first_of(u"*?<>")!=std::u16string::npos;
        if(!wildcard) {
            std::string unixName;
            for(char16_t ch:mask) {if(ch>=0x80)Stop("a non-ASCII name in a directory search");unixName+=char(ch);}
            struct stat one;
            if(!stat((dir+"/"+unixName).c_str(),&one))AppendEntry(f,dir,unixName.c_str(),nullptr);
        }
        if(f.entries.empty()) {
            const std::u16string m=wildcard?FixupMask(mask):mask;
            DIR* d=opendir(dir.c_str());
            if(!d)Stop("opendir of an existing directory");
            AppendEntry(f,dir,".",&m);AppendEntry(f,dir,"..",&m);
            const size_t first=f.entries.size();
            while(const dirent* e=readdir(d))
                if(std::strcmp(e->d_name,".")&&std::strcmp(e->d_name,".."))AppendEntry(f,dir,e->d_name,&m);
            closedir(d);
            std::sort(f.entries.begin()+long(first),f.entries.end(),[](const FindEntry& a,const FindEntry& b) {
                std::u16string ua=a.longName,ub=b.longName;
                for(char16_t& ch:ua)ch=Upper(ch);
                for(char16_t& ch:ub)ch=Upper(ch);
                return ua!=ub?ua<ub:a.longName<b.longName;});
        }
        if(!NextEntry(f,c.arg(1))) {c.win.setLastError(2);c.ret(~0ull);return;}
        if(!wildcard)f.next=f.entries.size();  // "we can't find two files with the same name"
        const uint64_t handle=Win32HeapAlloc(0x50);
        std::lock_guard<std::mutex> l(findMutex);
        findSearches.emplace(handle,std::move(f));
        c.ret(handle);});
    K("FindNextFileW",[](Win32Call& c){
        std::lock_guard<std::mutex> l(findMutex);
        auto it=findSearches.find(c.arg(0));
        if(it==findSearches.end()) {c.win.setLastError(6);c.ret(0);return;}
        if(!NextEntry(it->second,c.arg(1))) {c.win.setLastError(18);c.ret(0);return;}
        c.ret(1);});
    K("FindClose",[](Win32Call& c){
        std::unique_lock<std::mutex> l(findMutex);
        auto it=findSearches.find(c.arg(0));
        if(it==findSearches.end()) {c.win.setLastError(6);c.ret(0);return;}
        findSearches.erase(it);
        l.unlock();
        Win32HeapFree(c.arg(0));
        c.ret(1);});
    // GetFileAttributesW / GetFileAttributesExW(name, GetFileExInfoStandard, data) as kernelbase over
    // NtQueryAttributesFile / NtQueryFullAttributesFile (ntdll's get_file_info attributes: ARCHIVE for a file).
    K("GetFileAttributesW",[](Win32Call& c){
        uint8_t info[36];
        if(!FileInfo(c.win.hostPath(WideAt(c.arg(0))),uint64_t(uintptr_t(info)))) {c.win.setLastError(Win32Error(errno));c.ret(0xffffffff);return;}
        uint32_t attr;std::memcpy(&attr,info,4);c.ret(attr);});
    K("GetFileAttributesExW",[](Win32Call& c){
        if(c.arg(1)!=0) {c.win.setLastError(87);c.ret(0);return;}
        if(!FileInfo(c.win.hostPath(WideAt(c.arg(0))),c.arg(2))) {c.win.setLastError(Win32Error(errno));c.ret(0);return;}
        c.ret(1);});
    K("CreateDirectoryW",[](Win32Call& c){
        const std::string path=c.win.hostPath(WideAt(c.arg(0)));
        if(c.win.isInstallPath(path))Stop("a directory created in the install: "+path);
        if(mkdir(path.c_str(),0755)) {c.win.setLastError(Win32Error(errno));c.ret(0);return;}
        c.ret(1);});
    K("DeleteFileW",[](Win32Call& c){
        const std::string path=c.win.hostPath(WideAt(c.arg(0)));
        if(c.win.isInstallPath(path))Stop("a file deleted in the install: "+path);
        if(unlink(path.c_str())) {c.win.setLastError(Win32Error(errno));c.ret(0);return;}
        c.ret(1);});
}
}  // namespace tse
