#pragma once

#include "Types.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace csopesy {

class IMemoryManager {
public:
    virtual ~IMemoryManager() = default;

    virtual void initialize(size_t maxOverallMem, size_t memPerFrame) = 0;
    virtual void registerProcess(uint32_t pid, const std::string& name, size_t memSize) = 0;
    virtual MemResult readUint16(uint32_t pid, uint64_t virtualAddr, uint16_t& outValue) = 0;
    virtual MemResult writeUint16(uint32_t pid, uint64_t virtualAddr, uint16_t value) = 0;
    virtual void releaseProcessMemory(uint32_t pid) = 0;
    virtual size_t getProcessResidentBytes(uint32_t pid) const = 0;
    virtual MemoryStats getStats() const = 0;
};

class IScheduler {
public:
    virtual ~IScheduler() = default;

    virtual void start() = 0;
    virtual void stop() = 0;
    virtual void startBatchGeneration() = 0;
    virtual void stopBatchGeneration() = 0;
    virtual bool createProcess(const std::string& name, size_t memSize) = 0;
    virtual bool createCustomProcess(
        const std::string& name,
        size_t memSize,
        const std::string& instructionsRaw,
        std::string& errorMessage) = 0;
    virtual bool getProcessSummary(const std::string& name, ProcessSummary& outSummary) const = 0;
    virtual std::vector<ProcessSummary> listProcesses() const = 0;
    virtual SchedulerStats getStats() const = 0;
};

} // namespace csopesy
