// File system imports of the MSM2 program platform: Windows paths through Msm2Win32::hostPath, POSIX files behind
// handles. The install directory is read-only to the program.
#include "win32.h"
#include <cerrno>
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
    // FindFirstFileW(pattern, data): kernelbase FindFirstFileExW opens the pattern's directory first; a missing one
    // fails with ERROR_PATH_NOT_FOUND. Listing a directory (ntdll's NtQueryDirectoryFile order) stops.
    K("FindFirstFileW",[](Win32Call& c){
        const std::u16string pattern=WideAt(c.arg(0));
        const size_t slash=pattern.find_last_of(u"\\/");
        if(slash==std::u16string::npos)Stop("FindFirstFileW of a pattern without a directory");
        struct stat st;
        if(stat(c.win.hostPath(pattern.substr(0,slash)).c_str(),&st)||!S_ISDIR(st.st_mode)) {
            c.win.setLastError(3);c.ret(~0ull);return;}
        Stop("FindFirstFileW listing a directory");});
    K("GetFileAttributesW",[](Win32Call& c){
        struct stat st;
        if(stat(c.win.hostPath(WideAt(c.arg(0))).c_str(),&st)) {c.win.setLastError(Win32Error(errno));c.ret(0xffffffff);return;}
        c.ret(S_ISDIR(st.st_mode)?0x10:0x80);});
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
