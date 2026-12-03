#pragma once
#include <atomic>
#include <cstdint>

namespace cosmos {
// Experimental single-audio-owner lifetime fence. The callback never acquires
// a reclaim lock. A positive audit is usable only after its entire callback exits.
// Caller must serialize publication and retirement, revalidate the generation,
// and prove no active voice, outgoing engine or published slot retains the object.
// No lifecycle operations or other untracked raw-pointer readers during reclamation.
class SampleAuditEpoch {
    using Count=std::uint64_t;
    static_assert(std::atomic<Count>::is_always_lock_free);
    std::atomic<Count> completed{0};
public:
    class Scope {
        SampleAuditEpoch& owner;
    public:
        explicit Scope(SampleAuditEpoch& e)noexcept:owner(e){}
        Scope(const Scope&)=delete;
        Scope& operator=(const Scope&)=delete;
        ~Scope(){owner.completed.fetch_add(1,std::memory_order_release);}
    };
    [[nodiscard]] Scope enterCallback()noexcept{return Scope(*this);}
    // Audio owner only, inside its callback. Never reset or recycle this counter.
    Count acknowledgementBoundary()const noexcept{return completed.load(std::memory_order_relaxed)+1;}
    bool hasCompleted(Count boundary)const noexcept{
        return boundary!=0&&completed.load(std::memory_order_acquire)>=boundary;
    }
};
}
