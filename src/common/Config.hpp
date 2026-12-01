#pragma once

#include "Types.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace csopesy {

struct Config {
    // MCO1 parameters
    uint32_t numCpu = 1;
    SchedulerType scheduler = SchedulerType::FCFS;
    uint64_t quantumCycles = 1;
    uint64_t batchProcessFreq = 1;
    uint64_t minIns = 1;
    uint64_t maxIns = 1;
    uint64_t delaysPerExec = 0;

    // MCO2 parameters
    size_t maxOverallMem = 64;
    size_t memPerFrame = 64;
    size_t minMemPerProc = 64;
    size_t maxMemPerProc = 64;

    static bool isValidMemorySize(size_t bytes);
    static bool loadFromFile(const std::string& path, Config& outConfig, std::string& outError);
};

} // namespace csopesy
