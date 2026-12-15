#pragma once

#include <algorithm>
#include <chrono>
#include <thread>

namespace cosmos::qa {
// Test harness only. A real plug-in is driven by the host audio callback.
struct RealtimeClock {
    using Clock = std::chrono::steady_clock;
    using Time = Clock::time_point;
    enum class Mode { guardedSleep, poll };

    int rate, frames;
    Time start = Clock::now();

    Time at(int slot) const noexcept {
        return start + std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double>(double(slot) * frames / rate));
    }

    static Time wait(Time target, Mode mode) {
        constexpr auto guard = std::chrono::milliseconds(2);
        if (mode == Mode::guardedSleep && Clock::now() + guard < target)
            std::this_thread::sleep_until(target - guard);
        while (Clock::now() < target) {}
        return Clock::now();
    }

    // Called only after missing the entire slot. Never rebase the schedule.
    int nextSlot(int slot, int expected, Time now) const noexcept {
        const auto elapsed = std::chrono::duration<double>(now - start).count();
        return std::min(expected, std::max(slot + 1, int(elapsed * rate / frames)));
    }

    struct Probe {
        int expected = 0, delivered = 0, skipped = 0;
        double peakUs = 0;
    };

    // Measure the scheduler alone. No DSP, MIDI, worker or per-slot logging.
    static Probe probe(int rate, int frames, Mode mode, int seconds) {
        Probe result;
        result.expected = rate * seconds / frames;
        const RealtimeClock timer{rate, frames};
        for (int slot = 0; slot < result.expected;) {
            const auto target = timer.at(slot);
            const auto now = wait(target, mode);
            result.peakUs = std::max(result.peakUs,
                std::chrono::duration<double, std::micro>(now - target).count());
            if (now >= timer.at(slot + 1)) {
                const int next = timer.nextSlot(slot, result.expected, now);
                result.skipped += next - slot;
                slot = next;
            } else {
                ++result.delivered;
                ++slot;
            }
        }
        return result;
    }
};
}
