// Network functions of the MSM2 program platform, as Wine (ValveSoftware/wine proton_10.0) answers them from the
// host: Winsock names (dlls/ws2_32 protocol.c, unixlib.c: gethostname, getaddrinfo by the host's resolver, results in
// Wine's Windows layout; engine init 0x2bbbbe0 resolves the computer's own name for IPv4) and the IP helper tables
// (dlls/iphlpapi iphlpapi_main.c over nsiproxy.sys ndis.c / ip.c and dnsapi's search list: GetIpForwardTable and
// GetAdaptersAddresses; Sound::Initialize 2d2c090 -> 307dd30 finds the default route's interface and its IPv4
// address for its log line).
#include "win32.h"
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_arp.h>
#include <net/route.h>
#include <netdb.h>
#include <netinet/in.h>
#include <resolv.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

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

// ---- IP helper (iphlpapi) over nsiproxy's tables ----
// nsiproxy.sys ndis.c: the interface list (if_nameindex order, appended as interfaces appear), types from
// SIOCGIFHWADDR / IFF_POINTOPOINT / SIOCGIWNAME, LUID {index, type}, GUID {index, 0, 0, 00 00 "NetDev"}.
// The fake ethernet adapter (WINE_FAKE_ETH_PRESENCE, or SteamGameId 1293830) is off: the shipped game's launch sets
// neither (its SteamGameId is MSM2's).
constexpr uint32_t IF_TYPE_OTHER=1,IF_TYPE_ETHERNET=6,IF_TYPE_TOKENRING=9,IF_TYPE_FDDI=15,IF_TYPE_PPP=23,IF_TYPE_LOOPBACK=24,
    IF_TYPE_SLIP=28,IF_TYPE_IEEE80211=71;
struct IfEntry {uint32_t index,type;std::string name;uint32_t physLength=0;uint8_t phys[8]{};uint64_t luid() const {
    return (uint64_t(index&0xffffff)<<24)|(uint64_t(type)<<48);}};
std::mutex ifLock;
std::vector<IfEntry> ifList;
void IfPhysical(IfEntry& e) {
    static const struct {unsigned short arp;uint32_t type,len;} kTypes[]={{ARPHRD_LOOPBACK,IF_TYPE_LOOPBACK,0},
        {ARPHRD_ETHER,IF_TYPE_ETHERNET,6},{ARPHRD_FDDI,IF_TYPE_FDDI,6},{ARPHRD_IEEE802,IF_TYPE_TOKENRING,6},
        {ARPHRD_IEEE802_TR,IF_TYPE_TOKENRING,6},{ARPHRD_SLIP,IF_TYPE_SLIP,0},{ARPHRD_PPP,IF_TYPE_PPP,0}};
    e.type=IF_TYPE_OTHER;
    ifreq ifr{};
    if(e.name.size()+1>sizeof ifr.ifr_name)return;
    std::memcpy(ifr.ifr_name,e.name.c_str(),e.name.size()+1);
    const int fd=socket(PF_INET,SOCK_DGRAM,0);
    if(fd==-1)Stop("iphlpapi: no socket for the interface queries");
    if(!ioctl(fd,SIOCGIFHWADDR,&ifr)) {
        for(auto& t:kTypes)if(ifr.ifr_hwaddr.sa_family==t.arp) {
            e.type=t.type;e.physLength=t.len;std::memcpy(e.phys,ifr.ifr_hwaddr.sa_data,t.len);break;
        }
        if(e.type==IF_TYPE_OTHER&&!ioctl(fd,SIOCGIFFLAGS,&ifr)&&(ifr.ifr_flags&IFF_POINTOPOINT))e.type=IF_TYPE_PPP;
        if(e.type==IF_TYPE_ETHERNET) {
            // SIOCGIWNAME (linux/wireless.h 0x8b01; struct iwreq is the interface name and a 16-byte union, which
            // ifreq covers; that header conflicts with net/if.h)
            ifreq w{};
            std::memcpy(w.ifr_name,e.name.c_str(),e.name.size()+1);
            if(ioctl(fd,0x8b01,&w)!=-1)e.type=IF_TYPE_IEEE80211;
        }
    }
    close(fd);
}
bool UpdateIfTable() {
    struct if_nameindex* indices=if_nameindex();
    bool added=false;
    for(struct if_nameindex* i=indices;i->if_index;++i) {
        if(std::any_of(ifList.begin(),ifList.end(),[&](const IfEntry& e) {return e.index==i->if_index;}))continue;
        if(std::strlen(i->if_name)>=IFNAMSIZ)continue;
        IfEntry e{i->if_index,0,i->if_name};
        IfPhysical(e);
        ifList.push_back(e);
        added=true;
    }
    if_freenameindex(indices);
    return added;
}
// convert_unix_name_to_luid: the entry of a unix interface name (the table updated once when it is missing)
const IfEntry* IfByName(const std::string& name) {
    for(int updated=0;;) {
        for(auto& e:ifList)if(e.name==name)return &e;
        if(updated++||!UpdateIfTable())return nullptr;
    }
}
uint32_t Popcount(uint32_t v) {return uint32_t(__builtin_popcount(v));}
// ip.c ip_unicast_enumerate_all (IPv4): getifaddrs order
struct Unicast4 {uint64_t luid;uint32_t ifType,addr,onLink;};
std::vector<Unicast4> Unicast4Table() {
    std::vector<Unicast4> out;
    ifaddrs* addrs;
    if(getifaddrs(&addrs))return out;
    for(ifaddrs* a=addrs;a;a=a->ifa_next) {
        if(!a->ifa_addr||a->ifa_addr->sa_family!=AF_INET)continue;
        const IfEntry* e=IfByName(a->ifa_name);
        Unicast4 u{e?e->luid():0,e?e->type:0,reinterpret_cast<const sockaddr_in*>(a->ifa_addr)->sin_addr.s_addr,0};
        if(a->ifa_netmask&&a->ifa_netmask->sa_family==AF_INET)
            u.onLink=Popcount(reinterpret_cast<const sockaddr_in*>(a->ifa_netmask)->sin_addr.s_addr);
        out.push_back(u);
    }
    freeifaddrs(addrs);
    return out;
}
// ip.c ipv4_forward_enumerate_all (Linux): the loopback interface's two routes, then /proc/net/route
struct Forward4 {uint64_t luid;uint32_t ifIndex,prefix,prefixLen,nextHop,metric,protocol;};
std::vector<Forward4> Forward4Table() {
    std::vector<Forward4> out;
    ifaddrs* addrs;
    if(getifaddrs(&addrs))Stop("iphlpapi: getifaddrs failed (Wine: STATUS_NO_MORE_ENTRIES)");
    for(ifaddrs* a=addrs;a;a=a->ifa_next) {
        if(!(a->ifa_flags&IFF_LOOPBACK))continue;
        const IfEntry* e=IfByName(a->ifa_name);
        if(!e)continue;
        out.push_back({e->luid(),e->index,htonl(0x7f000000),8,0,256,2});
        out.push_back({e->luid(),e->index,htonl(INADDR_LOOPBACK),32,0,256,2});
        break;
    }
    freeifaddrs(addrs);
    FILE* fp=std::fopen("/proc/net/route","r");
    if(!fp)Stop("iphlpapi: no /proc/net/route (Wine: STATUS_NOT_SUPPORTED)");
    char buf[512];
    if(!std::fgets(buf,sizeof buf,fp))buf[0]=0;  // header
    while(char* ptr=std::fgets(buf,sizeof buf,fp)) {
        while(!isspace(uint8_t(*ptr)))ptr++;
        *ptr++=0;
        const IfEntry* e=IfByName(buf);
        if(!e)continue;
        Forward4 f{e->luid(),e->index,0,0,0,0,0};
        f.prefix=uint32_t(std::strtoul(ptr,&ptr,16));
        f.nextHop=uint32_t(std::strtoul(ptr+1,&ptr,16));
        const uint32_t rtf=uint32_t(std::strtoul(ptr+1,&ptr,16));
        std::strtoul(ptr+1,&ptr,16);
        std::strtoul(ptr+1,&ptr,16);
        f.metric=uint32_t(std::strtoul(ptr+1,&ptr,16));
        f.prefixLen=Popcount(uint32_t(std::strtoul(ptr+1,&ptr,16)));
        f.protocol=(rtf&RTF_GATEWAY)?3:2;  // MIB_IPPROTO_NETMGMT : MIB_IPPROTO_LOCAL
        out.push_back(f);
    }
    std::fclose(fp);
    return out;
}
// msvcrt misc.c qsort_s (iphlpapi's CRT): small_sort below 8, median-of-three quicksort
void WineQsort(std::vector<uint64_t>& v,const std::function<int(uint64_t,uint64_t)>& cmp) {
    if(v.size()<2)return;
    auto small=[&](size_t base,size_t n) {
        for(size_t e=n;e>1;e--) {
            size_t max=base,p=base;
            for(size_t i=1;i<e;i++) {p=base+i;if(cmp(v[p],v[max])>0)max=p;}
            if(p!=max)std::swap(v[p],v[max]);
        }
    };
    size_t stackLo[64],stackHi[64];
    int pos=0;
    stackLo[0]=0;stackHi[0]=v.size()-1;
    while(pos>=0) {
        const size_t beg=stackLo[pos],end=stackHi[pos--];
        if(end-beg<8) {small(beg,end-beg+1);continue;}
        size_t lo=beg,hi=end,med=lo+(hi-lo+1)/2;
        if(cmp(v[lo],v[med])>0)std::swap(v[lo],v[med]);
        if(cmp(v[lo],v[hi])>0)std::swap(v[lo],v[hi]);
        if(cmp(v[med],v[hi])>0)std::swap(v[med],v[hi]);
        lo++;hi--;
        for(;;) {
            while(lo<=hi) {if(lo!=med&&cmp(v[lo],v[med])>0)break;lo++;}
            while(med!=hi) {if(cmp(v[hi],v[med])<=0)break;hi--;}
            if(hi<lo)break;
            std::swap(v[lo],v[hi]);
            if(hi==med)med=lo;
            lo++;hi--;
        }
        while(hi>beg) {if(hi!=med&&cmp(v[hi],v[med])!=0)break;hi--;}
        if(hi-beg>=end-lo) {stackLo[++pos]=beg;stackHi[pos]=hi;stackLo[++pos]=lo;stackHi[pos]=end;}
        else {stackLo[++pos]=lo;stackHi[pos]=end;stackLo[++pos]=beg;stackHi[pos]=hi;}
    }
}
// dnsapi libresolv.c resolv_get_searchlist: the resolver's search domains (the first is an adapter's DnsSuffix)
std::vector<std::string> SearchList() {
    struct __res_state r{};
    if(res_ninit(&r))Stop("iphlpapi: res_ninit failed");
    std::vector<std::string> out;
    for(int i=0;i<MAXDNSRCH+1&&r.dnsrch[i];i++)out.push_back(r.dnsrch[i]);
    res_nclose(&r);
    return out;
}
std::u16string Wide(const std::string& s) {std::u16string w;for(unsigned char ch:s) {if(ch>=0x80)Stop("iphlpapi: a non-ASCII name");w+=char16_t(ch);}return w;}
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
    // inet_ntop(family, addr, buffer, len): protocol.c over ntdll RtlIpv4AddressToStringExA ("%u.%u.%u.%u"); a short
    // buffer or a null one sets the last error STATUS_INVALID_PARAMETER (as Wine does) and returns null. IPv6 stops.
    h["ws2_32.dll!inet_ntop"]=[](Win32Call& c){
        const uint32_t family=uint32_t(c.arg(0));
        const uint64_t addr=c.arg(1),buffer=c.arg(2),len=c.arg(3);
        if(!buffer) {c.win.setLastError(0xc000000d);c.ret(0);return;}
        if(family==23)Stop("inet_ntop of an IPv6 address");
        if(family!=2) {c.win.setLastError(10047);c.ret(0);return;}  // WSAEAFNOSUPPORT
        if(!addr) {c.win.setLastError(0xc000000d);c.ret(0);return;}
        const uint64_t size=std::min<uint64_t>(len,0xffffffffu);
        char tmp[32];
        const uint8_t* b=reinterpret_cast<const uint8_t*>(addr);
        const int needed=std::snprintf(tmp,sizeof tmp,"%u.%u.%u.%u",b[0],b[1],b[2],b[3]);
        if(size>uint64_t(needed)) {std::memcpy(reinterpret_cast<void*>(buffer),tmp,size_t(needed)+1);c.ret(buffer);return;}
        c.win.setLastError(0xc000000d);c.ret(0);};
    // GetIpForwardTable(table, size, sort): iphlpapi_main.c; direct routes take their interface's first IPv4 address
    // as next hop; sorted by ipforward_row_cmp (dest, protocol, policy, next hop; addresses in network order)
    h["iphlpapi.dll!GetIpForwardTable"]=[](Win32Call& c){
        const uint64_t table=c.arg(0),size=c.arg(1);
        const bool sort=uint32_t(c.arg(2))!=0;
        if(!size) {c.ret(87);return;}
        std::lock_guard<std::mutex> lock(ifLock);
        const auto rows=Forward4Table();
        const uint32_t needed=4+0x38*uint32_t(rows.size());
        if(!table||Rd<uint32_t>(size)<needed) {Wr<uint32_t>(size,needed);c.ret(122);return;}
        const auto uni=Unicast4Table();
        Wr<uint32_t>(table,uint32_t(rows.size()));
        for(size_t i=0;i<rows.size();++i) {
            const auto& f=rows[i];
            const uint64_t row=table+4+0x38*i;
            uint32_t next=f.nextHop;
            const uint32_t type=next?4:3;  // MIB_IPROUTE_TYPE_INDIRECT : DIRECT
            if(!next)for(auto& u:uni)if(u.luid==f.luid) {next=u.addr;break;}
            const uint32_t mask=f.prefixLen?htonl(~0u<<(32-f.prefixLen)):0;
            const uint32_t v[14]={f.prefix,mask,0,next,f.ifIndex,type,f.protocol,0,0,f.metric,0,0,0,0};
            std::memcpy(reinterpret_cast<void*>(row),v,sizeof v);
        }
        if(sort) {
            std::vector<uint64_t> keys;
            for(size_t i=0;i<rows.size();++i)keys.push_back(i);
            std::vector<std::array<uint32_t,14>> copy(rows.size());
            for(size_t i=0;i<rows.size();++i)std::memcpy(copy[i].data(),reinterpret_cast<const void*>(table+4+0x38*i),0x38);
            auto cmp=[&](uint64_t a,uint64_t b) {
                auto u=[](uint32_t x,uint32_t y) {return x<y?-1:x>y?1:0;};
                const auto& ra=copy[a];const auto& rb=copy[b];
                if(int r=u(ntohl(ra[0]),ntohl(rb[0])))return r;
                if(int r=u(ra[6],rb[6]))return r;
                if(int r=u(ra[2],rb[2]))return r;
                return u(ntohl(ra[3]),ntohl(rb[3]));
            };
            WineQsort(keys,cmp);
            for(size_t i=0;i<keys.size();++i)std::memcpy(reinterpret_cast<void*>(table+4+0x38*i),copy[keys[i]].data(),0x38);
        }
        c.ret(0);};
    // GetAdaptersAddresses(family, flags, reserved, addresses, size): iphlpapi_main.c adapters_addresses_alloc / size /
    // sort / copy for AF_INET. Flags beyond GAA_FLAG_SKIP_UNICAST/ANYCAST/MULTICAST/DNS_SERVER/FRIENDLY_NAME, a
    // DNS server query, or another family stop.
    h["iphlpapi.dll!GetAdaptersAddresses"]=[](Win32Call& c){
        const uint32_t family=uint32_t(c.arg(0)),flags=uint32_t(c.arg(1));
        const uint64_t out=c.arg(3),size=Rd<uint64_t>(c.entryRsp+0x28);
        if(family!=2)Stop("GetAdaptersAddresses: family "+std::to_string(family));
        if((flags&~0x2fu)||!(flags&8))Stop("GetAdaptersAddresses: flags "+std::to_string(flags));
        if(!size) {c.ret(87);return;}
        std::lock_guard<std::mutex> lock(ifLock);
        UpdateIfTable();
        struct Aa {IfEntry e;uint32_t oper,mtu;uint64_t speed;std::vector<Unicast4> uni;uint32_t metric4=~0u;
                   std::string adapterName;std::u16string descr,suffix;};
        std::vector<Aa> aa;
        for(const auto& e:ifList) {
            Aa a{e,0,0,0,{},~0u,{},{},{}};
            // ndis.c ifinfo_fill_dynamic: oper status from SIOCGIFFLAGS, MTU, link speed 1000000 when /proc/net/dev
            // lists the interface
            ifreq req{};
            std::memcpy(req.ifr_name,e.name.c_str(),e.name.size()+1);
            const int fd=socket(PF_INET,SOCK_DGRAM,0);
            if(fd==-1)Stop("iphlpapi: no socket for the interface queries");
            a.oper=!ioctl(fd,SIOCGIFFLAGS,&req)?((req.ifr_flags&IFF_UP)?1:2):4;
            a.mtu=!ioctl(fd,SIOCGIFMTU,&req)?uint32_t(req.ifr_mtu):0;
            close(fd);
            a.speed=0;
            if(FILE* fp=std::fopen("/proc/net/dev","r")) {
                char buf[512];
                while(char* p=std::fgets(buf,sizeof buf,fp)) {
                    while(*p&&isspace(uint8_t(*p)))p++;
                    if(!strncasecmp(p,e.name.c_str(),e.name.size())&&p[e.name.size()]==':') {a.speed=1000000;break;}
                }
                std::fclose(fp);
            }
            char guid[40];
            std::snprintf(guid,sizeof guid,"{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",e.index,0,0,0,0,'N','e','t','D','e','v');
            a.adapterName=guid;
            // IF_COUNTED_STRING (256 characters + NUL) of the unix name: descr and alias
            a.descr=Wide(e.name.size()>256?e.name.substr(0,256):e.name);
            aa.push_back(a);
        }
        if(!(flags&1)) {
            const auto uni=Unicast4Table();
            for(auto& a:aa)for(auto& u:uni)if(u.luid==a.e.luid())a.uni.push_back(u);
        }
        const auto fwd=Forward4Table();
        for(auto& a:aa)for(auto& f:fwd)if(f.luid==a.e.luid()&&f.metric)a.metric4=std::min(a.metric4,f.metric);
        {
            const auto search=SearchList();
            const std::u16string first=search.empty()?u"":Wide(search[0]);
            for(auto& a:aa)a.suffix=first.size()<256?first:u"";
        }
        constexpr uint32_t kAa=0x1c0,kUni=0x40;
        uint32_t needed=0;
        for(auto& a:aa) {
            needed+=kAa+((uint32_t(a.adapterName.size())+1+1)&~1u);
            needed+=uint32_t(a.descr.size()+1+a.suffix.size()+1)*2;
            needed+=uint32_t(a.descr.size()+1)*2;  // FriendlyName (the alias; GAA_FLAG_SKIP_FRIENDLY_NAME is ignored)
            needed=(needed+7)&~7u;
            for(size_t i=0;i<a.uni.size();++i)needed=(needed+kUni+16+7)&~7u;
        }
        if(!out||Rd<uint32_t>(size)<needed) {Wr<uint32_t>(size,needed);c.ret(111);return;}
        // adapters_addresses_sort: by min(Ipv4Metric, Ipv6Metric); Ipv6Metric stays 0 for AF_INET
        std::vector<uint64_t> order;
        for(size_t i=0;i<aa.size();++i)order.push_back(i);
        WineQsort(order,[&](uint64_t,uint64_t) {return 0;});
        uint64_t dst=out;
        for(size_t k=0;k<order.size();++k) {
            const Aa& a=aa[order[k]];
            std::memset(reinterpret_cast<void*>(dst),0,kAa);
            Wr<uint32_t>(dst,kAa);Wr<uint32_t>(dst+4,a.e.index);
            uint64_t p=dst+kAa;
            Wr<uint64_t>(dst+0x10,p);
            std::memcpy(reinterpret_cast<void*>(p),a.adapterName.c_str(),a.adapterName.size()+1);
            p+=(a.adapterName.size()+1+1)&~size_t(1);
            auto wstr=[&](uint64_t field,const std::u16string& w) {
                Wr<uint64_t>(dst+field,p);
                std::memcpy(reinterpret_cast<void*>(p),w.c_str(),(w.size()+1)*2);
                p+=(w.size()+1)*2;
            };
            wstr(0x40,a.descr);   // Description
            wstr(0x38,a.suffix);  // DnsSuffix
            wstr(0x48,a.descr);   // FriendlyName
            p=(p+7)&~uint64_t(7);
            std::memcpy(reinterpret_cast<void*>(dst+0x50),a.e.phys,a.e.physLength);
            Wr<uint32_t>(dst+0x58,a.e.physLength);
            Wr<uint32_t>(dst+0x5c,a.uni.empty()?0:0x80);  // Flags: Ipv4Enabled
            Wr<uint32_t>(dst+0x60,a.mtu);Wr<uint32_t>(dst+0x64,a.e.type);Wr<uint32_t>(dst+0x68,a.oper);
            Wr<uint64_t>(dst+0xb8,a.speed);Wr<uint64_t>(dst+0xc0,a.speed);
            Wr<uint32_t>(dst+0xd8,a.metric4);
            Wr<uint64_t>(dst+0xe0,a.e.luid());
            Wr<uint32_t>(dst+0x10c,1);  // NET_IF_CONNECTION_DEDICATED
            uint64_t link=dst+0x18;
            for(const auto& u:a.uni) {
                const uint64_t e=p;
                std::memset(reinterpret_cast<void*>(e),0,kUni);
                Wr<uint32_t>(e,kUni);
                Wr<uint32_t>(e+4,(u.addr&0xff)==127?0:1);  // IP_ADAPTER_ADDRESS_DNS_ELIGIBLE unless loopback
                Wr<uint64_t>(e+0x10,e+kUni);Wr<uint32_t>(e+0x18,16);
                const uint32_t origin=u.ifType!=IF_TYPE_LOOPBACK?3:1;  // IpPrefix/SuffixOriginDhcp : Manual
                Wr<uint32_t>(e+0x20,origin);Wr<uint32_t>(e+0x24,origin);
                Wr<uint32_t>(e+0x28,4);  // IpDadStatePreferred
                Wr<uint32_t>(e+0x2c,60000);Wr<uint32_t>(e+0x30,60000);Wr<uint32_t>(e+0x34,60000);
                Wr<uint8_t>(e+0x38,uint8_t(u.onLink));
                std::memset(reinterpret_cast<void*>(e+kUni),0,16);
                Wr<uint16_t>(e+kUni,2);Wr<uint32_t>(e+kUni+4,u.addr);
                Wr<uint64_t>(link,e);link=e+8;
                p=e+kUni+16;
            }
            if(k+1<order.size()) {Wr<uint64_t>(dst+8,p);dst=p;}
        }
        c.ret(0);};
}
}  // namespace tse
