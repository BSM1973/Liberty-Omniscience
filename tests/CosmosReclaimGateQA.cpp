#include "SampleReclaimGate.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>

int main(){
    cosmos::SampleReclaimGate gate;
    constexpr int cycles=128;
    int rejected=0,freed=0;
    for(int cycle=0;cycle<cycles;++cycle){
        auto owner=std::make_unique<std::vector<float>>(8192,0.25f);
        auto* raw=owner.get();
        std::mutex mutex;std::condition_variable cv;
        bool entered=false,attempted=false,allowed=false,abort=false;
        bool blocked=false,reclaimed=false;
        std::thread worker([&]{
            std::unique_lock<std::mutex> lock(mutex);
            if(!cv.wait_for(lock,std::chrono::seconds(5),[&]{return entered||abort;})||abort)return;
            lock.unlock();
            {auto lease=gate.tryReclaim();blocked=!lease.owns_lock();}
            lock.lock();attempted=true;cv.notify_all();
            if(!cv.wait_for(lock,std::chrono::seconds(5),[&]{return allowed||abort;})||abort)return;
            lock.unlock();
            auto lease=gate.tryReclaim();
            if(lease.owns_lock()){owner.reset();reclaimed=true;}
        });
        bool completed=false,valid=true;
        {
            auto lease=gate.enterCallback();
            std::unique_lock<std::mutex> lock(mutex);entered=true;cv.notify_all();
            completed=cv.wait_for(lock,std::chrono::seconds(5),[&]{return attempted;});
            lock.unlock();
            if(completed&&blocked){
                // Touch all payload bytes after the attempted reclaim, while the lease is held.
                for(auto& value:*raw){value+=0.125f;valid&=value==0.375f;}
            }else valid=false;
        }
        {std::lock_guard<std::mutex> lock(mutex);allowed=true;abort=!completed;cv.notify_all();}
        worker.join();
        rejected+=blocked;freed+=reclaimed;
        if(!valid||!reclaimed||owner){std::cerr<<"gate qualification failed at "<<cycle<<"\n";return 1;}
    }
    std::cout<<"GATE_LIFETIME_QA,cycles="<<cycles<<",blocked="<<rejected<<",freed="<<freed<<"\n";
    return rejected==cycles&&freed==cycles?0:1;
}
