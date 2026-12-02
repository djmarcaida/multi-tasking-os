#pragma once

#include "Config.h"
#include "Instruction.h"
#include "MemoryManager.h"
#include "Process.h"
#include "Utils.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <deque>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

struct ProcessRow {
    std::string name;
    std::time_t timestamp = 0;
    int core = -1;
    std::uint64_t executed = 0;
    std::uint64_t total = 0;
};

struct SystemSnapshot {
    std::uint32_t coresTotal = 0;
    std::uint32_t coresUsed = 0;
    std::vector<ProcessRow> running;
    std::vector<ProcessRow> finished;
};

struct ProcessSmiRow {
    std::string name;
    std::size_t memoryBytes = 0;
};

struct ProcessSmiSnapshot {
    std::uint32_t coresTotal = 0;
    std::uint32_t coresUsed = 0;
    MemoryStats memory;
    std::vector<ProcessSmiRow> processes;
};

struct VmstatSnapshot {
    MemoryStats memory;
    std::uint64_t idleCpuTicks = 0;
    std::uint64_t activeCpuTicks = 0;
    std::uint64_t totalCpuTicks = 0;
};

// Real-time multi-core CPU scheduler coordinated with demand paging memory management.
class Scheduler {
public:
    explicit Scheduler(const Config& config);
    ~Scheduler();

    Scheduler(const Scheduler&) = delete;
    Scheduler& operator=(const Scheduler&) = delete;

    void start();
    void stop();

    std::shared_ptr<Process> createProcess(const std::string& name, std::size_t memSize);
    std::shared_ptr<Process> createCustomProcess(const std::string& name, std::size_t memSize,
                                                 ParsedProgram program);
    std::shared_ptr<Process> find(const std::string& name) const;

    void startGenerating();
    void stopGenerating();
    bool generating() const { return generating_; }

    std::uint64_t ticks() const { return tick_; }
    SystemSnapshot snapshot() const;
    ProcessSmiSnapshot processSmiSnapshot() const;
    VmstatSnapshot vmstatSnapshot() const;

private:
    struct CoreSlot {
        std::shared_ptr<Process> process;
        std::uint64_t quantumUsed = 0;
    };

    void clockLoop();
    void coreLoop(int core);

    std::shared_ptr<Process> createProcessLocked(const std::string& name, std::size_t memSize);
    std::size_t rollBatchMemorySize();
    std::string nextGeneratedName();
    void wakeSleepersLocked();
    void dispatchLocked();
    void collectLocked();

    const Config config_;
    MemoryManager memoryManager_;

    mutable std::mutex mutex_;
    std::vector<CoreSlot> cores_;
    std::deque<std::shared_ptr<Process>> ready_;
    std::vector<std::shared_ptr<Process>> sleeping_;
    std::vector<std::shared_ptr<Process>> finished_;
    std::vector<std::shared_ptr<Process>> terminated_;
    std::unordered_map<std::string, std::shared_ptr<Process>> byName_;
    std::mt19937 rng_;
    int lastId_ = 0;
    std::uint64_t generatedCount_ = 0;
    std::uint64_t ticksSinceBatch_ = 0;
    std::uint64_t idleCpuTicks_ = 0;
    std::uint64_t activeCpuTicks_ = 0;

    std::atomic<std::uint64_t> tick_{0};
    std::atomic<bool> generating_{false};
    std::atomic<bool> stopping_{false};
    std::atomic<bool> coresExit_{false};

    CyclicBarrier barrier_;
    std::thread clockThread_;
    std::vector<std::thread> coreThreads_;
};
