// Intact native2006B open_fd/53B descriptor parents; only required lower services controlled.
#include "native_elf.h"
#include "input_file.h"
#include <cstdio>
#include <random>
#include <array>
#include <set>
#include <string>
using namespace tse::boot;
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,(void*)(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy((void*)(p+off),&v,sizeof v);}
alignas(16)std::array<uint8_t,0x200> fd,root;
alignas(16)std::array<uint8_t,0x280> thread;
alignas(16)std::array<uint8_t,0xa0> inode;
alignas(16)std::array<uint8_t,0x200> device;
alignas(16)std::array<uint8_t,0xa0> previousInode;
alignas(16)std::array<uint8_t,0x4000> heap;
const char16_t rootName[]=u"\\Device\\Volume",otherRootName[]=u"\\Device\\Other!";
const char rootUnixName[]="/actual/root/";
uint64_t current=0,nativeGlobals=0;uint32_t error=0;int32_t serverDirectory=77,fixtureErrno=0;
unsigned trial=0,opens=0;uint64_t nextByte=0;
struct Event {std::string name,text;std::vector<uint64_t> args;bool operator==(const Event&)const=default;};
std::vector<Event> events;
void event(const char* n,std::initializer_list<uint64_t> a={},const char* text=""){events.push_back({n,text,a});}
uint64_t allocFd(){event("allocateFd");return trial%31==0?0:(uint64_t)fd.data();}
uint64_t allocMemory(uint64_t bytes){event("allocate",{bytes});if(bytes==32&&trial%29==0)return 0;
 if(nextByte+bytes>heap.size())throw std::runtime_error("file fixture heap range");const auto p=(uint64_t)heap.data()+nextByte;nextByte=(nextByte+bytes+15)&~uint64_t(15);return p;}
uint64_t allocName(uint64_t bytes){event("malloc",{bytes});
 if(trial%41==0)return 0;
 if(trial%29==0)write((uint64_t)root.data(),0xb8,(uint64_t)otherRootName);
 if(nextByte+bytes>heap.size())throw std::runtime_error("file name heap range");const auto p=(uint64_t)heap.data()+nextByte;nextByte=(nextByte+bytes+15)&~uint64_t(15);return p;}
void freeMemory(uint64_t p){event("free",{p});}
void release(uint64_t p){event("release",{p});}
int32_t changeDirectory(int32_t raw){event("chdir",{uint32_t(raw)});return raw==102&&trial%17==0?-1:0;}
int32_t openPhysical(const char* path,uint32_t flags,uint32_t mode){event("open",{flags,mode},path);
 const auto call=opens++;static constexpr std::array<int,8> errors{0,2,20,21,95,6,13,21};fixtureErrno=errors[(trial+call*3)%errors.size()];
 return fixtureErrno? -1: 73;}
uint32_t statMode(){static constexpr uint32_t kinds[]{0x8000,0x4000,0xc000,0x1000,0x6000,0x2000};return kinds[(trial/8)%6]|(trial%5?0600:0400);}
int32_t statPhysical(const char* path,uint64_t output){event("stat",{},path);if(trial%23==0)return -1;
 write(output,0,uint64_t(1001));write(output,8,uint64_t(3001));write(output,0x18,statMode());return 0;}
int32_t fstatPhysical(int32_t raw,uint64_t output){event("fstat",{uint32_t(raw)});write(output,0,uint64_t(1002));write(output,8,uint64_t(3002));write(output,0x18,statMode());return 0;}
int32_t makeDirectory(const char* path,uint32_t mode){event("mkdir",{mode},path);fixtureErrno=trial%3?17:13;return trial%7?-1:0;}
int32_t* errnoPointer(){return &fixtureErrno;}
void reportError(const char* text){event("perror",{uint32_t(fixtureErrno)},text);
 if(trial%7==0){current=trial%2?(uint64_t)thread.data():0;if(nativeGlobals)write(nativeGlobals,0xb8b18,current);}
 fixtureErrno=1024; // Original reads errno before perror; status uses no new errno read.
}
uint64_t duplicateString(const char* text){event("strdup",{},text);const auto bytes=std::strlen(text)+1;
 const auto p=allocName(bytes);if(p)std::memcpy((void*)p,text,bytes);return p;}
uint64_t realPath(const char* path,char* output){if(output)throw std::runtime_error("file realpath output changed");event("realPath",{},path);
 if(trial%11==0)return 0;const auto p=allocMemory(std::strlen(path)+1);std::memcpy((void*)p,path,std::strlen(path)+1);return p;}
uint64_t getDevice(uint64_t dev,int32_t raw){event("device",{dev,uint32_t(raw)});return trial%19? (uint64_t)device.data():0;}
uint64_t allocateInode(uint64_t ops){event("allocateInode",{ops});return trial%43?(uint64_t)inode.data():0;}
uint64_t grabInode(uint64_t object){event("grabInode",{object});return object;}
uint32_t sharing(uint64_t object,uint32_t access,uint32_t share,uint32_t flags,uint32_t options){event("sharing",{object,access,share,flags,options});return trial%13?0:0xc0000043u;}
int32_t truncatePhysical(int32_t raw,uint64_t bytes){event("truncate",{uint32_t(raw),bytes});return 0;}
int32_t advisePhysical(int32_t raw,uint64_t start,uint64_t bytes,int32_t advice){event("advise",{uint32_t(raw),start,bytes,uint32_t(advice)});return 0;}
}
int main(int argc,char** argv)try{
 if(argc!=2)throw std::runtime_error("installed wineserver required");NativeElf image(argv[1]);
 if(image.symbol("open_fd")!=0x2c670||image.symbol("get_unix_fd")!=0x2cf00)throw std::runtime_error("input file source changed");
 const std::vector<uint8_t> original(image.memory+0x2c670,image.memory+0x2ce46),originalDescriptor(image.memory+0x2cf00,image.memory+0x2cf35);
 auto patch=[&](const char* name,auto function){const uint8_t code[]{0xff,0x25,0,0,0,0};const auto p=image.memory+image.symbol(name);const auto a=(uint64_t)function;std::memcpy(p,code,6);std::memcpy(p+6,&a,8);};
 patch("alloc_fd_object",&allocFd);patch("mem_alloc",&allocMemory);patch("release_object",&release);
 patch("get_device",&getDevice);patch("alloc_object",&allocateInode);patch("grab_object",&grabInode);patch("check_sharing",&sharing);
 image.bind("open",&openPhysical);image.bind("fchdir",&changeDirectory);image.bind("stat",&statPhysical);image.bind("fstat",&fstatPhysical);
 image.bind("mkdir",&makeDirectory);image.bind("__errno_location",&errnoPointer);image.bind("free",&freeMemory);image.bind("realpath",&realPath);
 image.bind("strlen",&std::strlen);image.bind("ftruncate",&truncatePhysical);image.bind("posix_fadvise",&advisePhysical);
 image.bind("perror",&reportError);
 image.bind("malloc",&allocName);image.bind("memcpy",&std::memcpy);
 image.bind("strdup",&duplicateString);image.bind("strcat",&std::strcat);
 const std::vector<uint8_t> originalUnixName(image.memory+0x2bfd0,image.memory+0x2c0d8);
 const std::vector<uint8_t> originalInode(image.memory+0x2a980,image.memory+0x2aac8);
 const std::vector<uint8_t> originalNtName(image.memory+0x2abf0,image.memory+0x2ada1),originalMemdup(image.memory+0x3d430,image.memory+0x3d488);
 const std::vector<uint8_t> originalError(image.memory+0x2fb40,image.memory+0x2fef6),originalCold(image.memory+0x16a5b,image.memory+0x16a90);
 auto native=(uint64_t(*)(uint64_t,const char*,uint64_t,uint64_t,uint32_t,uint64_t,uint32_t,uint32_t,uint32_t))(image.memory+0x2c670);
 const auto base=(uint64_t)image.memory;InputFileState state{current,error,serverDirectory};InputFileServices v;
 v.allocateFd=allocFd;v.allocateMemory=allocMemory;v.releaseObject=release;v.freeMemory=freeMemory;v.changeDirectory=changeDirectory;
 v.allocateName=allocName;
 v.duplicateString=duplicateString;
 v.open=openPhysical;v.makeDirectory=makeDirectory;v.errorNumber=[](){return fixtureErrno;};v.reportError=reportError;v.fileError=[&]{setInputFileError(state,v);};
 v.stat=[](const char* path,InputFileStat& s){std::array<uint8_t,144> b;const auto rc=statPhysical(path,(uint64_t)b.data());if(!rc)s={read<uint64_t>((uint64_t)b.data()),read<uint64_t>((uint64_t)b.data(),8),read<uint32_t>((uint64_t)b.data(),0x18)};return rc;};
 v.descriptorStat=[](int32_t raw,InputFileStat& s){std::array<uint8_t,144> b;const auto rc=fstatPhysical(raw,(uint64_t)b.data());if(!rc)s={read<uint64_t>((uint64_t)b.data()),read<uint64_t>((uint64_t)b.data(),8),read<uint32_t>((uint64_t)b.data(),0x18)};return rc;};
 v.duplicateNtName=[&](uint64_t root,InputUnicodeString name,uint32_t& bytes){return duplicateInputFileNtName(root,name,bytes,state,v);};
 InputFileInodeServices inodeServices{base+0xb3c60,getDevice,allocateInode,release,grabInode};
 v.duplicateFdName=[&](uint64_t root,const char* path){return duplicateInputFileName(root,path,v);};v.realPath=[](const char* path){return realPath(path,nullptr);};v.getInode=[&](uint64_t dev,uint64_t key,int32_t raw){return inputFileInode(dev,key,raw,inodeServices);};v.checkSharing=sharing;
 v.truncate=[](int32_t raw,uint64_t n){truncatePhysical(raw,n);};v.advise=[](int32_t raw,uint64_t a,uint64_t b,int32_t c){advisePhysical(raw,a,b,c);};
 std::mt19937_64 rng(0x2c6702cf00ULL);uint64_t checks=0,success=0,sharingCalls=0,inodeCalls=0,rootCalls=0,readErrors=0;
 const std::array<uint32_t,18> options{0,0x60,1,0x40,0x1000,0x1001,4,0x800,0x804,0x41,0x1004,0x1040,0x1008,0x1020,0x20,0x2000,0x4000,0x100004};
 const std::array<uint32_t,8> access{1,0x10001,2,0x80,0x10016,0x16,0x89,0x10000};
 const std::array<uint32_t,6> flags{0,0x40,0x80,0x200,0x240,0x280};
 const char16_t nt[]=u"C:\\windows\\system32\\l_intl.nls";
 for(trial=0;trial<18000;++trial){
  for(auto& b:fd)b=uint8_t(rng());for(auto& b:root)b=uint8_t(rng());for(auto& b:thread)b=uint8_t(rng());for(auto& b:inode)b=uint8_t(rng());for(auto& b:device)b=uint8_t(rng());for(auto& b:heap)b=uint8_t(rng());
  write((uint64_t)fd.data(),0x58,uint64_t(0));write((uint64_t)fd.data(),0x70,uint64_t(0));write((uint64_t)fd.data(),0xc4,int32_t(-1));
  write((uint64_t)root.data(),0xc4,trial%7?int32_t(102):int32_t(-1));write((uint64_t)root.data(),0xc8,uint32_t(0xc0000123));
  write((uint64_t)root.data(),0xb8,(uint64_t)rootName);write((uint64_t)root.data(),0xc0,uint32_t(sizeof rootName-2));
  write((uint64_t)root.data(),0xb0,(uint64_t)rootUnixName);
  write((uint64_t)inode.data(),0x58,(uint64_t)device.data());write((uint64_t)inode.data(),0x68,std::array<uint64_t,2>{(uint64_t)inode.data()+0x68,(uint64_t)inode.data()+0x68});
  write((uint64_t)device.data(),0x60,uint32_t(trial%3));
  for(unsigned i=0;i<17;++i){const auto head=(uint64_t)device.data()+0x68+i*16;write(head,0,std::array<uint64_t,2>{head,head});}
  const auto beforeFd=fd,beforeRoot=root;const auto beforeThread=thread;const auto beforeInode=inode;const auto beforeDevice=device;const auto beforeHeap=heap;
  const auto beforeError=uint32_t(rng());const auto beforeCurrent=trial%3?(uint64_t)thread.data():0;
  const auto thisRoot=trial%4?(uint64_t)root.data():0;uint32_t mode=0600;
  const auto path=trial%37?"/actual/l_intl.nls":"/actual/missing/";
  const auto thisAccess=access[(trial/3)%access.size()],thisOptions=options[(trial/7)%options.size()],thisFlags=flags[(trial/11)%flags.size()];
  current=beforeCurrent;error=beforeError;events.clear();nextByte=0;opens=0;fixtureErrno=0;
  write(base+0xb8b18,0,current);write(base+0xb8b10,0,error);write(base+0xb7adc,0,serverDirectory);
  nativeGlobals=base;const auto expected=native(thisRoot,path,(uint64_t)nt,sizeof nt,thisFlags,(uint64_t)&mode,thisAccess,trial%8,thisOptions);nativeGlobals=0;
  error=read<uint32_t>(base+0xb8b10);current=read<uint64_t>(base+0xb8b18);
  const auto expectedFd=fd;const auto expectedRoot=root;const auto expectedThread=thread;const auto expectedInode=inode;const auto expectedDevice=device;const auto expectedHeap=heap;
  const auto expectedError=error;const auto expectedCurrent=current;const auto expectedMode=mode;const auto expectedNext=nextByte;const auto expectedEvents=events;
  for(const auto& e:events){sharingCalls+=e.name=="sharing";inodeCalls+=e.name=="device";rootCalls+=e.name=="chdir";}
  success+=expected!=0;
  fd=beforeFd;root=beforeRoot;thread=beforeThread;inode=beforeInode;device=beforeDevice;heap=beforeHeap;mode=0600;current=beforeCurrent;error=beforeError;events.clear();nextByte=0;opens=0;fixtureErrno=0;
  const InputIntlOpenRequest request{thisRoot,path,{(uint64_t)nt,sizeof nt},thisFlags,mode,thisAccess,trial%8,thisOptions};
  const auto result=openInputFile(request,state,v);
  auto check=[&](bool ok,const char* label){++checks;if(!ok){std::fprintf(stderr,"trial%u %s flags%x access%x options%x\n",trial,label,thisFlags,thisAccess,thisOptions);
   auto dump=[](const char* prefix,const auto& es){for(const auto& e:es){std::fprintf(stderr,"%s%s %s",prefix,e.name.c_str(),e.text.c_str());for(auto a:e.args)std::fprintf(stderr," %llx",(unsigned long long)a);std::fprintf(stderr,"\n");}};
   dump("native",expectedEvents);dump("port",events);throw std::runtime_error("input file whole-parent mismatch");}};
  check(result==expected,"result");check(fd==expectedFd&&root==expectedRoot&&thread==expectedThread&&inode==expectedInode&&device==expectedDevice&&heap==expectedHeap,"whole storage");
  check(error==expectedError&&current==expectedCurrent&&mode==expectedMode&&nextByte==expectedNext,"globals/mode/allocation");check(events==expectedEvents,"call order/arguments/ownership");
  if(trial%5==0){
   write((uint64_t)fd.data(),0xc4,trial%2?int32_t(73):int32_t(-1));write((uint64_t)fd.data(),0xc8,uint32_t(rng()));
   const auto before=thread;const auto beforeE=error;write(base+0xb8b10,0,error);write(base+0xb8b18,0,current);
   const auto raw=((int32_t(*)(uint64_t))(image.memory+0x2cf00))((uint64_t)fd.data());const auto exeThread=thread;const auto exeError=read<uint32_t>(base+0xb8b10);
   thread=before;error=beforeE;const auto actual=inputFileDescriptor((uint64_t)fd.data(),state);check(actual==raw&&thread==exeThread&&error==exeError,"descriptor parent");readErrors+=raw==-1;
  }
 }
 // Retain all opening inputs, add the actual error child with cold-provider state mutations.
 uint64_t errorRoots=0,coldRoots=0;
 for(trial=0;trial<6000;++trial){
  for(auto& b:thread)b=uint8_t(rng());const auto before=thread;const auto beforeE=uint32_t(rng());const auto beforeC=trial%3?(uint64_t)thread.data():0;
  const auto number=trial<512?int32_t(trial)-128:int32_t(rng());fixtureErrno=number;current=beforeC;error=beforeE;events.clear();
  write(base+0xb8b18,0,current);write(base+0xb8b10,0,error);nativeGlobals=base;((void(*)())(image.memory+0x2fb40))();nativeGlobals=0;
  const auto expectedThread=thread;const auto expectedEvents=events;const auto expectedE=read<uint32_t>(base+0xb8b10);const auto expectedC=read<uint64_t>(base+0xb8b18);const auto expectedErrno=fixtureErrno;
  coldRoots+=!events.empty();++errorRoots;thread=before;fixtureErrno=number;current=beforeC;error=beforeE;events.clear();setInputFileError(state,v);
  ++checks;if(thread!=expectedThread||error!=expectedE||current!=expectedC||fixtureErrno!=expectedErrno||events!=expectedEvents)throw std::runtime_error("file error whole-child mismatch");
 }
 uint64_t nameRoots=0,nameFailures=0,nameAliases=0;
 const std::array<std::u16string,8> names{u"",u".",u".\\child",u"\\child",u"child",u".child",u".\\",u"..\\child"};
 for(trial=0;trial<12000;++trial){
  for(auto& b:root)b=uint8_t(rng());for(auto& b:thread)b=uint8_t(rng());for(auto& b:heap)b=uint8_t(rng());
  const auto prefixBytes=trial%7?uint32_t(sizeof rootName-2):0;write((uint64_t)root.data(),0xb8,(uint64_t)rootName);write((uint64_t)root.data(),0xc0,prefixBytes);
  const auto beforeRoot=root;const auto beforeThread=thread;const auto beforeHeap=heap;
  const auto number=uint32_t(rng());const auto beforeC=trial%3?(uint64_t)thread.data():0;const auto rootObject=trial%4?(uint64_t)root.data():0;
  const auto& text=names[(trial/3)%names.size()];const auto input=(uint64_t)text.data();const auto bytes=uint32_t(text.size()*2);
  uint32_t output=number;const auto outPointer=trial%5?(uint64_t)&output:(uint64_t)root.data()+0xc0;nameAliases+=trial%5==0;
  fixtureErrno=0;current=beforeC;error=number;events.clear();nextByte=0;write(base+0xb8b18,0,current);write(base+0xb8b10,0,error);
  const auto expected=((uint64_t(*)(uint64_t,uint64_t,uint32_t,uint64_t))(image.memory+0x2abf0))(rootObject,input,bytes,outPointer);
  const auto expectedRoot=root;const auto expectedThread=thread;const auto expectedHeap=heap;const auto expectedEvents=events;const auto expectedOut=output;const auto expectedNext=nextByte;const auto expectedE=read<uint32_t>(base+0xb8b10);
  ++nameRoots;nameFailures+=expected==0;root=beforeRoot;thread=beforeThread;heap=beforeHeap;current=beforeC;error=number;events.clear();nextByte=0;output=number;
  const auto result=duplicateInputFileNtName(rootObject,{input,bytes},*reinterpret_cast<uint32_t*>(outPointer),state,v);
  ++checks;if(result!=expected||root!=expectedRoot||thread!=expectedThread||heap!=expectedHeap||events!=expectedEvents||output!=expectedOut||nextByte!=expectedNext||error!=expectedE)throw std::runtime_error("file NT name whole-child mismatch");
 }
 uint64_t unixRoots=0,unixFailures=0;const std::array<const char*,9> unixNames{"",".","./child","/child","child",".child","./","../child","//child"};
 const std::array<const char*,4> prefixes{nullptr,"",rootUnixName,"/actual/root"};
 for(trial=0;trial<10000;++trial){
  for(auto& b:root)b=uint8_t(rng());for(auto& b:heap)b=uint8_t(rng());write((uint64_t)root.data(),0xb0,(uint64_t)prefixes[(trial/5)%prefixes.size()]);
  const auto beforeRoot=root;const auto beforeHeap=heap;const auto object=trial%4?(uint64_t)root.data():0;const auto name=unixNames[(trial/3)%unixNames.size()];events.clear();nextByte=0;
  const auto expected=((uint64_t(*)(uint64_t,const char*))(image.memory+0x2bfd0))(object,name);
  const auto expectedRoot=root;const auto expectedHeap=heap;const auto expectedEvents=events;const auto expectedNext=nextByte;
  ++unixRoots;unixFailures+=expected==0;root=beforeRoot;heap=beforeHeap;events.clear();nextByte=0;
  const auto result=duplicateInputFileName(object,name,v);
  ++checks;if(result!=expected||root!=expectedRoot||heap!=expectedHeap||events!=expectedEvents||nextByte!=expectedNext)throw std::runtime_error("file UNIX name whole-child mismatch");
 }
 uint64_t inodeRoots=0,inodeHits=0,inodeFails=0;
 for(trial=0;trial<16000;++trial){
  for(auto& b:device)b=uint8_t(rng());for(auto& b:inode)b=uint8_t(rng());for(auto& b:previousInode)b=uint8_t(rng());
  for(unsigned i=0;i<17;++i){const auto head=(uint64_t)device.data()+0x68+i*16;write(head,0,std::array<uint64_t,2>{head,head});}
  const auto key=uint64_t(rng()),dev=uint64_t(rng());const auto raw=trial%7?int32_t(73):int32_t(-1);
  if(trial%3){const auto head=(uint64_t)device.data()+0x68+(key%17)*16,old=(uint64_t)previousInode.data();
   write(old,0x48,std::array<uint64_t,2>{head,head});write(old,0x60,trial%2?key:key+17);write(head,0,std::array<uint64_t,2>{old+0x48,old+0x48});}
  const auto beforeDevice=device;const auto beforeInode=inode;const auto beforeOld=previousInode;events.clear();
  const auto expected=((uint64_t(*)(uint64_t,uint64_t,int32_t))(image.memory+0x2a980))(dev,key,raw);
  const auto expectedDevice=device;const auto expectedInode=inode;const auto expectedOld=previousInode;const auto expectedEvents=events;
  ++inodeRoots;inodeHits+=expected==(uint64_t)previousInode.data();inodeFails+=expected==0;
  device=beforeDevice;inode=beforeInode;previousInode=beforeOld;events.clear();const auto result=inputFileInode(dev,key,raw,inodeServices);
  ++checks;if(result!=expected||device!=expectedDevice||inode!=expectedInode||previousInode!=expectedOld||events!=expectedEvents)throw std::runtime_error("file inode whole-child mismatch");
 }
 ++checks;if(std::memcmp(image.memory+0x2c670,original.data(),original.size())||std::memcmp(image.memory+0x2cf00,originalDescriptor.data(),originalDescriptor.size())||std::memcmp(image.memory+0x2fb40,originalError.data(),originalError.size())||std::memcmp(image.memory+0x16a5b,originalCold.data(),originalCold.size())||std::memcmp(image.memory+0x2abf0,originalNtName.data(),originalNtName.size())||std::memcmp(image.memory+0x3d430,originalMemdup.data(),originalMemdup.size())||std::memcmp(image.memory+0x2bfd0,originalUnixName.data(),originalUnixName.size())||std::memcmp(image.memory+0x2a980,originalInode.data(),originalInode.size()))throw std::runtime_error("file original parents modified");
 if(!success||!sharingCalls||!inodeCalls||!rootCalls||!readErrors)throw std::runtime_error("file parent path coverage missing");
 std::printf("input_file:18000 intact2006B roots+%llu error+%llu NT+%llu UNIX+%llu inode/%llu whole-state-order-ownership checks0;success%llu/deviceCalls%llu/sharing%llu/chdir%llu/descriptorErrors%llu/coldErrors%llu/nameFail%llu/nameAliases%llu/unixFail%llu/inodeHit%llu/inodeFail%llu;physical/device services controlled,no runtime FD claim\n",(unsigned long long)errorRoots,(unsigned long long)nameRoots,(unsigned long long)unixRoots,(unsigned long long)inodeRoots,(unsigned long long)checks,(unsigned long long)success,(unsigned long long)inodeCalls,(unsigned long long)sharingCalls,(unsigned long long)rootCalls,(unsigned long long)readErrors,(unsigned long long)coldRoots,(unsigned long long)nameFailures,(unsigned long long)nameAliases,(unsigned long long)unixFailures,(unsigned long long)inodeHits,(unsigned long long)inodeFails);return 0;
}catch(const std::exception& e){std::fprintf(stderr,"input_file:%s\n",e.what());return 2;}
