// 1. The original 31f35e0 and 2a6ded0 on this machine's processor answers (msm2_host_cpu: Proton ntdll's records,
//    checked byte for byte against GE-Proton 11-3's GetLogicalProcessorInformationEx) against msm2::jobs.
// 2. Msm2Jobs on real threads: scheduler startup over the user's settings, worker threads (priorities, MXCSR,
//    TLS), and many jobs with items, dependencies and parents submitted from the main thread and waited for with
//    help. Scheduling across threads is not deterministic in the original either; the checks are the invariants
//    MSM2's scheduler guarantees: every item runs exactly once, a job runs only after its dependency completed,
//    a parent completes only after its children, and the idle wait leaves every worker caught up.
#include "msm2_jobs.h"
#include "msm2_actor_heaps.h"
#include "msm2_actor_scratch.h"
#include "msm2_host_cpu.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2_threads.h"
#include "msm2/installed_image.h"
#include "pe.h"
#include <atomic>
#include <cpuid.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <asm/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>
#include <xmmintrin.h>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T> void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0;
void Require(bool v,const std::string& r){++checks;if(!v)throw std::runtime_error(r);}
uint64_t rng=0x4a6f62546872656eull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
MSABI int NGlpi(uint32_t relation,void* buffer,uint32_t* length){return tse::HostProcessorInformation(relation,buffer,*length);}
MSABI uint32_t NConcurrency(){return tse::HostProcessorCount();}
MSABI void NLog(void*,const char*,const char*,uint64_t){}
void* loggerVtable[16];struct {void** vtable;} logger;
struct HostTopology final : msm2::jobs::TopologyServices {
    bool ProcessorInformation(uint32_t r,void* b,uint32_t& l) override {return tse::HostProcessorInformation(r,b,l);}
    void Cpuid(uint32_t leaf,uint32_t sub,uint32_t r[4]) override {__cpuid_count(leaf,sub,r[0],r[1],r[2],r[3]);}
    uint32_t HardwareConcurrency() override {return tse::HostProcessorCount();}
    void Log(uint32_t,int32_t) override {}
    void MissingCpuFeature(uint32_t,bool) override {throw std::runtime_error("missing CPU feature");}
};
int Niceness(long tid){
    std::ifstream f("/proc/self/task/"+std::to_string(tid)+"/stat");std::string s;std::getline(f,s);
    std::istringstream in(s.substr(s.rfind(')')+2));std::string field;
    for(int i=0;i<17;++i)in>>field;  // field 19 (nice) after pid and comm
    return std::stoi(field);
}
}  // namespace

int main(){
    try{
        const std::string dir=std::string(std::getenv("HOME"))+"/Games/MSM2";
        // 1. Original topology on the host answers.
        uint32_t workers=0;
        {
            auto exe=ts::PeImage::load(dir+"/Spider-Man2.exe");
            exe.set_import("kernel32.dll!GetLogicalProcessorInformationEx",reinterpret_cast<void*>(NGlpi));
            exe.set_import("msvcp140.dll!_Thrd_hardware_concurrency",reinterpret_cast<void*>(NConcurrency));
            loggerVtable[9]=reinterpret_cast<void*>(NLog);logger.vtable=loggerVtable;exe.ref<void*>(0xc1c4938)=&logger;
            // __chkstk (31f35e0's 0x20c0-byte frame) reads the TEB's stack limit through gs.
            alignas(16) static uint8_t teb[0x100]{};uint64_t previous=0;
            Require(!syscall(SYS_arch_prctl,ARCH_GET_GS,&previous)&&!syscall(SYS_arch_prctl,ARCH_SET_GS,teb),"original thread TEB");
            msm2::jobs::CpuInfo cpu{};msm2::jobs::Affinity affinity{};msm2::jobs::Scheduler scheduler{};
            std::memcpy(cpu.b,exe.at(msm2::jobs::kCpuInfoRva),sizeof cpu.b);
            std::memcpy(affinity.b,exe.at(msm2::jobs::kAffinityRva),sizeof affinity.b);
            std::memcpy(scheduler.b,exe.at(msm2::jobs::kSchedulerRva),sizeof scheduler.b);
            reinterpret_cast<void(MSABI*)()>(exe.at(0x31f35e0))();
            const uint8_t native=reinterpret_cast<uint8_t(MSABI*)()>(exe.at(0x2a6ded0))();
            Require(!syscall(SYS_arch_prctl,ARCH_SET_GS,previous),"restore gs");
            HostTopology topo;
            msm2::jobs::DetectCpu(cpu,topo);
            msm2::jobs::TopologyState state{cpu,affinity,scheduler,exe.ref<uint32_t>(msm2::jobs::kWorkerOverrideRva)};
            Require(native==msm2::jobs::InitializeTopology(state,topo),"2a6ded0 result");
            Require(!std::memcmp(cpu.b,exe.at(msm2::jobs::kCpuInfoRva),sizeof cpu.b),"31f35e0 image on this host");
            Require(!std::memcmp(affinity.b,exe.at(msm2::jobs::kAffinityRva),sizeof affinity.b),"2a6ded0 affinity on this host");
            Require(!std::memcmp(scheduler.b,exe.at(msm2::jobs::kSchedulerRva),sizeof scheduler.b),"2a6ded0 scheduler globals on this host");
            workers=Read<uint32_t>(scheduler.b,0);
            std::printf("host topology: %u logical, %u cores, %u L3, SMT %u, hybrid %u, mode %d, %u workers per queue, masks %x/%x/%x\n",
                Read<uint32_t>(cpu.b,8),Read<uint32_t>(cpu.b,0xc),Read<uint32_t>(cpu.b,0x1c),cpu.b[0x19],cpu.b[0x18],
                Read<int32_t>(scheduler.b,0x2c),workers,Read<uint32_t>(scheduler.b,0x20),Read<uint32_t>(scheduler.b,0x18),
                Read<uint32_t>(affinity.b,0x10));
        }
        // 2. The Game's job system on real threads.
        tse::Msm2SettingsHost host(dir);
        Require(host.initializeSettings(),"settings");
        tse::Msm2ActorHeaps heaps(host);
        Require(heaps.initialize(),"InitAllocator");
        host.registerMainThread();
        tse::Msm2ActorScratch scratch(host,heaps);
        Require(scratch.initialize(),"scratch");
        tse::Msm2Threads threads(host);
        threads.registerMain();
        // Physics.SingleThreadedInZonePlaceLoads / SingleThreadedInModelPlaceLoads / PhysicsEnable: the type's
        // Reset 2feae10 values (the settings host does not hold the Physics container; the Game must).
        const uint8_t zone=1,model=1,physics=1;
        tse::Msm2Jobs jobs(host,heaps,scratch,threads,{zone,model,physics});
        tse::DetectHostCpu(host);
        Require(jobs.initializeTopology(),"2a6ded0");
        Require(Read<uint32_t>(jobs.scheduler().b,0)==workers,"Game worker count");
        Require(jobs.initializeScheduler(),"2a6cef0");
        const uint32_t capacity=Read<uint32_t>(host.settings().engine().b,0x98);
        std::printf("Engine.JobBatchMax %u, ThreadScratchSafety %u\n",capacity,host.settings().memory().b[0x2a]);
        // Priorities as wineserver applies them: main HIGHEST (3083be0(6)), queue 0 NORMAL, queue 1 ABOVE_NORMAL.
        rlimit limit;getrlimit(RLIMIT_NICE,&limit);
        if(limit.rlim_max==31){
            Require(Niceness(syscall(SYS_gettid))==-4,"main thread niceness");
        }
        // Jobs: function rva 0x10 (a body registered for this test).
        constexpr uint32_t kRva=0x10;
        const uint64_t base=host.image().imageBase();
        struct Record {std::vector<std::atomic<int>> runs;uint64_t dependency=0;std::atomic<int> started{0};};
        std::vector<std::unique_ptr<Record>> records;
        std::mutex failuresMutex;std::vector<std::string> failures;
        std::atomic<int> workerRuns{0},mainRuns{0};std::set<long> workerTids;std::mutex tidMutex;
        auto& sched=jobs.scheduler();
        jobs.registerJob(kRva,[&](uint8_t* job,void*,uint32_t,uint32_t worker) {
            Record& r=*records[Read<uint64_t>(job,0x30)];
            if(r.dependency&&!msm2::jobs::IsComplete(sched,r.dependency)) {
                std::lock_guard lock(failuresMutex);failures.push_back("ran before its dependency");
            }
            if(worker<workers) {
                ++workerRuns;
                if((_mm_getcsr()&0x8040)!=0x8040){std::lock_guard lock(failuresMutex);failures.push_back("worker MXCSR");}
                std::lock_guard lock(tidMutex);workerTids.insert(syscall(SYS_gettid));
            } else ++mainRuns;
            const int32_t items=Read<int32_t>(job,0xa0);
            int32_t done=0;
            for(;;) {
                const int32_t i=std::atomic_ref<int32_t>(*reinterpret_cast<int32_t*>(job+0x98)).fetch_add(1);
                if(i>=items)break;
                ++r.runs[i];++done;
            }
            if(!done)return;
            const int32_t before=std::atomic_ref<int32_t>(*reinterpret_cast<int32_t*>(job+0x9c)).fetch_add(done);
            if(before<items&&before+done>=items)msm2::jobs::Complete(sched,job,jobs.services());
        });
        std::vector<uint64_t> handles,parents;
        const uint32_t count=capacity<400?capacity/2:400;
        for(uint32_t k=0;k<count;++k){
            auto r=std::make_unique<Record>();
            const int32_t items=int32_t(1+Random()%8);
            r->runs=std::vector<std::atomic<int>>(size_t(items));
            msm2::jobs::Descriptor d{};
            msm2::jobs::InitializeDescriptor(d,sched);
            Write<uint64_t>(d.b,0,base+kRva);Write<int32_t>(d.b,0x10,items);Write<uint64_t>(d.b,0x18,records.size());
            Write<uint32_t>(d.b,0x74,uint32_t(Random()%2));
            if(!handles.empty()&&Random()%3==0)Write(d.b,0x78,r->dependency=handles[Random()%handles.size()]);
            uint64_t parent=0;
            if(!handles.empty()&&Random()%5==0)parent=handles[Random()%handles.size()];
            if(parent&&msm2::jobs::IsComplete(sched,parent))parent=0;
            Write(d.b,0x80,parent);
            records.push_back(std::move(r));
            const uint64_t h=jobs.submit(d);
            Require(h!=0,"submission");
            handles.push_back(h);parents.push_back(parent);
        }
        for(uint64_t h:handles)jobs.wait(h);
        jobs.waitIdle();
        for(size_t k=0;k<records.size();++k){
            for(auto& run:records[k]->runs)Require(run==1,"every item exactly once");
            Require(msm2::jobs::IsComplete(sched,handles[k]),"complete");
        }
        for(size_t k=0;k<handles.size();++k)if(parents[k])Require(msm2::jobs::IsComplete(sched,parents[k]),"parent complete");
        Require(failures.empty(),failures.empty()?"":failures.front());
        for(uint32_t q=0;q<2;++q){
            const uint8_t* queue=sched.b+msm2::jobs::kQueue[q];
            for(int32_t w=0;w<Read<int32_t>(queue,0x500);++w)Require(Read<int32_t>(queue,w*0x50+0x48)==Read<int32_t>(queue,0x534),"idle cursors");
        }
        jobs.flushJobQueue();
        Require(jobs.waitForRender(false)==0.0f,"no render thread");
        if(limit.rlim_max==31)for(long tid:workerTids){const int n=Niceness(tid);Require(n==0||n==-1,"worker niceness");}
        std::printf("msm2_jobs_test: %zu jobs (%d worker runs on %zu threads, %d main runs), %llu checks\n",handles.size(),
            workerRuns.load(),workerTids.size(),mainRuns.load(),(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"msm2_jobs_test: %s\n",e.what());return 1;}
}
