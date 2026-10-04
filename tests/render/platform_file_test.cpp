#include "tse/platform_file.h"
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>
#if defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
namespace {
uint64_t checks=0;
void require(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
struct Fixture {
    std::filesystem::path path;
    int fd=-1;
    explicit Fixture(const char* directory){
        std::filesystem::create_directories(directory);
        path=std::filesystem::path(directory)/("shared-"+std::to_string(getpid())+".bin");
        fd=open(path.c_str(),O_CREAT|O_EXCL|O_RDWR,0600);
        if(fd<0)throw std::system_error(errno,std::generic_category(),"actual fixture file open");
    }
    ~Fixture(){if(fd>=0)close(fd);std::error_code error;std::filesystem::remove(path,error);}
};
uint64_t length(int fd){struct stat s{};require(fstat(fd,&s)==0,"independent file stat failed");return uint64_t(s.st_size);}
void readAt(int fd,uint64_t offset,std::vector<uint8_t>& output){
    require(pread(fd,output.data(),output.size(),off_t(offset))==ssize_t(output.size()),"independent file read failed");
}
bool mapped(void* p,uint64_t page){
#if defined(__APPLE__)
    char resident=0;
#else
    unsigned char resident=0;
#endif
    const auto base=reinterpret_cast<uintptr_t>(p)&~uintptr_t(page-1);
    const auto result=mincore(reinterpret_cast<void*>(base),size_t(page),&resident);
    if(result==0)return true;
    require(errno==ENOMEM,"independent mapping query failed unexpectedly");return false;
}
}
#endif
int main(int argc,char** argv){
#if defined(__unix__) || defined(__APPLE__)
    try{
        require(argc==2,"platform_file_test requires a project scratch directory");
        Fixture file(argv[1]);tse::PlatformFile backing;
        const auto page=backing.pageSize();
        require(page==uint64_t(sysconf(_SC_PAGESIZE)),"actual page query differs");
        std::vector<uint8_t> original(page*3);
        for(size_t i=0;i<original.size();++i)original[i]=uint8_t(i*37+17);
        require(pwrite(file.fd,original.data(),original.size(),0)==ssize_t(original.size()),"independent original file write failed");
        require(lseek(file.fd,137,SEEK_SET)==137,"independent file position failed");
        const auto zero=backing.writeZero(file.fd,page*4);
        require(zero.count==1&&!zero.error&&length(file.fd)==page*4+1,"pwrite1 extension/count differs");
        require(lseek(file.fd,0,SEEK_CUR)==137,"positioned write changed borrowed fd position");
        std::vector<uint8_t> read(original.size());readAt(file.fd,0,read);
        require(read==original,"positioned zero changed prior file bytes");
        std::vector<uint8_t> hole(page+1);readAt(file.fd,page*3,hole);
        for(const auto byte:hole)require(byte==0,"file extension not zero");
        require(!backing.truncate(file.fd,page*4)&&length(file.fd)==page*4,"actual truncation failed");
        require(lseek(file.fd,0,SEEK_CUR)==137,"truncation changed borrowed fd position");
        auto first=backing.mapShared(file.fd,page,page*2),second=backing.mapShared(file.fd,page,page*2);
        require(first.address&&second.address&&first.address!=second.address&&!first.error&&!second.error&&
                first.bytes==page*2&&second.bytes==page*2,"actual independent shared views failed");
        auto* a=static_cast<uint8_t*>(first.address);auto* b=static_cast<uint8_t*>(second.address);
        for(size_t i=0;i<page*2;++i)require(a[i]==original[page+i]&&b[i]==original[page+i],"mapping offset/initial bytes differ");
        for(size_t i=0;i<page*2;++i)a[i]=uint8_t(i*11+91);
        std::vector<uint8_t> shared(page*2);readAt(file.fd,page,shared);
        for(size_t i=0;i<shared.size();++i)require(b[i]==uint8_t(i*11+91)&&shared[i]==b[i],"shared view/file visibility differs");
        const std::array<uint8_t,7> direct{9,8,7,6,5,4,3};
        require(pwrite(file.fd,direct.data(),direct.size(),off_t(page+31))==ssize_t(direct.size()),"independent direct shared-file write failed");
        require(std::memcmp(a+31,direct.data(),direct.size())==0&&std::memcmp(b+31,direct.data(),direct.size())==0,"file write did not reach both views");
        const auto child=fork();require(child>=0,"independent shared-view fork failed");
        if(!child){for(unsigned i=0;i<64;++i)b[page+17+i]=uint8_t(i*3+7);_exit(0);}
        int status=0;require(waitpid(child,&status,0)==child&&WIFEXITED(status)&&WEXITSTATUS(status)==0,"shared-view child failed");
        readAt(file.fd,page,shared);
        for(unsigned i=0;i<64;++i)require(a[page+17+i]==uint8_t(i*3+7)&&shared[page+17+i]==a[page+17+i],"cross-process shared visibility differs");
        const auto expected=shared;
        require(backing.writeZero(file.fd,page*6).count==1&&!backing.truncate(file.fd,page*6),"live file growth failed");
        auto tail=backing.mapShared(file.fd,page*4,page*2);
        require(tail.address&&!tail.error&&length(file.fd)==page*6,"grown tail map failed");
        for(size_t i=0;i<page*2;++i){
            require(a[i]==expected[i]&&b[i]==expected[i],"growth changed previous views");
            require(static_cast<uint8_t*>(tail.address)[i]==0,"fresh mapped tail is not zero");
        }
        require(lseek(file.fd,0,SEEK_CUR)==137,"mapping/growth changed fd position");
        const auto partial=backing.mapShared(file.fd,page*5,17);
        require(partial.address&&partial.bytes==17&&!partial.error,"non-page-length map failed");
        static_cast<uint8_t*>(partial.address)[16]=0xa3;
        require(static_cast<uint8_t*>(tail.address)[page+16]==0xa3,"partial shared view is private");
        require(!backing.unmap(partial.address)&&!mapped(partial.address,page),"partial map teardown failed");
        tse::PlatformFile foreign;
        require(bool(foreign.unmap(first.address))&&bool(backing.unmap(a+1))&&bool(backing.unmap(nullptr)),"foreign/interior/null view released");
        require(a[0]==expected[0]&&b[0]==expected[0],"invalid teardown changed live views");
        require(!backing.unmap(first.address)&&!mapped(first.address,page)&&bool(backing.unmap(first.address)),"original view release/lifetime differs");
        require(b[0]==expected[0],"unmapping one view invalidated another");
        void* ended;
        {tse::PlatformFile scoped;auto view=scoped.mapShared(file.fd,0,page);require(view.address&&!view.error,"scoped map failed");ended=view.address;}
        require(!mapped(ended,page)&&length(file.fd)==page*6,"owned map outlived owner or borrowed fd closed");
        require(backing.writeZero(-1,0).count==-1&&backing.writeZero(-1,0).error==std::errc::bad_file_descriptor,"invalid fd write lost real error");
        require(backing.truncate(-1,page)==std::errc::bad_file_descriptor,"invalid fd truncate lost real error");
        require(backing.mapShared(-1,0,page).error==std::errc::bad_file_descriptor,"invalid fd map lost real error");
        require(backing.mapShared(file.fd,1,page).error==std::errc::invalid_argument&&backing.mapShared(file.fd,0,0).error==std::errc::invalid_argument,"native mmap argument errors differ");
        require(backing.writeZero(file.fd,UINT64_MAX).error==std::errc::invalid_argument&&backing.truncate(file.fd,UINT64_MAX)==std::errc::invalid_argument,"negative raw offset/size lost real error");
        const int readonly=open(file.path.c_str(),O_RDONLY);require(readonly>=0,"independent readonly fd failed");
        const auto denied=backing.mapShared(readonly,0,page);
        const auto writeDenied=backing.writeZero(readonly,0);
        const auto truncateDenied=backing.truncate(readonly,page);
        close(readonly);
        require(denied.error&&writeDenied.count==-1&&writeDenied.error&&truncateDenied,"readonly fd silently gained writable backing");
        const auto closed=dup(file.fd);require(closed>=0&&close(closed)==0,"independent closed fd failed");
        require(backing.mapShared(closed,0,page).error==std::errc::bad_file_descriptor,"closed fd map lost real error");
        require(!backing.unmap(second.address)&&!backing.unmap(tail.address),"remaining owned views failed teardown");
        require(!backing.truncate(file.fd,page)&&length(file.fd)==page,"file shrink after teardown failed");
        require(lseek(file.fd,0,SEEK_CUR)==137,"failure/teardown changed actual fd position");
#if defined(__linux__)
        const auto oldChecks=checks;
        // Installed36650 actual name/flags; independently inspect real fd/link.
        const auto anonymous=backing.createAnonymous("wine-mapping",0x10);
        require(anonymous.fd>=0&&!anonymous.error&&length(anonymous.fd)==0,"actual executable anonymous fd creation failed");
        std::array<char,256> link{};
        const auto linkLength=readlink(("/proc/self/fd/"+std::to_string(anonymous.fd)).c_str(),link.data(),link.size());
        require(linkLength>0&&std::string(link.data(),size_t(linkLength))=="/memfd:wine-mapping (deleted)","caller name not retained by actual anonymous fd");
        require(fcntl(anonymous.fd,F_GETFD)==0,"anonymous fd caller flags silently changed");
        require(backing.writeZero(anonymous.fd,page*2).count==1&&!backing.truncate(anonymous.fd,page*2),"anonymous fd backing initialization failed");
        const auto anonymousA=backing.mapShared(anonymous.fd,page,page),anonymousB=backing.mapShared(anonymous.fd,page,page);
        require(anonymousA.address&&anonymousB.address&&!anonymousA.error&&!anonymousB.error,"actual anonymous shared views failed");
        for(size_t i=0;i<page;++i)static_cast<uint8_t*>(anonymousA.address)[i]=uint8_t(i*29+23);
        require(!backing.closeDescriptor(anonymous.fd),"actual anonymous fd close failed");
        struct stat closedStat{};require(fstat(anonymous.fd,&closedStat)==-1&&errno==EBADF,"anonymous descriptor remained open");
        for(size_t i=0;i<page;++i)require(static_cast<uint8_t*>(anonymousB.address)[i]==uint8_t(i*29+23),"closing fd discarded retained shared mapping");
        require(!backing.unmap(anonymousA.address)&&!backing.unmap(anonymousB.address),"closed-fd map release failed");
        const auto invalidFlags=backing.createAnonymous("actual-error",UINT32_MAX);
        const auto nativeInvalid=memfd_create("actual-error",UINT32_MAX);const auto nativeError=errno;
        require(nativeInvalid==-1&&invalidFlags.fd==-1&&invalidFlags.error.value()==nativeError&&invalidFlags.error.category()==std::generic_category(),"anonymous flags/error not passed to actual OS");
        const auto invalidName=backing.createAnonymous(nullptr,0x10);
        require(invalidName.fd==-1&&invalidName.error==std::errc::bad_address,"anonymous invalid pointer replaced by a default name");
        require(backing.closeDescriptor(-1)==std::errc::bad_file_descriptor,"actual close error lost");
        std::printf("anonymous file:installed wine-mapping/flags10, actual name/flags/errors/two-map lifetime after close/%llu new checks0 (old%llu retained)\n",(unsigned long long)(checks-oldChecks),(unsigned long long)oldChecks);
#endif
        std::printf("platform file:actual page%llu/%llu checks0; pwrite1/position/truncate/two-map/cross-process/growth/owned teardown/errors PASS\n",(unsigned long long)page,(unsigned long long)checks);
        return 0;
    }catch(const std::exception& error){std::fprintf(stderr,"platform file: %s\n",error.what());return 1;}
#else
    std::fprintf(stderr,"platform file: POSIX shared-file runtime proof unavailable on this host\n");return 77;
#endif
}
