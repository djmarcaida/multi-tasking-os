#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

enum class SchedulerType { FCFS, RR };

constexpr std::size_t kMinMemoryBytes = 64;        // 2^6 (screen -s / -c)
constexpr std::size_t kMinConfigMemoryBytes = 8;   // 2^3 (config.txt frames/procs)
constexpr std::size_t kMaxMemoryBytes = 65536;     // 2^16

// Parameters read from config.txt by the "initialize" command.
struct Config {
    std::uint32_t numCpu = 4;
    SchedulerType scheduler = SchedulerType::RR;
    std::uint64_t quantumCycles = 5;
    std::uint64_t batchProcessFreq = 1;
    std::uint64_t minIns = 1000;
    std::uint64_t maxIns = 2000;
    std::uint64_t delayPerExec = 0;

    // MCO2 memory parameters (power of 2 in [64, 65536])
    std::size_t maxOverallMem = 16384;
    std::size_t memPerFrame = 64;
    std::size_t minMemPerProc = 4096;
    std::size_t maxMemPerProc = 4096;

    // Optional extension from MO1: real time (ms) one CPU tick lasts (0 = unthrottled).
    std::uint64_t tickMs = 10;
};

bool isValidMemorySize(std::size_t bytes);
bool parseMemorySize(const std::string& raw, std::size_t& out);

// Reads a space-separated "key value" file. Returns false and sets `error` if the
// file is missing, required keys are absent, or a value is out of range.
bool loadConfig(const std::string& path, Config& out, std::string& error,
                std::vector<std::string>& warnings);

std::string toString(SchedulerType type);
