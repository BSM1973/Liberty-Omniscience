#include "SampleAuditEpoch.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <iostream>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

int main(){
    cosmos::SampleAuditEpoch epoch;
    constexpr int cycles=128;
    int prematureRejected=0,freedInNext=0,republishRejected=0;
    for(int cycle=0;cycle<cycles;++cycle){
        auto owner=std::make_unique<std::vector<float>>(8192,0.25f);
        auto* raw=owner.get();
        std::mutex m,publicationMutex;std::condition_variable cv;
        bool acknowledged=false,attempted=false,nextEntered=false,finished=false,abort=false;
        bool premature=false,freed=false,staleRejected=false;
        std::uint64_t generation=2,auditGeneration=2,boundary=0;
        bool published=false;
        const bool republish=(cycle%2)!=0;
        auto reclaim=[&]{
            std::lock_guard<std::mutex> lock(publicationMutex);
            if(!owner||published||generation!=auditGeneration||!epoch.hasCompleted(boundary))return false;
            owner.reset();return true;
        };
        std::thread worker([&]{
            std::unique_lock<std::mutex> lock(m);
            if(!cv.wait_for(lock,std::chrono::seconds(5),[&]{return acknowledged||abort;})||abort)return;
            lock.unlock();premature=!reclaim();
            lock.lock();attempted=true;cv.notify_all();
            if(!cv.wait_for(lock,std::chrono::seconds(5),[&]{return nextEntered||abort;})||abort)return;
            lock.unlock();
            if(republish){std::lock_guard<std::mutex> pub(publicationMutex);published=true;generation+=2;}
            const bool result=reclaim();
            freed=!republish&&result;staleRejected=republish&&!result;
            lock.lock();finished=true;cv.notify_all();
        });
        bool valid=true;
        {
            auto scope=epoch.enterCallback();
            std::unique_lock<std::mutex> lock(m);
            boundary=epoch.acknowledgementBoundary();acknowledged=true;cv.notify_all();
            valid=cv.wait_for(lock,std::chrono::seconds(5),[&]{return attempted;})&&premature;
            lock.unlock();
            if(valid)for(auto& sample:*raw){sample+=.125f;valid&=sample==.375f;}
        }
        {
            auto scope=epoch.enterCallback();
            std::unique_lock<std::mutex> lock(m);
            nextEntered=true;abort=!valid;cv.notify_all();
            if(valid)valid=cv.wait_for(lock,std::chrono::seconds(5),[&]{return finished;});
        }
        {std::lock_guard<std::mutex> lock(m);abort=true;cv.notify_all();}
        worker.join();
        prematureRejected+=premature;freedInNext+=freed;republishRejected+=staleRejected;
        if(!valid||(republish?(!staleRejected||!owner):(!freed||owner))){
            std::cerr<<"epoch qualification failed at "<<cycle<<"\n";return 1;
        }
    }
    std::cout<<"AUDIT_EPOCH_QA,cycles="<<cycles<<",premature_rejected="<<prematureRejected<<",freed_in_next_callback="<<freedInNext<<",republish_rejected="<<republishRejected<<"\n";
    return prematureRejected==cycles&&freedInNext==cycles/2&&republishRejected==cycles/2?0:1;
}
