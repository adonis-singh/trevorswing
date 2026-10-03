// Native boot may retain its guest turn while requesting UI services. Exercise
// synchronous results/errors and shutdown without dispatching any guest code.
#include "tse/platform_window.h"
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <future>
#include <stdexcept>
#include <thread>

namespace {
void demand(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
}
int main() try {
    using namespace std::chrono_literals;
    tse::PlatformExecutor executor;
    const auto owner=std::this_thread::get_id();
    unsigned immediate=0;
    executor.invoke([&]{executor.invoke([&]{++immediate;});});
    demand(immediate==1&&!executor.pump(),"owner reentrant request was queued");
    bool invalid=false;
    try{executor.invoke({});}catch(const std::invalid_argument&){invalid=true;}
    demand(invalid,"empty request accepted");
    invalid=false;try{executor.pump(-1);}catch(const std::invalid_argument&){invalid=true;}
    demand(invalid,"negative pump timeout accepted");
    std::array<unsigned,4> next{};
    std::atomic<unsigned> done=0;
    std::array<std::future<void>,4> workers;
    for(unsigned w=0;w<workers.size();++w)workers[w]=std::async(std::launch::async,[&,w] {
        try {
            bool rejected=false;
            try{executor.pump();}catch(const std::logic_error&){rejected=true;}
            demand(rejected,"worker executed UI pump");
            for(unsigned n=0;n<512;++n) {
                unsigned result=0;
                executor.invoke([&]{
                    demand(std::this_thread::get_id()==owner,"request left UI thread");
                    demand(next[w]++==n,"worker request order changed");
                    result=(w+1)*1000+n;
                });
                demand(result==(w+1)*1000+n,"result returned before operation completed");
            }
            bool propagated=false;
            try{executor.invoke([]{throw std::range_error("native window failure");});}
            catch(const std::range_error& e){propagated=std::string(e.what())=="native window failure";}
            demand(propagated,"operation exception lost");
        }catch(...){++done;throw;}
        ++done;
    });
    const auto deadline=std::chrono::steady_clock::now()+10s;
    while(done<workers.size()&&std::chrono::steady_clock::now()<deadline)executor.pump(10);
    if(done<workers.size())executor.close();
    for(auto& worker:workers)worker.get();
    demand(done==workers.size(),"worker requests timed out");

    // Closing must wake blocked requests even when the UI never pumps them.
    std::atomic<unsigned> started=0;
    for(auto& worker:workers)worker=std::async(std::launch::async,[&] {
        ++started;bool rejected=false;
        try{executor.invoke([]{throw std::logic_error("closed request executed");});}
        catch(const std::runtime_error& e){rejected=std::string(e.what())=="platform executor closed";}
        demand(rejected,"closed pending request did not report cancellation");
    });
    while(started<workers.size())std::this_thread::yield();
    executor.close();executor.close();
    for(auto& worker:workers)worker.get();
    demand(!executor.pump(),"closed executor continued dispatching");

    // A concurrent close cancels queued work, but preserves an operation already
    // executing. No worker or UI thread needs a guest scheduling lock.
    tse::PlatformExecutor active;
    std::promise<void> entered,released;
    auto entry=entered.get_future(),release=released.get_future();
    auto caller=std::async(std::launch::async,[&]{active.invoke([&]{entered.set_value();release.get();});});
    auto closer=std::async(std::launch::async,[&]{entry.get();active.close();released.set_value();});
    demand(active.pump(1000),"running request did not start");
    caller.get();closer.get();
    std::puts("platform_executor_test: 2048 ordered worker results, reentry/errors/owner guard/pending cancellation/in-flight close PASS");
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"platform_executor_test: %s\n",e.what());return 1;}
