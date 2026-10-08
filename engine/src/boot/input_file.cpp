#include "input_file.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(F& f,const char* name,A&&... a){
    if(!f)throw std::logic_error(name);return f(std::forward<A>(a)...);
}
void error(InputFileState& s,uint32_t e){s.error=e;if(s.currentThread)write(s.currentThread,0x170,e);}
}
int32_t inputFileDescriptor(uint64_t object,InputFileState& s){
    auto result=read<int32_t>(object,0xc4);
    if(result==-1){error(s,read<uint32_t>(object,0xc8));result=read<int32_t>(object,0xc4);}
    return result;
}
void setInputFileError(InputFileState& s,InputFileServices& v){
    // Complete native2fb40/16a5b, switch table93fc4 and its literal status writes.
    const auto number=call(v.errorNumber,"input file actual errno required");uint32_t status;
    switch(number){
    case 1:case 3:case 13:case 30:status=0xc0000022;break;
    case 2:status=0xc000000f;break;
    case 5:status=0xc0000005;break;
    case 6:case 19:status=0xc000000e;break;
    case 9:status=0xc0000008;break;
    case 11:case 26:status=0xc0000043;break;
    case 16:status=0xc0000054;break;
    case 17:status=0xc0000035;break;
    case 18:status=0xc00000d4;break;
    case 20:status=0xc0000103;break;
    case 21:status=0xc00000ba;break;
    case 22:case 75:status=0xc000000d;break;
    case 23:case 24:status=0xc000011f;break;
    case 27:status=0xc0000040;break;
    case 28:status=0xc000007f;break;
    case 29:status=0xc00000af;break;
    case 39:status=0xc0000101;break;
    case 40:status=0xc0000280;break;
    default:call(v.reportError,"input file native perror provider required","wineserver: file_set_error() can't map error");status=0xc0000001;break;
    }
    error(s,status);
}
uint64_t duplicateInputFileNtName(uint64_t root,InputUnicodeString name,uint32_t& outputBytes,
                                   InputFileState& s,InputFileServices& v){
    // Complete native2abf0, including unpatched memdup3d430 on rootless names.
    if(!root){
        outputBytes=name.bytes;if(!name.bytes)return 0;
        const auto output=call(v.allocateName,"input file physical name heap required",uint64_t(name.bytes));
        if(!output){error(s,0xc0000017);return 0;}
        std::memcpy(reinterpret_cast<void*>(output),reinterpret_cast<void*>(name.data),name.bytes);return output;
    }
    const auto prefixBytes=read<uint32_t>(root,0xc0);if(!prefixBytes)return 0;
    auto bytes=name.bytes;auto source=name.data;uint16_t first=0;bool stripDot=false;
    if(bytes){first=read<uint16_t>(source);if(first=='.'){
        if(bytes==2)bytes=0;
        else if(read<uint16_t>(source,2)=='\\'){bytes-=2;source+=2;stripDot=true;}
    }}
    const auto size=uint64_t(uint32_t(prefixBytes+bytes))+2u;
    const auto output=call(v.allocateName,"input file physical name heap required",size);if(!output)return 0;
    std::memcpy(reinterpret_cast<void*>(output),reinterpret_cast<void*>(read<uint64_t>(root,0xb8)),prefixBytes);
    auto end=output+prefixBytes;
    if(bytes){
        if(stripDot)first=read<uint16_t>(name.data,2); // native rereads after the prefix copy
        if(first!='\\'&&read<uint16_t>(end-2)!='\\'){write(end,0,uint16_t('\\'));end+=2;}
        std::memcpy(reinterpret_cast<void*>(end),reinterpret_cast<void*>(source),bytes);end+=bytes;
    }
    outputBytes=uint32_t(end-output);return output;
}
uint64_t duplicateInputFileName(uint64_t root,const char* path,InputFileServices& v){
    // Complete native2bfd0: cached root name, one-dot policy, authored slash insertion.
    if(!root)return call(v.duplicateString,"input file physical strdup required",path);
    const auto base=read<uint64_t>(root,0xb0);if(!base)return 0;
    const auto prefix=reinterpret_cast<const char*>(base);const auto bytes=std::strlen(prefix);
    if(path[0]=='.'&&(!path[1]||path[1]=='/'))++path;
    const auto output=call(v.allocateName,"input file physical name heap required",uint64_t(bytes+std::strlen(path)+2));
    if(!output)return 0;
    auto p=reinterpret_cast<char*>(output);std::memcpy(p,prefix,bytes+1);
    if(*path&&*path!='/'){p[bytes]='/';p[bytes+1]=0;}
    std::strcat(p,path);return output;
}
uint64_t inputFileInode(uint64_t dev,uint64_t key,int32_t fd,InputFileInodeServices& v){
    // Complete native2a980: key modulo17, actual per-device intrusive cache/ref ownership.
    const auto device=call(v.getDevice,"input file native device producer required",dev,fd);if(!device)return 0;
    const auto head=device+0x68+(key%17u)*16;
    for(auto link=read<uint64_t>(head);link!=head;link=read<uint64_t>(link)){
        const auto inode=link-0x48;
        if(read<uint64_t>(inode,0x60)==key){
            call(v.releaseObject,"input file device reference release required",device);
            return call(v.grabObject,"input file inode reference acquisition required",inode);
        }
    }
    if(!v.inodeOps)throw std::logic_error("input file canonical inode metadata required");
    const auto inode=call(v.allocateObject,"input file canonical inode allocator required",v.inodeOps);
    if(!inode){call(v.releaseObject,"input file device reference release required",device);return 0;}
    write(inode,0x58,device);write(inode,0x60,key);
    for(unsigned off:{0x68,0x78,0x88})write(inode,off,std::array<uint64_t,2>{inode+off,inode+off});
    const auto next=read<uint64_t>(head);write(inode,0x48,std::array<uint64_t,2>{next,head});write(next,8,inode+0x48);write(head,0,inode+0x48);
    return inode;
}
uint64_t inputFileDevice(uint64_t dev,int32_t fd,InputFileDeviceState& s,InputFileDeviceServices& v){
    // Complete native2a780: device modulo7, lazy linker heads and17 inode buckets.
    auto& list=s.hashes[dev%7u];const auto head=reinterpret_cast<uint64_t>(list.data());
    if(!list[0])list={head,head};
    for(auto link=list[0];link!=head;link=read<uint64_t>(link)){
        const auto object=link-0x48;
        if(read<uint64_t>(object,0x58)==dev)return call(v.grabObject,"input file device reference acquisition required",object);
    }
    if(fd==-1)return 0;
    if(!v.deviceOps)throw std::logic_error("input file canonical device metadata required");
    const auto object=call(v.allocateObject,"input file canonical device allocator required",v.deviceOps);if(!object)return 0;
    write(object,0x58,dev);
    const auto major=uint32_t((dev>>8)&0xfffu)|(uint32_t(dev>>32)&0xfffff000u);
    uint32_t removable=1;
    if(major!=2){
        int64_t type;
        removable=call(v.fileSystemType,"input file actual filesystem type provider required",fd,type)!=-1&&
            (type==0x9660||type==0x9fa1||type==0x15013346);
    }
    write(object,0x60,removable);
    for(unsigned off=0x68;off<0x178;off+=16)write(object,off,std::array<uint64_t,2>{object+off,object+off});
    const auto next=list[0];write(object,0x48,std::array<uint64_t,2>{next,head});write(next,8,object+0x48);list[0]=object+0x48;
    return object;
}
uint64_t openInputFile(const InputIntlOpenRequest& r,InputFileState& s,InputFileServices& v){
    const auto optionDelete=r.options&0x1000u,optionDirectory=r.options&1u;
    if((optionDelete&&!(r.access&0x10000u))||(optionDirectory&&(r.flags&0x200u))){error(s,0xc000000d);return 0;}
    const auto fd=call(v.allocateFd,"input file canonical FD allocator required");if(!fd)return 0;
    write(fd,0xa4,r.options);
    auto closed=call(v.allocateMemory,"input file closed-FD heap required",uint64_t(32));
    if(!closed){call(v.releaseObject,"input file object release required",fd);return 0;}
    int32_t rootFd=-1;
    auto cleanup=[&](bool restore=true){
        call(v.releaseObject,"input file object release required",fd);
        call(v.freeMemory,"input file heap release required",closed);
        if(restore&&rootFd!=-1)call(v.changeDirectory,"input file actual directory provider required",s.serverDirectoryFd);
        return uint64_t(0);
    };
    if(r.root){
        rootFd=read<int32_t>(r.root,0xc4);
        if(rootFd==-1){error(s,read<uint32_t>(r.root,0xc8));rootFd=read<int32_t>(r.root,0xc4);if(rootFd==-1)return cleanup(false);}
        if(call(v.changeDirectory,"input file actual directory provider required",rootFd)==-1){
            call(v.fileError,"input file errno/status provider required");return cleanup(false);
        }
    }
    uint32_t flags=r.flags;
    const auto writeAccess=r.access&0x116u;
    auto physicalFlags=[&](uint32_t value){value&=~0x200u;if(writeAccess){const auto both=value|2u;value|=1u;if(r.access&0x89u)value=both;}return value;};
    const bool createdDirectory=optionDirectory&&(flags&0x40u);
    if(createdDirectory){
        if(call(v.makeDirectory,"input file actual mkdir provider required",r.path,r.mode)==-1){
            if(call(v.errorNumber,"input file actual errno required")!=17||(flags&0x80u)){
                call(v.fileError,"input file errno/status provider required");return cleanup();
            }
        }
        flags&=~0x2c0u;
    }
    auto raw=call(v.open,"input file actual open provider required",r.path,optionDirectory?flags:physicalFlags(flags),r.mode);write(fd,0xc4,raw);
    InputFileStat info;
    bool haveInfo=false,allowMissingSocket=false;
    if(raw==-1){
        auto err=call(v.errorNumber,"input file actual errno required");
        if(err==21){
            if((flags&0x40u)||writeAccess){
                raw=call(v.open,"input file actual open provider required",r.path,flags&~0x2c0u,r.mode);write(fd,0xc4,raw);
                err=call(v.errorNumber,"input file actual errno required");
            }else{
                if(optionDirectory||err!=20){call(v.fileError,"input file errno/status provider required");return cleanup();}
            }
        }
        if(err==95||err==6){
            if(call(v.stat,"input file actual stat provider required",r.path,info)==0){
                haveInfo=true;allowMissingSocket=(info.mode&0xf000u)==0xc000u&&optionDelete;
            }
        }
        if(raw==-1&&!allowMissingSocket){
            err=call(v.errorNumber,"input file actual errno required");
            if(err==2||(!optionDirectory&&err==20)){
                const auto length=std::strlen(r.path);
                if(r.path[length-1]=='/'){error(s,0xc0000033);return cleanup();}
            }
            call(v.fileError,"input file errno/status provider required");return cleanup();
        }
    }
    auto& ntBytes=*reinterpret_cast<uint32_t*>(fd+0xc0);
    const auto nt=call(v.duplicateNtName,"input file native NT name producer required",r.root,r.ntName,ntBytes);
    write(fd,0xb0,uint64_t(0));write(fd,0xb8,nt);
    const auto name=call(v.duplicateFdName,"input file native FD name producer required",r.root,r.path);
    if(name){write(fd,0xb0,call(v.realPath,"input file actual realpath required",reinterpret_cast<const char*>(name)));call(v.freeMemory,"input file heap release required",name);}
    write(closed,0x14,uint32_t(0));write(closed,0x10,read<int32_t>(fd,0xc4));write(closed,0x18,read<uint64_t>(fd,0xb0));
    raw=read<int32_t>(fd,0xc4);
    if(raw!=-1){
        if(call(v.descriptorStat,"input file actual fstat provider required",raw,info)!=0)
            throw std::logic_error("input file native failed-fstat stack data uncovered");
        haveInfo=true;
    }
    if(!haveInfo)throw std::logic_error("input file native uninitialized stat data uncovered");
    r.mode=info.mode;
    const auto type=info.mode&0xf000u;
    if(type==0x8000u||(info.mode&0x7000u)==0x4000u){
        const auto inode=call(v.getInode,"input file native inode producer required",info.device,info.inode,raw);
        if(!inode)return cleanup();
        const auto extra=call(v.duplicateFdName,"input file native FD name producer required",r.root,r.path);
        if(extra){write(fd,0xb0,call(v.realPath,"input file actual realpath required",reinterpret_cast<const char*>(extra)));call(v.freeMemory,"input file heap release required",extra);}
        write(closed,0x10,read<int32_t>(fd,0xc4));write(closed,0x14,uint32_t(0));write(closed,0x18,read<uint64_t>(fd,0xb0));
        write(fd,0x58,inode);write(fd,0x70,closed);
        const auto device=read<uint64_t>(inode,0x58);auto bits=read<uint8_t>(fd,0xcc)&0xfeu;
        bits|=read<uint32_t>(device,0x60)==0;write(fd,0xcc,uint8_t(bits));
        const auto head=inode+0x68,next=read<uint64_t>(head);write(fd,0x60,std::array<uint64_t,2>{next,head});write(next,8,fd+0x60);write(head,0,fd+0x60);
        if(optionDirectory){
            if(type!=0x4000u){error(s,0xc0000103);closed=0;return cleanup();}
            if(r.options&0x40u){error(s,0xc00000ba);closed=0;return cleanup();}
        }else if((r.options&0x40u)&&type==0x4000u){error(s,0xc00000ba);closed=0;return cleanup();}
        const auto shared=call(v.checkSharing,"input file native sharing provider required",fd,r.access,r.sharing,flags,r.options);
        if(shared){error(s,shared);closed=0;return cleanup();}
        if(optionDelete&&!(info.mode&0x92u)&&!(flags&0x40u)){error(s,0xc0000121);closed=0;return cleanup();}
        write(read<uint64_t>(fd,0x70),0x14,(r.options>>12)&1u);
        if(flags&0x200u){
            if(type==0x4000u){error(s,0xc0000035);closed=0;return cleanup();}
            call(v.truncate,"input file actual truncate provider required",read<int32_t>(fd,0xc4),uint64_t(0));
        }
    }else{
        if(optionDelete){error(s,0xc000000d);return cleanup();}
        call(v.freeMemory,"input file heap release required",closed);write(fd,0xcc,uint8_t(read<uint8_t>(fd,0xcc)|1u));
    }
    const auto advice=r.options&0x804u;
    if(advice==4u)call(v.advise,"input file actual fadvise provider required",read<int32_t>(fd,0xc4),uint64_t(0),uint64_t(0),int32_t(2));
    else if(advice==0x800u)call(v.advise,"input file actual fadvise provider required",read<int32_t>(fd,0xc4),uint64_t(0),uint64_t(0),int32_t(1));
    if(rootFd!=-1)call(v.changeDirectory,"input file actual directory provider required",s.serverDirectoryFd);
    return fd;
}
}
