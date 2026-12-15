#include "MultiRenderExchange.h"
#include <array>
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <thread>

namespace {
void require(bool ok, const char* message) {
    if (!ok) { std::cerr << message << '\n'; std::abort(); }
}

struct Lifetime {
    std::thread::id publisher = std::this_thread::get_id();
    int alive = 0, destroyed = 0;
};
struct Voice {
    Lifetime& life;
    const unsigned id;
    Voice(Lifetime& l, unsigned n) : life(l), id(n) { ++life.alive; }
    ~Voice() {
        require(std::this_thread::get_id() == life.publisher, "voice destroyed on audio thread");
        --life.alive;
        ++life.destroyed;
    }
};
struct View {
    std::shared_ptr<Voice> owner;
    const unsigned* effect = nullptr;
    std::array<unsigned, 32> parameters{};
};
using Bank = std::array<View, 7>;

unsigned check(const Bank& bank) {
    const auto generation = bank.front().parameters.front();
    for (unsigned j = 0; j < bank.size(); ++j) {
        const auto& view = bank[j];
        require(view.owner && view.effect == &view.owner->id, "mismatched render pointer");
        require(*view.effect == generation + j, "mixed generations");
        for (auto v : view.parameters) require(v == *view.effect, "partial rack");
    }
    return generation;
}
}

int main() {
    constexpr unsigned burst = 512, count = 50000;
    Lifetime life;
    {
        cosmos::MultiRenderExchange<Bank> exchange;
        auto publish = [&](unsigned generation) {
            auto& target = exchange.staging();
            for (unsigned j = 0; j < target.size(); ++j) {
                auto& view = target[j];
                view.owner = std::make_shared<Voice>(life, generation + j);
                view.effect = &view.owner->id;
                view.parameters.fill(*view.effect);
            }
            auto& recycled = exchange.publish();
            for (auto& view : recycled) view.owner.reset();
            require(life.alive <= 14, "retired bank leaked");
        };
        require(!exchange.beginBlock()[0].owner, "startup bank not empty");
        publish(1);
        std::atomic<bool> pinned{false}, resume{false}, finished{false};
        std::thread audio([&] {
            const auto& first = exchange.beginBlock();
            require(check(first) == 1, "initial publication");
            pinned.store(true);
            while (!resume.load()) std::this_thread::yield();
            require(check(first) == 1, "active block overwritten");
            auto last = check(exchange.beginBlock());
            require(last >= burst, "superseded publication returned");
            while (!finished.load()) {
                const auto& bank = exchange.beginBlock();
                const auto current = check(bank);
                require(current >= last, "publication went backwards");
                last = current;
            }
            require(check(exchange.beginBlock()) == count, "final publication lost");
            require(check(exchange.beginBlock()) == count, "empty mailbox changed active bank");
        });
        while (!pinned.load()) std::this_thread::yield();
        for (unsigned i = 2; i <= count; ++i) {
            publish(i);
            if (i == burst) resume.store(true);
        }
        finished.store(true);
        audio.join();
    }
    require(life.alive == 0 && life.destroyed == int(count * 7), "voice retirement count");
    std::cout << "MULTI exchange passed, " << count << " generations, "
              << life.destroyed << " voices retired on publisher\n";
}
