#include "Scheduler.h"

#include <algorithm>
#include <chrono>
#include <unordered_set>

namespace {

// How often the clock thread rewrites csopesy-backing-store.txt while pages are moving.
// Writing it on every page fault slowed the emulator as the file grew.
constexpr auto kBackingStoreFlushInterval = std::chrono::milliseconds(250);
// A flush may use at most 1/(1+N) of the clock thread's time, so very large stores
// (e.g. 64 KB frames) are written less often instead of slowing every tick.
constexpr int kFlushIdleFactor = 9;

}  // namespace

Scheduler::Scheduler(const Config& config)
    : config_(config),
      cores_(config.numCpu),
      rng_(std::random_device{}()),
      barrier_(config.numCpu + 1) {
    memoryManager_.initialize(config_.maxOverallMem, config_.memPerFrame);
}

Scheduler::~Scheduler() {
    stop();
}

void Scheduler::start() {
    if (clockThread_.joinable()) return;
    stopping_ = false;
    coresExit_ = false;
    for (std::uint32_t i = 0; i < config_.numCpu; ++i) {
        coreThreads_.emplace_back(&Scheduler::coreLoop, this, static_cast<int>(i));
    }
    clockThread_ = std::thread(&Scheduler::clockLoop, this);
}

void Scheduler::stop() {
    if (!clockThread_.joinable()) return;
    stopping_ = true;
    clockThread_.join();
    for (auto& thread : coreThreads_) {
        if (thread.joinable()) thread.join();
    }
    coreThreads_.clear();
    memoryManager_.flushBackingStore();
}

std::shared_ptr<Process> Scheduler::createProcess(const std::string& name, std::size_t memSize) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (byName_.count(name)) return nullptr;
    return createProcessLocked(name, memSize);
}

std::shared_ptr<Process> Scheduler::createCustomProcess(const std::string& name, std::size_t memSize,
                                                        ParsedProgram program) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (byName_.count(name)) return nullptr;
    const int pid = ++lastId_;
    memoryManager_.registerProcess(pid, name, memSize);
    auto process = std::make_shared<Process>(pid, name, memSize, std::move(program));
    byName_[name] = process;
    ready_.push_back(process);
    return process;
}

std::shared_ptr<Process> Scheduler::find(const std::string& name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = byName_.find(name);
    return it == byName_.end() ? nullptr : it->second;
}

void Scheduler::startGenerating() {
    std::lock_guard<std::mutex> lock(mutex_);
    // Spawn the first batch process on the next tick, then every batch period thereafter.
    const std::uint64_t batchPeriod =
        config_.batchProcessFreq == 1 ? 1 : config_.batchProcessFreq * 5;
    ticksSinceBatch_ = batchPeriod > 0 ? batchPeriod - 1 : 0;
    generating_ = true;
}

void Scheduler::stopGenerating() {
    generating_ = false;
}

SystemSnapshot Scheduler::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    SystemSnapshot snap;
    snap.coresTotal = config_.numCpu;
    for (std::size_t i = 0; i < cores_.size(); ++i) {
        const auto& process = cores_[i].process;
        if (!process) continue;
        ++snap.coresUsed;
        const ProcessInfo info = process->info();
        snap.running.push_back(
            {process->name(), process->createdAt(), static_cast<int>(i), info.executed, info.total});
    }
    for (const auto& process : finished_) {
        const ProcessInfo info = process->info();
        snap.finished.push_back({process->name(), info.finishedAt, -1, info.executed, info.total});
    }
    return snap;
}

ProcessSmiSnapshot Scheduler::processSmiSnapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    ProcessSmiSnapshot snap;
    snap.coresTotal = config_.numCpu;
    snap.memory = memoryManager_.getStats();

    std::unordered_set<int> seen;
    auto addProcess = [&](const std::shared_ptr<Process>& proc, bool includeIfZero) {
        if (!proc) return;
        if (!seen.insert(proc->id()).second) return;
        const std::size_t resident = memoryManager_.getProcessResidentBytes(proc->id());
        if (resident > 0 || includeIfZero) {
            snap.processes.push_back({proc->name(), resident});
        }
    };

    for (const auto& slot : cores_) {
        if (slot.process) {
            ++snap.coresUsed;
            addProcess(slot.process, true);
        }
    }
    for (const auto& proc : ready_) {
        addProcess(proc, false);
    }
    for (const auto& proc : sleeping_) {
        addProcess(proc, false);
    }

    std::sort(snap.processes.begin(), snap.processes.end(),
              [](const ProcessSmiRow& a, const ProcessSmiRow& b) { return a.name < b.name; });
    return snap;
}

VmstatSnapshot Scheduler::vmstatSnapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    VmstatSnapshot snap;
    snap.memory = memoryManager_.getStats();
    snap.idleCpuTicks = idleCpuTicks_;
    snap.activeCpuTicks = activeCpuTicks_;
    snap.totalCpuTicks = idleCpuTicks_ + activeCpuTicks_;
    return snap;
}

void Scheduler::clockLoop() {
    using Clock = std::chrono::steady_clock;
    const auto tickLength = std::chrono::milliseconds(config_.tickMs);
    auto nextTick = Clock::now();
    auto nextStoreFlush = Clock::now() + kBackingStoreFlushInterval;

    while (!stopping_) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            ++tick_;
            if (generating_) {
                const std::uint64_t batchPeriod =
                    config_.batchProcessFreq == 1 ? 1 : config_.batchProcessFreq * 5;
                if (++ticksSinceBatch_ >= batchPeriod) {
                    ticksSinceBatch_ = 0;
                    createProcessLocked(nextGeneratedName(), rollBatchMemorySize());
                }
            }
            wakeSleepersLocked();
            dispatchLocked();

            std::uint64_t activeCores = 0;
            for (const auto& slot : cores_) {
                if (slot.process) ++activeCores;
            }
            activeCpuTicks_ += activeCores;
            idleCpuTicks_ += (static_cast<std::uint64_t>(config_.numCpu) - activeCores);
        }

        barrier_.arriveAndWait();  // release cores to execute this tick
        barrier_.arriveAndWait();  // wait for every core to finish it

        {
            std::lock_guard<std::mutex> lock(mutex_);
            collectLocked();
            // Refill freed cores right away so screen -ls between ticks doesn't
            // report a core as idle while processes wait in the ready queue.
            dispatchLocked();
        }

        if (Clock::now() >= nextStoreFlush) {
            const auto flushStart = Clock::now();
            memoryManager_.flushBackingStore();
            const auto flushEnd = Clock::now();
            nextStoreFlush = flushEnd + std::max<Clock::duration>(kBackingStoreFlushInterval,
                                                                  (flushEnd - flushStart) * kFlushIdleFactor);
        }

        if (config_.tickMs > 0) {
            nextTick += tickLength;
            const auto now = Clock::now();
            if (nextTick < now) nextTick = now;  // fell behind; don't try to catch up
            std::this_thread::sleep_until(nextTick);
        }
    }

    coresExit_ = true;
    barrier_.arriveAndWait();
}

void Scheduler::coreLoop(int core) {
    while (true) {
        barrier_.arriveAndWait();
        if (coresExit_) return;
        // cores_[core] is only reassigned by the clock thread while this thread
        // is parked at the barrier, so reading it here is safe without mutex_.
        const auto& process = cores_[core].process;
        if (process) {
            process->runTick(core, tick_, config_.delayPerExec, memoryManager_);
        }
        barrier_.arriveAndWait();
    }
}

std::shared_ptr<Process> Scheduler::createProcessLocked(const std::string& name, std::size_t memSize) {
    const std::uint64_t lines =
        std::uniform_int_distribution<std::uint64_t>(config_.minIns, config_.maxIns)(rng_);
    const int pid = ++lastId_;
    memoryManager_.registerProcess(pid, name, memSize);
    auto process = std::make_shared<Process>(pid, name, memSize, lines, static_cast<std::uint32_t>(rng_()));
    byName_[name] = process;
    ready_.push_back(process);
    return process;
}

std::size_t Scheduler::rollBatchMemorySize() {
    unsigned int loExp = 3;
    while ((std::size_t{1} << loExp) < config_.minMemPerProc && loExp < 16) {
        ++loExp;
    }
    unsigned int hiExp = loExp;
    while (hiExp < 16 && (std::size_t{1} << (hiExp + 1)) <= config_.maxMemPerProc) {
        ++hiExp;
    }
    const unsigned int exp = std::uniform_int_distribution<unsigned int>(loExp, hiExp)(rng_);
    return std::size_t{1} << exp;
}

std::string Scheduler::nextGeneratedName() {
    std::string name;
    do {
        const std::uint64_t n = ++generatedCount_;
        name = (n < 10 ? "p0" : "p") + std::to_string(n);
    } while (byName_.count(name));
    return name;
}

void Scheduler::wakeSleepersLocked() {
    std::vector<std::shared_ptr<Process>> stillSleeping;
    for (auto& process : sleeping_) {
        if (tick_ >= process->sleepUntil()) {
            process->markReady();
            ready_.push_back(process);
        } else {
            stillSleeping.push_back(process);
        }
    }
    sleeping_.swap(stillSleeping);
}

void Scheduler::dispatchLocked() {
    const std::size_t maxConcurrent =
        std::max<std::size_t>(1, config_.maxOverallMem / config_.memPerFrame);
    std::size_t activeCount = 0;
    for (const auto& slot : cores_) {
        if (slot.process) ++activeCount;
    }

    for (std::size_t i = 0; i < cores_.size() && !ready_.empty() && activeCount < maxConcurrent; ++i) {
        CoreSlot& slot = cores_[i];
        if (slot.process) continue;
        // Do not dispatch a batch/generated process whose required memory exceeds total RAM.
        auto it = ready_.begin();
        while (it != ready_.end() && !(*it)->isCustom() && (*it)->memorySize() > config_.maxOverallMem) {
            ++it;
        }
        if (it == ready_.end()) break;
        slot.process = *it;
        slot.quantumUsed = 0;
        ready_.erase(it);
        slot.process->markDispatched(static_cast<int>(i));
        ++activeCount;
    }
}

void Scheduler::collectLocked() {
    for (CoreSlot& slot : cores_) {
        if (!slot.process) continue;
        ++slot.quantumUsed;
        switch (slot.process->state()) {
            case ProcessState::Finished:
                memoryManager_.releaseProcessMemory(slot.process->id());
                finished_.push_back(slot.process);
                slot.process.reset();
                break;
            case ProcessState::TerminatedViolation:
                memoryManager_.releaseProcessMemory(slot.process->id());
                terminated_.push_back(slot.process);
                slot.process.reset();
                break;
            case ProcessState::Sleeping:
                sleeping_.push_back(slot.process);
                slot.process.reset();
                break;
            case ProcessState::Running:
                if (config_.scheduler == SchedulerType::RR && slot.quantumUsed >= config_.quantumCycles) {
                    if (ready_.empty()) {
                        slot.quantumUsed = 0;
                    } else {
                        slot.process->markReady();
                        ready_.push_back(slot.process);
                        slot.process.reset();
                    }
                }
                break;
            case ProcessState::Ready:
                break;
        }
    }
}
