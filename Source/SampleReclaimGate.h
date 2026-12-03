#pragma once
#include <mutex>

namespace cosmos {
// Experimental offline QA only. The callback may block on a reclamation lease.
// Never enable this blocking gate in a real-time production callback.
class SampleReclaimGate {
    std::mutex mutex;
public:
    using Lease=std::unique_lock<std::mutex>;
    [[nodiscard]] Lease enterCallback(){return Lease(mutex);}
    [[nodiscard]] Lease tryReclaim(){return Lease(mutex,std::try_to_lock);}
};
}
