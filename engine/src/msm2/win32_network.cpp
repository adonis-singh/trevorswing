// Winsock name functions of the MSM2 program platform, as Wine's ws2_32 (ValveSoftware/wine proton_10.0:
// dlls/ws2_32 protocol.c, unixlib.c): gethostname and getaddrinfo answered by the host's resolver, the results packed
// in Wine's Windows layout. Engine init (0x2bbbbe0) resolves the computer's own name for IPv4.
#include "win32.h"
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
std::string Narrow(uint64_t p) {std::string s;if(!p)return s;for(char ch;(ch=Rd<char>(p))!=0;++p)s+=ch;return s;}

constexpr int WSAEFAULT=10014,WSAHOST_NOT_FOUND=11001,WSAESOCKTNOSUPPORT=10044,WS_EAI_NODATA=11004,WS_EAI_AGAIN=11002,
    WS_EAI_BADFLAGS=10022,WS_EAI_FAIL=11003,WS_EAI_FAMILY=10047,WS_EAI_MEMORY=8,WS_EAI_SERVICE=10109,WS_EAI_SOCKTYPE=10044,
    WS_EAI_NONAME=11001;
// {Windows, Unix}
const int kFlags[][2]={{1,AI_PASSIVE},{2,AI_CANONNAME},{4,AI_NUMERICHOST},{8,AI_NUMERICSERV},{0x800,AI_V4MAPPED},
                       {0x100,AI_ALL},{0x400,AI_ADDRCONFIG}};
const int kFamilies[][2]={{0,AF_UNSPEC},{2,AF_INET},{23,AF_INET6}};
const int kSockTypes[][2]={{1,SOCK_STREAM},{2,SOCK_DGRAM},{3,SOCK_RAW}};
const int kProtocols[][2]={{0,IPPROTO_IP},{6,IPPROTO_TCP},{17,IPPROTO_UDP},{41,IPPROTO_IPV6},{1,IPPROTO_ICMP},
                           {2,IPPROTO_IGMP},{255,IPPROTO_RAW},{4,IPPROTO_IPIP}};
template<size_t N> int To(const int (&map)[N][2],int v,const char* what) {
    for(auto& m:map)if(m[0]==v)return m[1];
    Stop(std::string("getaddrinfo: unhandled ")+what+" "+std::to_string(v));
}
template<size_t N> int From(const int (&map)[N][2],int v,const char* what) {
    for(auto& m:map)if(m[1]==v)return m[0];
    Stop(std::string("getaddrinfo: unhandled unix ")+what+" "+std::to_string(v));
}
int FlagsTo(int f) {int u=0;for(auto& m:kFlags)if(f&m[0]) {u|=m[1];f&=~m[0];}if(f)Stop("getaddrinfo flags "+std::to_string(f));return u;}
int FlagsFrom(int u) {int f=0;for(auto& m:kFlags)if(u&m[1]) {f|=m[0];u&=~m[1];}return f;}
int ErrFromUnix(int e) {
    switch(e) {
    case 0: return 0;
    case EAI_AGAIN: return WS_EAI_AGAIN;
    case EAI_BADFLAGS: return WS_EAI_BADFLAGS;
    case EAI_FAIL: return WS_EAI_FAIL;
    case EAI_FAMILY: return WS_EAI_FAMILY;
    case EAI_MEMORY: return WS_EAI_MEMORY;
    case EAI_NODATA: return WS_EAI_NODATA;
    case EAI_NONAME: return WS_EAI_NODATA;
    case EAI_SERVICE: return WS_EAI_SERVICE;
    case EAI_SOCKTYPE: return WS_EAI_SOCKTYPE;
    case EAI_SYSTEM: if(!errno)return WS_EAI_NONAME;Stop("getaddrinfo: EAI_SYSTEM errno "+std::to_string(errno));
    default: Stop("getaddrinfo: unix error "+std::to_string(e));
    }
}
// sockaddr_from_unix: the Windows sockaddr's size, written at out when out is set
uint32_t SockaddrFromUnix(const sockaddr* a,uint64_t out) {
    if(a->sa_family==AF_INET) {
        if(out) {
            const auto* in=reinterpret_cast<const sockaddr_in*>(a);
            std::memset(reinterpret_cast<void*>(out),0,16);
            Wr<uint16_t>(out,2);Wr<uint16_t>(out+2,in->sin_port);Wr<uint32_t>(out+4,in->sin_addr.s_addr);
        }
        return 16;
    }
    if(a->sa_family==AF_INET6) {
        if(out) {
            const auto* in6=reinterpret_cast<const sockaddr_in6*>(a);
            std::memset(reinterpret_cast<void*>(out),0,28);
            Wr<uint16_t>(out,23);Wr<uint16_t>(out+2,in6->sin6_port);Wr<uint32_t>(out+4,in6->sin6_flowinfo);
            std::memcpy(reinterpret_cast<void*>(out+8),&in6->sin6_addr,16);Wr<uint32_t>(out+24,in6->sin6_scope_id);
        }
        return 28;
    }
    Stop("getaddrinfo: an address of unix family "+std::to_string(a->sa_family));
}
// Windows addrinfo (x64): flags, family, socktype, protocol (int), addrlen (size_t), canonname, addr, next
struct Ai {int flags,family,socktype,protocol;uint64_t addrlen,canonname,addr,next;};
static_assert(sizeof(Ai)==48);
bool InList(uint64_t list,const Ai& ai) {
    for(uint64_t p=list;p;p=Rd<Ai>(p).next) {
        const Ai c=Rd<Ai>(p);
        if(ai.flags==c.flags&&ai.family==c.family&&ai.socktype==c.socktype&&ai.protocol==c.protocol&&ai.addrlen==c.addrlen&&
           !std::memcmp(reinterpret_cast<const void*>(ai.addr),reinterpret_cast<const void*>(c.addr),ai.addrlen)&&
           ((ai.canonname&&c.canonname&&Narrow(ai.canonname)==Narrow(c.canonname))||(!ai.canonname&&!c.canonname)))
            return true;
    }
    return false;
}
// do_getaddrinfo + unix_getaddrinfo: the result in one block (1024 bytes, or what it needs)
int DoGetaddrinfo(const char* node,const char* service,uint64_t hints,uint64_t& info) {
    if(service&&!service[0])service="0";
    addrinfo uh{};
    if(hints) {
        const Ai h=Rd<Ai>(hints);
        uh.ai_flags=FlagsTo(h.flags);
        if(h.family)uh.ai_family=To(kFamilies,h.family,"family");
        if(h.socktype)uh.ai_socktype=To(kSockTypes,h.socktype,"socket type");
        if(h.protocol)uh.ai_protocol=std::max(To(kProtocols,h.protocol,"protocol"),0);
        if(uh.ai_protocol==IPPROTO_TCP&&uh.ai_socktype!=SOCK_STREAM&&uh.ai_socktype!=SOCK_SEQPACKET)uh.ai_socktype=0;
        else if(uh.ai_protocol==IPPROTO_UDP&&uh.ai_socktype!=SOCK_DGRAM)uh.ai_socktype=0;
        else if(uh.ai_protocol==IPPROTO_IPV6)uh.ai_protocol=0;
    }
    addrinfo* ui=nullptr;
    if(const int e=getaddrinfo(node,service,hints?&uh:nullptr,&ui))return ErrFromUnix(e);
    uint64_t needed=0;
    for(addrinfo* s=ui;s;s=s->ai_next)
        needed+=sizeof(Ai)+(s->ai_canonname?std::strlen(s->ai_canonname)+1:0)+SockaddrFromUnix(s->ai_addr,0);
    info=Win32HeapAlloc(std::max<uint64_t>(1024,needed));
    std::memset(reinterpret_cast<void*>(info),0,needed);
    uint64_t dst=info,prev=0;
    for(addrinfo* s=ui;s;s=s->ai_next) {
        Ai d{};
        uint64_t next=dst+sizeof(Ai);
        d.flags=FlagsFrom(s->ai_flags);
        d.family=From(kFamilies,s->ai_family,"family");
        if(hints) {const Ai h=Rd<Ai>(hints);d.socktype=h.socktype;d.protocol=h.protocol;}
        else {d.socktype=From(kSockTypes,s->ai_socktype,"socket type");d.protocol=From(kProtocols,s->ai_protocol,"protocol");}
        if(s->ai_canonname) {
            const size_t len=std::strlen(s->ai_canonname)+1;
            d.canonname=next;std::memcpy(reinterpret_cast<void*>(next),s->ai_canonname,len);next+=len;
        }
        d.addrlen=SockaddrFromUnix(s->ai_addr,0);
        d.addr=next;SockaddrFromUnix(s->ai_addr,next);
        d.next=0;
        next=d.addr+d.addrlen;
        Wr<Ai>(dst,d);
        if(dst==info||!InList(info,d)) {
            if(prev) {Ai p=Rd<Ai>(prev);p.next=dst;Wr<Ai>(prev,p);}
            prev=dst;dst=next;
        }
    }
    freeaddrinfo(ui);
    return 0;
}
}  // namespace

void RegisterWin32Network(std::map<std::string,Win32Handler>& h) {
    // gethostname(name, len): the host's name; WSAEFAULT when it does not fit with its NUL
    h["ws2_32.dll#57"]=[](Win32Call& c){
        char buf[256];
        if(!c.arg(0)) {c.win.setLastError(WSAEFAULT);c.ret(uint32_t(-1));return;}
        if(gethostname(buf,sizeof buf))Stop("gethostname failed");
        const size_t len=std::strlen(buf);
        if(int32_t(c.arg(1))<=int32_t(len)) {c.win.setLastError(WSAEFAULT);c.ret(uint32_t(-1));return;}
        std::memcpy(reinterpret_cast<void*>(c.arg(0)),buf,len+1);c.ret(0);};
    // getaddrinfo(node, service, hints, info*); the node "" (the fully qualified name), AI_DNS_ONLY queries, [v6]
    // nodes and the retry for an unresolvable own name stop
    h["ws2_32.dll!getaddrinfo"]=[](Win32Call& c){
        const uint64_t nodeP=c.arg(0),serviceP=c.arg(1),hints=c.arg(2),out=c.arg(3);
        Wr<uint64_t>(out,0);
        if(!nodeP&&!serviceP) {c.win.setLastError(WSAHOST_NOT_FOUND);c.ret(WSAHOST_NOT_FOUND);return;}
        const std::string node=Narrow(nodeP),service=Narrow(serviceP);
        if(nodeP) {
            if(node.empty())Stop("getaddrinfo of the fully qualified name");
            if(!serviceP&&hints&&(Rd<int>(hints)==0x4000||Rd<int>(hints)==0x4100))Stop("getaddrinfo AI_DNS_ONLY");
            if((!hints||Rd<int>(hints+4)==0||Rd<int>(hints+4)==23)&&node[0]=='[')Stop("getaddrinfo of [ipv6]");
        }
        uint64_t info=0;
        const int ret=DoGetaddrinfo(nodeP?node.c_str():nullptr,serviceP?service.c_str():nullptr,hints,info);
        if(ret&&(!hints||!(Rd<int>(hints)&4))&&nodeP)Stop("getaddrinfo: "+node+" did not resolve (Wine retries with the host's name)");
        if(!ret)Wr<uint64_t>(out,info);
        c.win.setLastError(uint32_t(ret));c.ret(uint32_t(ret));};
    h["ws2_32.dll!freeaddrinfo"]=[](Win32Call& c){Win32HeapFree(c.arg(0));};
}
}  // namespace tse
