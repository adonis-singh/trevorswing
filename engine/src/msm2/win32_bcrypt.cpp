// BCrypt of the MSM2 program platform (bcrypt.dll as Wine implements it): algorithm providers, hashes (SHA-1/256,
// HMAC), AES keys (GCM) and the system RNG, on this host (OpenSSL's EVP for the primitives). Only what the program
// uses: anything else stops naming it.
#include "win32.h"
#include <cstring>
#include <list>
#include <memory>
#include <mutex>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <stdexcept>
#include <string>
#include <sys/random.h>
#include <vector>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
std::string WideAt(uint64_t p) {
    std::string s;if(!p)return s;
    for(char16_t ch;(ch=Rd<char16_t>(p))!=0;p+=2) {if(ch>=0x80)Stop("a non-ASCII BCrypt name");s+=char(ch);}
    return s;
}
struct Provider {std::string algorithm,chaining;bool hmac=false,reusable=false;};
struct Hash {Provider* provider;std::vector<uint8_t> secret;EVP_MD_CTX* md=nullptr;HMAC_CTX* mac=nullptr;};
struct Key {Provider* provider;std::vector<uint8_t> secret;};
std::mutex mutex;
std::list<Provider> providers;
std::list<Hash> hashes;
std::list<Key> keys;
const EVP_MD* Digest(const std::string& a) {
    if(a=="SHA256")return EVP_sha256();
    if(a=="SHA1")return EVP_sha1();
    Stop("a hash of algorithm "+a);
}
// Wine's object lengths (dlls/bcrypt: builtin_algorithms[].object_length / hash_length / block_length)
uint32_t ObjectLength(const Provider& p) {
    if(p.algorithm=="AES")return 654;
    if(p.algorithm=="SHA256")return 286;
    if(p.algorithm=="SHA1")return 278;
    Stop("ObjectLength of "+p.algorithm);
}
void Begin(Hash& h) {
    if(h.provider->hmac) {
        h.mac=HMAC_CTX_new();
        HMAC_Init_ex(h.mac,h.secret.data(),int(h.secret.size()),Digest(h.provider->algorithm),nullptr);
    } else {
        h.md=EVP_MD_CTX_new();
        EVP_DigestInit_ex(h.md,Digest(h.provider->algorithm),nullptr);
    }
}
void End(Hash& h) {
    if(h.mac) {HMAC_CTX_free(h.mac);h.mac=nullptr;}
    if(h.md) {EVP_MD_CTX_free(h.md);h.md=nullptr;}
}
}  // namespace

void RegisterWin32BCrypt(std::map<std::string,Win32Handler>& h) {
    auto B=[&](const char* name,Win32Handler f) {h[std::string("bcrypt.dll!")+name]=std::move(f);};
    B("BCryptOpenAlgorithmProvider",[](Win32Call& c){
        const std::string algorithm=WideAt(c.arg(1));
        if(c.arg(2))Stop("BCryptOpenAlgorithmProvider with an implementation name");
        if(algorithm!="AES"&&algorithm!="RNG"&&algorithm!="SHA256"&&algorithm!="SHA1")Stop("BCrypt algorithm "+algorithm);
        const uint32_t flags=uint32_t(c.arg(3));
        if(flags&~0x28u)Stop("BCryptOpenAlgorithmProvider flags "+std::to_string(flags));
        std::lock_guard<std::mutex> l(mutex);
        Provider& p=providers.emplace_back(Provider{algorithm,algorithm=="AES"?"ChainingModeCBC":"",(flags&8)!=0,(flags&0x20)!=0});
        Wr<uint64_t>(c.arg(0),uint64_t(uintptr_t(&p)));
        c.ret(0);});
    B("BCryptCloseAlgorithmProvider",[](Win32Call& c){c.ret(0);});
    B("BCryptGetProperty",[](Win32Call& c){
        auto& p=*reinterpret_cast<Provider*>(c.arg(0));
        const std::string name=WideAt(c.arg(1));
        uint32_t value;
        if(name=="ObjectLength")value=ObjectLength(p);
        else if(name=="HashDigestLength")value=uint32_t(EVP_MD_get_size(Digest(p.algorithm)));
        else if(name=="BlockLength"&&p.algorithm=="AES")value=16;
        else Stop("BCryptGetProperty "+name+" of "+p.algorithm);
        if(c.arg(4))Wr<uint32_t>(c.arg(4),4);
        if(!c.arg(2)) {c.ret(0);return;}
        if(uint32_t(c.arg(3))<4) {c.ret(0xc0000023u);return;}  // STATUS_BUFFER_TOO_SMALL
        Wr<uint32_t>(c.arg(2),value);c.ret(0);});
    B("BCryptSetProperty",[](Win32Call& c){
        auto& p=*reinterpret_cast<Provider*>(c.arg(0));
        const std::string name=WideAt(c.arg(1));
        if(name!="ChainingMode"||p.algorithm!="AES")Stop("BCryptSetProperty "+name+" of "+p.algorithm);
        p.chaining=WideAt(c.arg(2));
        if(p.chaining!="ChainingModeGCM")Stop("AES chaining mode "+p.chaining);
        c.ret(0);});
    B("BCryptCreateHash",[](Win32Call& c){
        auto* p=reinterpret_cast<Provider*>(c.arg(0));
        const uint64_t secret=c.arg(4);const uint32_t secretBytes=uint32_t(c.arg(5));
        if(uint32_t(c.arg(6))&~0x20u)Stop("BCryptCreateHash flags");
        std::lock_guard<std::mutex> l(mutex);
        Hash& hh=hashes.emplace_back(Hash{p,{}});
        if(secretBytes)hh.secret.assign(reinterpret_cast<const uint8_t*>(secret),reinterpret_cast<const uint8_t*>(secret)+secretBytes);
        Begin(hh);
        Wr<uint64_t>(c.arg(1),uint64_t(uintptr_t(&hh)));
        c.ret(0);});
    B("BCryptHashData",[](Win32Call& c){
        auto& hh=*reinterpret_cast<Hash*>(c.arg(0));
        const auto* data=reinterpret_cast<const uint8_t*>(c.arg(1));const uint32_t bytes=uint32_t(c.arg(2));
        if(hh.mac)HMAC_Update(hh.mac,data,bytes);else EVP_DigestUpdate(hh.md,data,bytes);
        c.ret(0);});
    B("BCryptFinishHash",[](Win32Call& c){
        auto& hh=*reinterpret_cast<Hash*>(c.arg(0));
        uint8_t out[EVP_MAX_MD_SIZE];unsigned n=0;
        if(hh.mac)HMAC_Final(hh.mac,out,&n);else EVP_DigestFinal_ex(hh.md,out,&n);
        if(uint32_t(c.arg(2))!=n) {c.ret(0xc000000du);return;}  // STATUS_INVALID_PARAMETER
        std::memcpy(reinterpret_cast<void*>(c.arg(1)),out,n);
        End(hh);
        if(hh.provider->reusable)Begin(hh);
        c.ret(0);});
    B("BCryptDestroyHash",[](Win32Call& c){
        std::lock_guard<std::mutex> l(mutex);
        auto* hh=reinterpret_cast<Hash*>(c.arg(0));End(*hh);
        hashes.remove_if([&](const Hash& x){return &x==hh;});
        c.ret(0);});
    B("BCryptGenerateSymmetricKey",[](Win32Call& c){
        auto* p=reinterpret_cast<Provider*>(c.arg(0));
        if(p->algorithm!="AES")Stop("a symmetric key of "+p->algorithm);
        const uint64_t secret=c.arg(4);const uint32_t bytes=uint32_t(c.arg(5));
        std::lock_guard<std::mutex> l(mutex);
        Key& k=keys.emplace_back(Key{p,{reinterpret_cast<const uint8_t*>(secret),reinterpret_cast<const uint8_t*>(secret)+bytes}});
        Wr<uint64_t>(c.arg(1),uint64_t(uintptr_t(&k)));
        c.ret(0);});
    B("BCryptDestroyKey",[](Win32Call& c){
        std::lock_guard<std::mutex> l(mutex);
        auto* k=reinterpret_cast<Key*>(c.arg(0));keys.remove_if([&](const Key& x){return &x==k;});
        c.ret(0);});
    // crypt32 CryptBinaryToStringA: CRYPT_STRING_BASE64 (1) and CRYPT_STRING_HEXRAW (12), with or without
    // CRYPT_STRING_NOCRLF; Wine's output (base64 lines of 64 characters ending CRLF; hexraw lowercase, CRLF).
    h["crypt32.dll!CryptBinaryToStringA"]=[](Win32Call& c){
        const auto* data=reinterpret_cast<const uint8_t*>(c.arg(0));const uint32_t bytes=uint32_t(c.arg(1)),flags=uint32_t(c.arg(2));
        const bool nocrlf=(flags&0x40000000)!=0;const uint32_t kind=flags&0xffff;
        std::string out;
        if(kind==1) {
            static const char* table="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            std::string line;
            for(uint32_t i=0;i<bytes;i+=3) {
                const uint32_t n=uint32_t(data[i])<<16|(i+1<bytes?uint32_t(data[i+1])<<8:0)|(i+2<bytes?data[i+2]:0);
                line+=table[n>>18&63];line+=table[n>>12&63];
                line+=i+1<bytes?table[n>>6&63]:'=';line+=i+2<bytes?table[n&63]:'=';
                if(line.size()==64) {out+=line;if(!nocrlf)out+="\r\n";line.clear();}
            }
            if(!line.empty()) {out+=line;if(!nocrlf)out+="\r\n";}
        } else if(kind==12) {
            static const char* hex="0123456789abcdef";
            for(uint32_t i=0;i<bytes;++i) {out+=hex[data[i]>>4];out+=hex[data[i]&15];}
            if(!nocrlf)out+="\r\n";
        } else Stop("CryptBinaryToStringA format "+std::to_string(kind));
        const uint32_t cap=Rd<uint32_t>(c.arg(4));
        if(!c.arg(3)) {Wr<uint32_t>(c.arg(4),uint32_t(out.size()+1));c.ret(1);return;}
        if(cap<out.size()+1) {Wr<uint32_t>(c.arg(4),uint32_t(out.size()+1));c.win.setLastError(234);c.ret(0);return;}
        std::memcpy(reinterpret_cast<void*>(c.arg(3)),out.c_str(),out.size()+1);
        Wr<uint32_t>(c.arg(4),uint32_t(out.size()));c.ret(1);};
    // CoCreateGuid: rpcrt4 UuidCreate (BCryptGenRandom bytes, version 4, variant 10)
    h["ole32.dll!CoCreateGuid"]=[](Win32Call& c){
        const uint64_t g=c.arg(0);
        for(uint32_t done=0;done<16;) {
            const ssize_t n=getrandom(reinterpret_cast<void*>(g+done),16-done,0);
            if(n<=0)Stop("getrandom");
            done+=uint32_t(n);
        }
        Wr<uint16_t>(g+6,uint16_t((Rd<uint16_t>(g+6)&0x0fff)|0x4000));
        Wr<uint8_t>(g+8,uint8_t((Rd<uint8_t>(g+8)&0x3f)|0x80));
        c.ret(0);};
    B("BCryptGenRandom",[](Win32Call& c){
        const uint64_t out=c.arg(1);const uint32_t bytes=uint32_t(c.arg(2));
        for(uint32_t done=0;done<bytes;) {
            const ssize_t n=getrandom(reinterpret_cast<void*>(out+done),bytes-done,0);
            if(n<=0)Stop("getrandom");
            done+=uint32_t(n);
        }
        c.ret(0);});
}
}  // namespace tse
