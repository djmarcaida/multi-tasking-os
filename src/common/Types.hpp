#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace csopesy {

constexpr size_t kMinMemoryBytes = 64;     // 2^6
constexpr size_t kMaxMemoryBytes = 65536;  // 2^16
constexpr size_t kSymbolTableBytes = 64;
constexpr size_t kMaxVariablesPerProcess = 32;
constexpr size_t kMinCustomInstructions = 1;
constexpr size_t kMaxCustomInstructions = 50;

enum class SchedulerType {
    FCFS,
    RR
};

enum class ProcState {
    READY,
    RUNNING,
    SLEEPING,
    FINISHED,
    TERMINATED_VIOLATION
};

enum class MemResult {
    OK,
    ACCESS_VIOLATION,
    RETRY_FAULT
};

enum class ExecResult {
    EXECUTED,
    SLEEPING,
    FINISHED,
    MEMORY_VIOLATION
};

struct MemoryStats {
    size_t totalMemoryBytes = 0;
    size_t usedMemoryBytes = 0;
    size_t freeMemoryBytes = 0;
    uint64_t numPagedIn = 0;
    uint64_t numPagedOut = 0;
};

struct SchedulerStats {
    uint64_t idleCpuTicks = 0;
    uint64_t activeCpuTicks = 0;
    uint64_t totalCpuTicks = 0;
    size_t coresUsed = 0;
    size_t totalCores = 0;
};

struct ProcessSummary {
    uint32_t pid = 0;
    std::string name;
    ProcState state = ProcState::READY;
    int assignedCore = -1;
    uint64_t executedInstructions = 0;
    uint64_t totalInstructions = 0;
    size_t allocatedMemoryBytes = 0;
    size_t residentMemoryBytes = 0;
    std::string createdAt;
    std::string finishedAt;
    std::string violationTime;
    std::string violationAddressHex;
    std::vector<std::string> logs;
};

} // namespace csopesy
