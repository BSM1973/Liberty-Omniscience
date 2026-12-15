#pragma once

#include <array>
#include <atomic>

namespace cosmos {
// One audio owner, one externally serialized publisher. At all times the audio
// owner, the mailbox and the publisher own three distinct buffers. A newer
// complete publication can supersede an unread one, never the active block.
template<class Bank>
class MultiRenderExchange {
    static constexpr unsigned pending = 4;
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::array<Bank, 3> banks{};
    unsigned reading = 0;
    std::atomic<unsigned> mailbox{1};
    unsigned writing = 2;
public:
    // Control side only. Fill the entire staging buffer before publishing.
    Bank& staging() noexcept { return banks[writing]; }

    // Return the recycled buffer to the publisher for off-audio retirement.
    Bank& publish() noexcept {
        writing = mailbox.exchange(writing | pending, std::memory_order_acq_rel) & ~pending;
        return banks[writing];
    }

    // Publisher only, serialized with publish(). A mailbox without pending
    // was relinquished by the reader. The reader cannot take it back: only
    // the publisher can set pending, and doing that installs a different bank.
    // Do not retain the pointer beyond the publisher's critical section.
    Bank* returnedBank() noexcept {
        const auto index = mailbox.load(std::memory_order_acquire);
        return (index & pending) ? nullptr : &banks[index];
    }

    // Host lifecycle only, with callbacks and workers stopped. Clear the last
    // pin and publish a fresh view before allowing the reader to resume.
    Bank& stoppedReader() noexcept { return banks[reading]; }

    // The returned view remains pinned until the next block. Finish all reads
    // (including any offline workers) before calling this again. No refcount
    // operations, retry loops or object destruction on the audio thread.
    const Bank& beginBlock() noexcept {
        if (mailbox.load(std::memory_order_acquire) & pending)
            reading = mailbox.exchange(reading, std::memory_order_acq_rel) & ~pending;
        return banks[reading];
    }
};
}
