#pragma once

#include "BackingStore.h"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

enum class MemResult {
    Ok,
    AccessViolation
};

struct MemoryStats {
    std::size_t totalMemoryBytes = 0;
    std::size_t usedMemoryBytes = 0;
    std::size_t freeMemoryBytes = 0;
    std::size_t frameSizeBytes = 0;
    std::size_t totalFrames = 0;
    std::size_t usedFrames = 0;
    std::uint64_t numPagedIn = 0;
    std::uint64_t numPagedOut = 0;
};

// Demand paging memory manager with pre-allocated emulated physical RAM,
// LRU page replacement, and csopesy-backing-store.txt persistence.
class MemoryManager {
public:
    explicit MemoryManager(std::string backingStorePath = "csopesy-backing-store.txt");

    void initialize(std::size_t maxOverallMem, std::size_t memPerFrame);
    void registerProcess(int pid, const std::string& name, std::size_t memSize);

    MemResult readUint16(int pid, std::uint64_t virtualAddr, std::uint16_t& outValue);
    MemResult writeUint16(int pid, std::uint64_t virtualAddr, std::uint16_t value);
    void releaseProcessMemory(int pid);

    std::size_t getProcessResidentBytes(int pid) const;
    MemoryStats getStats() const;

    // Writes csopesy-backing-store.txt if pages moved since the last flush. Page faults
    // never touch the file; the scheduler calls this periodically and on shutdown.
    // The file write happens outside mutex_, so cores are not blocked by disk I/O.
    void flushBackingStore();

private:
    struct PageTableEntry {
        bool valid = false;
        bool inBackingStore = false;
        int frameId = -1;
    };

    struct Frame {
        bool occupied = false;
        int ownerPid = -1;
        std::size_t virtualPage = 0;
        std::uint64_t lastAccess = 0;
    };

    struct ProcessMemory {
        std::string name;
        std::size_t memSize = 0;
        std::vector<PageTableEntry> pageTable;
    };

    int ensurePageLoadedLocked(int pid, ProcessMemory& proc, std::size_t virtualPage);
    std::uint8_t readByteLocked(int pid, ProcessMemory& proc, std::uint64_t virtualAddr);
    void writeByteLocked(int pid, ProcessMemory& proc, std::uint64_t virtualAddr, std::uint8_t byte);

    mutable std::mutex mutex_;
    // Serializes flushes so an older snapshot never overwrites a newer one.
    // Lock order: flushMutex_ before mutex_.
    std::mutex flushMutex_;
    std::size_t maxOverallMem_ = 0;
    std::size_t memPerFrame_ = 64;
    std::vector<std::uint8_t> ram_;
    std::vector<Frame> frames_;
    std::unordered_map<int, ProcessMemory> processes_;
    std::uint64_t accessCounter_ = 0;
    std::uint64_t numPagedIn_ = 0;
    std::uint64_t numPagedOut_ = 0;
    BackingStore backingStore_;
};
