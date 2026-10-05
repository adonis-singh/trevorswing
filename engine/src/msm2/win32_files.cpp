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
        const int whence=c.arg(2)==0?SEEK_SET:c.arg(2)==1?SEEK_CUR:SEEK_END;
        const off_t at=lseek(o->fd,off_t(int64_t(c.arg(1))),whence);
        if(at<0) {c.win.setLastError(131);c.ret(0);return;}
        if(c.arg(3))Wr<int64_t>(c.arg(3),int64_t(at));
        c.ret(1);});
    K("GetFileSizeEx",[](Win32Call& c){
        auto o=c.win.objects().get(c.arg(0));
        if(!o||o->kind!=Kind::File) {c.win.setLastError(6);c.ret(0);return;}
        struct stat st;fstat(o->fd,&st);Wr<int64_t>(c.arg(1),int64_t(st.st_size));c.ret(1);});
    K("FlushFileBuffers",[](Win32Call& c){
        auto o=c.win.objects().get(c.arg(0));
        if(!o||o->kind!=Kind::File) {c.win.setLastError(6);c.ret(0);return;}
        fsync(o->fd);c.ret(1);});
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
