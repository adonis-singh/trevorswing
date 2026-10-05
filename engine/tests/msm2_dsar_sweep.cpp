// The IO system's DSAR reads (Msm2IoSystem, the platform service under MSM2's StreamingFileSystem) against MSM2's own
// decoders in-process: every block of every DSAR archive in the user's install is read through the IO system at its
// uncompressed range and compared with the block decoded by Spider-Man2.exe's custom-decompression path (3229600:
// format 0x81 = DSAR type 3 -> LZ4 3089690; format 1 = DSAR type 2 -> the GDeflate tile loop over 506f9d0/506fa20/
// 506fa10; the type -> format map is 322bb3e). A 64-byte read across each block boundary checks the block walk.
//   msm2_dsar_sweep [--every N]   (default: every block; N > 1 samples every Nth block of each archive)
#include "msm2_io_system.h"
#include "pe.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <mutex>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
struct Block {uint64_t realOffset,storedOffset;uint32_t realBytes,storedBytes;uint8_t type,pad[7];};
struct Archive {std::string path;int fd;uint32_t file;std::vector<Block> blocks;};
MSABI void* NMalloc(size_t n){return std::malloc(n);}
MSABI void NFree(void* p){std::free(p);}
ts::PeImage* exe;
using Lz4=int32_t(MSABI*)(const void*,void*,int32_t,int32_t);
using Create=void*(MSABI*)();
using Tile=int32_t(MSABI*)(void*,const void*,uint64_t,void*,uint64_t,uint64_t);
using Release=void(MSABI*)(void*);
// 3229600's format-1 path: header {id 4, ~id, u16 tiles, u32 last-tile size word}, tile offsets from +8 (entry 0 is the
// last tile's compressed size), 64 KiB tiles.
bool NativeGDeflate(const uint8_t* src,uint8_t* dst){
    if(src[0]!=4||src[1]!=uint8_t(~src[0]))return false;
    uint16_t tiles;std::memcpy(&tiles,src+2,2);
    const uint8_t* offsets=src+8;const uint8_t* data=offsets+uint64_t(tiles)*4;
    void* d=reinterpret_cast<Create>(exe->at(0x506f9d0))();
    uint32_t done=0;
    for(uint32_t i=0;i<tiles;++i){
        uint32_t start=0;if(i)std::memcpy(&start,offsets+i*4,4);
        uint64_t compressed,bytes=0x10000;
        if(i+1<tiles){uint32_t next;std::memcpy(&next,offsets+(i+1)*4,4);compressed=uint64_t(next)-start;}
        else{
            uint32_t first;std::memcpy(&first,offsets,4);compressed=first;
            uint32_t word;std::memcpy(&word,src+4,4);if(word&0xffffc)bytes=(word>>2)&0x3ffff;
        }
        const uint64_t input[2]{uint64_t(uintptr_t(data+start)),compressed};
        if(reinterpret_cast<Tile>(exe->at(0x506fa20))(d,input,1,dst+(uint64_t(i)<<16),bytes,0))break;
        ++done;
    }
    reinterpret_cast<Release>(exe->at(0x506fa10))(d);
    return done==tiles;
}
bool NativeDecode(const Block& b,const uint8_t* stored,uint8_t* out){
    if(b.type==3)return reinterpret_cast<Lz4>(exe->at(0x3089690))(stored,out,int32_t(b.storedBytes),int32_t(b.realBytes))==int32_t(b.realBytes);
    if(b.type==2)return NativeGDeflate(stored,out);
    throw std::runtime_error("DSAR block type "+std::to_string(b.type));
}
void ReadAll(int fd,void* out,uint64_t bytes,uint64_t offset){
    uint64_t done=0;
    while(done<bytes){const ssize_t got=::pread(fd,static_cast<uint8_t*>(out)+done,bytes-done,off_t(offset+done));
        if(got<=0)throw std::runtime_error("short archive read");done+=uint64_t(got);}
}
}  // namespace

int main(int argc,char** argv){
    try{
        uint32_t every=1;
        for(int i=1;i<argc;++i)if(std::string(argv[i])=="--every"&&i+1<argc)every=uint32_t(std::stoul(argv[++i]));
        const std::string home=std::getenv("HOME");
        auto image=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");exe=&image;
        auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* n:{"memcpy","memmove","memset"})if(image.iat.contains(std::string("vcruntime140.dll!")+n))
            image.set_import(std::string("vcruntime140.dll!")+n,reinterpret_cast<void*>(crt.export_va(n)));
        // libdeflate's allocator hooks aabb8e0/aabb8e8 (506fb90 sets them in the shipped game's startup).
        image.ref<void*>(0xaabb8e0)=reinterpret_cast<void*>(NMalloc);image.ref<void*>(0xaabb8e8)=reinterpret_cast<void*>(NFree);
        tse::Msm2IoSystem io;
        std::vector<Archive> archives;
        const std::string dir=home+"/Games/MSM2/d";
        DIR* d=opendir(dir.c_str());if(!d)throw std::runtime_error("no archive directory");
        std::vector<std::string> names;
        while(dirent* e=readdir(d))if(e->d_name[0]!='.')names.push_back(e->d_name);
        closedir(d);std::sort(names.begin(),names.end());
        uint64_t raw=0;
        for(auto& n:names){
            Archive a;a.path=dir+"/"+n;a.fd=::open(a.path.c_str(),O_RDONLY|O_CLOEXEC);
            uint8_t head[32]{};
            if(a.fd<0||::pread(a.fd,head,32,0)!=32||std::memcmp(head,"DSAR",4)){if(a.fd>=0)::close(a.fd);++raw;continue;}
            uint32_t end;std::memcpy(&end,head+12,4);
            a.blocks.resize((end-32)/sizeof(Block));ReadAll(a.fd,a.blocks.data(),end-32,32);
            a.file=io.openFile(a.path.c_str());if(!a.file)throw std::runtime_error("IO system open "+a.path);
            archives.push_back(std::move(a));
        }
        struct Item {uint32_t archive,first,count;};
        std::vector<Item> items;
        for(uint32_t a=0;a<archives.size();++a)for(uint32_t b=0;b<archives[a].blocks.size();b+=64)
            items.push_back({a,b,std::min<uint32_t>(64,uint32_t(archives[a].blocks.size())-b)});
        std::atomic<size_t> next{0};std::atomic<uint64_t> blocks{0},lz4{0},gdeflate{0},realBytes{0},boundaries{0};
        std::mutex failMutex;std::string failure;
        const unsigned threads=std::max(1u,std::thread::hardware_concurrency());
        std::vector<std::thread> pool;
        for(unsigned t=0;t<threads;++t)pool.emplace_back([&]{
            void* queue=io.createQueue(1024,0,"sweep");void* event=io.createEvent(false,false);
            uint64_t signal=0;
            auto ioRead=[&](void* out,uint32_t file,uint64_t offset,uint32_t bytes){
                io.readMemory(queue,out,file,uint32_t(offset),bytes,nullptr,0);
                io.signal(queue,event,&signal,++signal);io.submit(queue);
                if(io.waitAny(&event,1,0xffffffff)!=0)throw std::runtime_error("IO system wait");
            };
            std::vector<uint8_t> stored,native,previous,viaIo;
            try{
                for(;;){
                    const size_t k=next++;if(k>=items.size()||!failure.empty())break;
                    const Item it=items[k];Archive& a=archives[it.archive];
                    bool havePrevious=false;
                    for(uint32_t i=it.first;i<it.first+it.count;++i){
                        if(every>1&&i%every){havePrevious=false;continue;}
                        const Block& b=a.blocks[i];
                        stored.resize(b.storedBytes);native.resize(b.realBytes);viaIo.resize(b.realBytes);
                        ReadAll(a.fd,stored.data(),b.storedBytes,b.storedOffset);
                        if(!NativeDecode(b,stored.data(),native.data()))
                            throw std::runtime_error("native decoder rejects "+a.path+" block "+std::to_string(i));
                        ioRead(viaIo.data(),a.file,b.realOffset,b.realBytes);
                        if(viaIo!=native)throw std::runtime_error("IO system differs: "+a.path+" block "+std::to_string(i));
                        if(havePrevious&&a.blocks[i-1].realOffset+a.blocks[i-1].realBytes==b.realOffset&&previous.size()>=32&&native.size()>=32){
                            uint8_t span[64];ioRead(span,a.file,b.realOffset-32,64);
                            if(std::memcmp(span,previous.data()+previous.size()-32,32)||std::memcmp(span+32,native.data(),32))
                                throw std::runtime_error("IO system differs across "+a.path+" block "+std::to_string(i));
                            ++boundaries;
                        }
                        previous.swap(native);havePrevious=true;
                        ++blocks;realBytes+=b.realBytes;(b.type==3?lz4:gdeflate)++;
                    }
                }
            }catch(const std::exception& e){std::lock_guard l(failMutex);if(failure.empty())failure=e.what();}
        });
        for(auto& t:pool)t.join();
        if(!failure.empty())throw std::runtime_error(failure);
        std::printf("DSAR sweep: %zu archives (%llu raw files skipped), %llu blocks (%llu LZ4, %llu GDeflate), %llu bytes, %llu boundary reads, every %u: 0 differences\n",
            archives.size(),(unsigned long long)raw,(unsigned long long)blocks.load(),(unsigned long long)lz4.load(),(unsigned long long)gdeflate.load(),
            (unsigned long long)realBytes.load(),(unsigned long long)boundaries.load(),every);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"DSAR sweep: %s\n",e.what());return 1;}
}
