// Native34940/34a60 device/ioctl and2a4b0 poll leaves, independently queried through Linux UAPI.
#include "tse/platform_file.h"
#include <atomic>
#include <barrier>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <fcntl.h>
#include <linux/ntsync.h>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
uint64_t checks=0;
void require(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
void released(int fd){struct stat s{};require(fstat(fd,&s)==-1&&errno==EBADF,"actual owned descriptor remained open");}
}
int main()try{
    tse::PlatformFile backend;
    unsigned pairs=0;
    for(int savedError:{0,EPERM,ECHILD,EOVERFLOW}){
        errno=savedError;const auto local=backend.createLocalStreamPair();const auto after=backend.errorNumber();
        require(!local.error&&local.descriptors[0]>=0&&local.descriptors[1]>=0&&local.descriptors[0]!=local.descriptors[1]&&after==savedError,
                "actual UNIX stream endpoints/result/errno failed");
        for(unsigned end=0;end<2;++end){
            const auto fd=local.descriptors[end];int domain=0,type=0; socklen_t bytes=sizeof(int);
            require(getsockopt(fd,SOL_SOCKET,SO_DOMAIN,&domain,&bytes)==0&&domain==AF_UNIX&&bytes==sizeof(int),"actual endpoint is not UNIX local IPC");
            bytes=sizeof(int);require(getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&bytes)==0&&type==SOCK_STREAM&&bytes==sizeof(int),"actual endpoint stream type differs");
            require(fcntl(fd,F_GETFD)==0&&(fcntl(fd,F_GETFL)&O_ACCMODE)==O_RDWR,"stream endpoint flags/access changed");
            sockaddr_un peer{};socklen_t size=sizeof(peer);
            require(getpeername(fd,reinterpret_cast<sockaddr*>(&peer),&size)==0&&peer.sun_family==AF_UNIX,"actual stream endpoint is not connected");
            std::array<uint8_t,256> sent{},received{};for(unsigned i=0;i<sent.size();++i)sent[i]=uint8_t(i+end*71);
            require(write(fd,sent.data(),sent.size())==ssize_t(sent.size()),"actual connected stream write failed");
            size_t got=0;while(got<received.size()){
                const auto count=read(local.descriptors[1-end],received.data()+got,received.size()-got);
                require(count>0,"actual connected stream read failed");got+=size_t(count);
            }
            require(sent==received,"actual connected stream payload differs");
        }
        for(int fd:local.descriptors){require(!backend.closeDescriptor(fd),"actual local stream close failed");released(fd);}
        ++pairs;
    }
    // Exhaust only the forked child's descriptor allowance; never alter the
    // parent's limits or other agents. The kernel supplies the failure/errno.
    const auto child=fork();require(child>=0,"stream failure child creation failed");
    if(!child){
        rlimit limit{0,0};if(setrlimit(RLIMIT_NOFILE,&limit))_exit(3);
        errno=0;const auto denied=backend.createLocalStreamPair();const auto saved=backend.errorNumber();
        std::array<int,2> raw{};errno=0;const auto native=socketpair(AF_UNIX,SOCK_STREAM,0,raw.data());const auto actual=errno;
        _exit(native==-1&&actual==EMFILE&&denied.descriptors==std::array<int32_t,2>{-1,-1}&&denied.error.value()==actual&&saved==actual?0:4);
    }
    int childStatus=0;require(waitpid(child,&childStatus,0)==child&&WIFEXITED(childStatus)&&WEXITSTATUS(childStatus)==0,"actual stream resource failure/errno differs");
    std::ifstream status("/proc/self/status");require(bool(status),"independent actual process identity unavailable");
    uint64_t processUid=UINT64_MAX;
    for(std::string line;std::getline(status,line);)if(line.starts_with("Uid:")){
        std::istringstream fields(line.substr(4));require(bool(fields>>processUid),"actual process UID schema differs");break;
    }
    require(processUid<=UINT32_MAX&&processUid==uint64_t(getuid()),"independent real process UID differs from syscall");
    const auto identityChecks=checks;
    for(int savedError:{0,EPERM,ECHILD,EOVERFLOW}){
        errno=savedError;const auto uid=backend.userId();const auto after=backend.errorNumber();
        require(uint64_t(uid)==processUid&&after==savedError,"actual user ID/errno replaced by selected identity");
    }
    const auto device=backend.openDevice("/dev/ntsync",0x80000);
    if(device.fd<0)throw std::system_error(device.error,"required actual /dev/ntsync open failed");
    require(!device.error,"successful device FD also reports error");
    struct stat actual{},independent{};
    require(fstat(device.fd,&actual)==0&&stat("/dev/ntsync",&independent)==0&&S_ISCHR(actual.st_mode)&&
            actual.st_dev==independent.st_dev&&actual.st_ino==independent.st_ino&&actual.st_rdev==independent.st_rdev,
            "actual device identity differs");
    require(fcntl(device.fd,F_GETFD)==FD_CLOEXEC&&(fcntl(device.fd,F_GETFL)&O_ACCMODE)==O_RDONLY,
            "native device open flags changed");
    require(NTSYNC_IOC_CREATE_EVENT==0x40084e87u&&sizeof(ntsync_event_args)==8,"installed native ioctl schema differs");
    unsigned events=0;
    for(uint32_t manual:{0u,1u})for(uint32_t signaled:{0u,1u}){
        const std::array<uint32_t,2> packet{manual,signaled};
        const auto event=backend.ioctlEvent(device.fd,0x40084e87,packet);
        require(event.fd>=0&&!event.error&&packet==std::array<uint32_t,2>{manual,signaled},"actual event packet/FD failed");
        ntsync_event_args read{};
        require(ioctl(event.fd,NTSYNC_IOC_EVENT_READ,&read)==0&&read.manual==manual&&read.signaled==signaled,
                "independent actual event initial state differs");
        uint32_t old=UINT32_MAX;
        require(ioctl(event.fd,NTSYNC_IOC_EVENT_SET,&old)==0&&old==signaled,"independent event set failed");
        require(ioctl(event.fd,NTSYNC_IOC_EVENT_READ,&read)==0&&read.manual==manual&&read.signaled==1,
                "actual event retained state differs");
        require(ioctl(event.fd,NTSYNC_IOC_EVENT_RESET,&old)==0&&old==1,"independent event reset failed");
        require(ioctl(event.fd,NTSYNC_IOC_EVENT_READ,&read)==0&&read.manual==manual&&read.signaled==0,
                "actual event reset state differs");
        require(!backend.closeDescriptor(event.fd),"actual event close failed");released(event.fd);++events;
    }
    const std::array<uint32_t,2> packet{1,0};
    errno=0;const auto bad=backend.ioctlEvent(-1,0x40084e87,packet);const int badError=backend.errorNumber();
    auto nativePacket=packet;errno=0;const auto nativeBad=ioctl(-1,0x40084e87,nativePacket.data());const int nativeError=errno;
    require(bad.fd==nativeBad&&bad.error.value()==nativeError&&badError==nativeError&&nativeError==EBADF,
            "actual ioctl bad-FD return/errno differs");
    errno=0;const auto badRequest=backend.ioctlEvent(device.fd,0,packet);const int badRequestError=backend.errorNumber();
    errno=0;const auto nativeRequest=ioctl(device.fd,0,nativePacket.data());const int nativeRequestError=errno;
    require(badRequest.fd==nativeRequest&&badRequest.error.value()==nativeRequestError&&badRequestError==nativeRequestError,
            "actual unknown ioctl request/errno replaced");
    const auto absent=backend.openDevice("/dev/ntsync/required-not-directory",0x80000);
    require(absent.fd==-1&&absent.error.value()==ENOTDIR&&backend.errorNumber()==ENOTDIR,"actual device path/error replaced");
    errno=0;const auto invalidPath=backend.openDevice(nullptr,0x80000);
    require(invalidPath.fd==-1&&invalidPath.error.value()==EFAULT&&backend.errorNumber()==EFAULT,"invalid device pointer gained a default path");
    const auto poll=backend.createPoll(128);
    require(poll.fd>=0&&!poll.error&&fcntl(poll.fd,F_GETFD)==0,"actual native epoll_create flags/FD failed");
    int pipeFds[2];require(pipe(pipeFds)==0,"independent actual pipe failed");
    epoll_event watch{};watch.events=EPOLLIN;watch.data.u64=0x1234567887654321ull;
    const std::array<uint32_t,3> addPacket{EPOLLIN,0x87654321,0x12345678};
    require(sizeof(epoll_event)==12&&backend.controlPoll(poll.fd,EPOLL_CTL_ADD,pipeFds[0],addPacket).value==0&&
            addPacket==std::array<uint32_t,3>{EPOLLIN,0x87654321,0x12345678},"actual created poll registry/12B packet failed");
    const uint8_t token=0x47;require(write(pipeFds[1],&token,1)==1,"independent readiness write failed");
    epoll_event ready{};require(epoll_wait(poll.fd,&ready,1,0)==1&&(ready.events&EPOLLIN)&&ready.data.u64==watch.data.u64,
                               "actual native poll registry/packet identity differs");
    uint8_t readToken=0;require(read(pipeFds[0],&readToken,1)==1&&readToken==token,"actual ready FD payload differs");
    const std::array<uint32_t,3> modifyPacket{EPOLLIN,37,0};
    require(backend.controlPoll(poll.fd,EPOLL_CTL_MOD,pipeFds[0],modifyPacket).value==0&&
            write(pipeFds[1],&token,1)==1&&epoll_wait(poll.fd,&ready,1,0)==1&&ready.data.u64==37,
            "native modify packet/index/zero failed");
    require(read(pipeFds[0],&readToken,1)==1,"actual modified readiness payload missing");
    errno=0;const auto duplicate=backend.controlPoll(poll.fd,EPOLL_CTL_ADD,pipeFds[0],addPacket);
    errno=0;const auto nativeDuplicate=epoll_ctl(poll.fd,EPOLL_CTL_ADD,pipeFds[0],&watch);const int duplicateError=errno;
    require(duplicate.value==nativeDuplicate&&duplicate.errorNumber==duplicateError&&duplicateError==EEXIST,
            "native duplicate poll registration result/errno replaced");
    const std::array<uint32_t,3> deletePacket{UINT32_MAX,37,0};
    require(backend.controlPoll(poll.fd,EPOLL_CTL_DEL,pipeFds[0],deletePacket).value==0&&epoll_wait(poll.fd,&ready,1,0)==0,
            "actual poll removal/state differs");
    for(const auto& args:std::array<std::array<int32_t,3>,3>{{{-1,EPOLL_CTL_ADD,pipeFds[0]},
                                                          {poll.fd,0,pipeFds[0]},{poll.fd,EPOLL_CTL_ADD,-1}}}){
        errno=0;const auto denied=backend.controlPoll(args[0],args[1],args[2],addPacket);const int saved=backend.errorNumber();
        errno=0;const auto native=epoll_ctl(args[0],args[1],args[2],&watch);const int nativeError=errno;
        require(denied.value==native&&denied.errorNumber==nativeError&&saved==nativeError&&native==-1,
                "actual poll control invalid FD/operation result or errno replaced");
    }
    require(close(pipeFds[0])==0&&close(pipeFds[1])==0&&!backend.closeDescriptor(poll.fd),"actual poll/pipe lifetime failed");released(poll.fd);
    for(int32_t size:{0,-1}){
        errno=0;const auto invalid=backend.createPoll(size);const int saved=backend.errorNumber();
        errno=0;const auto raw=epoll_create(size);const int native=errno;
        require(raw==-1&&invalid.fd==raw&&invalid.error.value()==native&&saved==native&&native==EINVAL,
                "actual poll size/error replaced");
    }
    errno=E2BIG;const auto probe=backend.probeFutexWait();const auto saved=backend.errorNumber();
    errno=E2BIG;const auto raw=syscall(SYS_futex_waitv,0L,0L,0L,0L,0L);const int native=errno;
    require(probe.value==raw&&probe.errorNumber==native&&saved==native,"actual five-zero futex probe return/errno differs");
    std::barrier rendezvous(3);
    std::array<std::atomic<int32_t>,2> seen{};
    std::thread first([&]{errno=EPERM;rendezvous.arrive_and_wait();seen[0]=backend.errorNumber();rendezvous.arrive_and_wait();});
    std::thread second([&]{errno=EOVERFLOW;rendezvous.arrive_and_wait();seen[1]=backend.errorNumber();rendezvous.arrive_and_wait();});
    errno=ECHILD;rendezvous.arrive_and_wait();const int mainError=backend.errorNumber();rendezvous.arrive_and_wait();
    first.join();second.join();
    require(mainError==ECHILD&&seen[0]==EPERM&&seen[1]==EOVERFLOW,"errno is cached globally instead of actual requesting-thread state");
    require(!backend.closeDescriptor(device.fd),"actual sync device close failed");released(device.fd);
    std::printf("platform kernel: %u actual connected UNIX stream pairs/bidirectional bytes/owned close+EMFILE, actual UNIX uid%llu (%llu identity checks), /dev/ntsync+CLOEXEC, %u event FDs/manual/signaled, epoll128+readiness/removal, futex five-zero result%lld errno%d, thread-local errno; %llu checks, 0 mismatches\n",
                pairs,
                static_cast<unsigned long long>(processUid),static_cast<unsigned long long>(identityChecks+4),
                events,static_cast<long long>(probe.value),probe.errorNumber,static_cast<unsigned long long>(checks));
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"platform kernel: %s\n",e.what());return 1;}
