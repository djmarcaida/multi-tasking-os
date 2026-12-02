#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <mutex>
#include <string>

// Formats a wall-clock time as "MM/DD/YYYY hh:mm:ssAM".
std::string formatTimestamp(std::time_t t);

// Formats a wall-clock time as 24-hour "HH:MM:SS" (used for access violation errors).
std::string formatTimeHMS(std::time_t t);

// Formats a virtual address as a "0x..." hexadecimal string.
std::string formatHexAddress(std::uint64_t addr);

// Reusable barrier: each participant blocks in arriveAndWait() until all of them
// have arrived, then the barrier resets for the next phase.
class CyclicBarrier {
public:
    explicit CyclicBarrier(std::size_t participants) : participants_(participants) {}

    void arriveAndWait() {
        std::unique_lock<std::mutex> lock(mutex_);
        const std::uint64_t generation = generation_;
        if (++waiting_ == participants_) {
            waiting_ = 0;
            ++generation_;
            cv_.notify_all();
            return;
        }
        cv_.wait(lock, [&] { return generation != generation_; });
    }

private:
    std::mutex mutex_;
    std::condition_variable cv_;
    const std::size_t participants_;
    std::size_t waiting_ = 0;
    std::uint64_t generation_ = 0;
};
