#pragma once

#include "Instruction.h"
#include "MemoryManager.h"

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

enum class ProcessState { Ready, Running, Sleeping, Finished, TerminatedViolation };

struct ProcessInfo {
    ProcessState state = ProcessState::Ready;
    int core = -1;
    std::uint64_t executed = 0;
    std::uint64_t total = 0;
    std::size_t memorySize = 0;
    std::time_t finishedAt = 0;
    std::string violationTime;
    std::string violationAddress;
};

// A simulated OS process with a 64-byte symbol table in virtual memory [0x0000, 0x003F].
class Process {
public:
    Process(int id, std::string name, std::size_t memorySize, std::uint64_t totalLines,
            std::uint32_t seed);
    Process(int id, std::string name, std::size_t memorySize, ParsedProgram program);

    int id() const { return id_; }
    const std::string& name() const { return name_; }
    std::size_t memorySize() const { return memorySize_; }
    std::time_t createdAt() const { return createdAt_; }
    bool isCustom() const { return isCustom_; }

    ProcessInfo info() const;
    std::vector<std::string> logs() const;
    ProcessState state() const;
    std::uint64_t sleepUntil() const;

    void markDispatched(int core);
    void markReady();

    // Spends one CPU tick on `core`. Called only from that core's worker thread.
    void runTick(int core, std::uint64_t tick, std::uint64_t delayPerExec, MemoryManager& memory);

private:
    struct Frame {
        std::uint32_t begin;
        std::uint32_t end;
        std::uint32_t pc;
        std::uint32_t repeatsLeft;
    };

    void load();
    bool loadNextChunk();
    void executeNext(int core, std::uint64_t tick, MemoryManager& memory);
    void execute(const Instruction& ins, int core, std::uint64_t tick, MemoryManager& memory);
    bool readVar(std::uint8_t slot, MemoryManager& memory, std::uint16_t& outVal);
    bool writeVar(std::uint8_t slot, std::uint16_t value, MemoryManager& memory);
    bool readOperand(const Operand& op, MemoryManager& memory, std::uint16_t& outVal);
    void failMemoryViolation(const Instruction& ins);
    void finish();

    const int id_;
    const std::string name_;
    const std::size_t memorySize_;
    const std::time_t createdAt_;
    const std::uint64_t totalLines_;
    const std::uint32_t seed_;
    const bool isCustom_ = false;

    mutable std::mutex mutex_;
    ProcessState state_ = ProcessState::Ready;
    int core_ = -1;
    std::uint64_t executed_ = 0;
    std::uint64_t delayLeft_ = 0;
    std::uint64_t sleepUntil_ = 0;
    std::time_t finishedAt_ = 0;
    std::string violationTime_;
    std::string violationAddress_;
    std::vector<std::string> logs_;
    std::vector<Instruction> program_;
    std::vector<std::string> stringPool_;
    std::vector<Frame> frames_;
    // Generated processes pull their program from here one top-level piece at a time.
    std::optional<InstructionStream> stream_;
    bool loaded_ = false;
};
