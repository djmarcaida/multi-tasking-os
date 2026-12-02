#include "MemoryManager.h"

// Phase 0 flat-RAM mock stub so unit tests in other feature branches run in isolation.
// Replaced with full demand paging + LRU eviction on feat/memory-descalzo.

MemoryManager::MemoryManager(std::string backingStorePath)
    : backingStore_(std::move(backingStorePath)) {}

void MemoryManager::initialize(std::size_t maxOverallMem, std::size_t memPerFrame) {
    std::lock_guard<std::mutex> lock(mutex_);
    maxOverallMem_ = maxOverallMem;
    memPerFrame_ = memPerFrame;
    processes_.clear();
}

void MemoryManager::registerProcess(int pid, const std::string& name, std::size_t memSize) {
    std::lock_guard<std::mutex> lock(mutex_);
    ProcessMemory pm;
    pm.name = name;
    pm.memSize = memSize;
    pm.flatFallback.assign(memSize, 0);
    processes_[pid] = std::move(pm);
}

MemResult MemoryManager::readUint16(int pid, std::uint64_t virtualAddr, std::uint16_t& outValue) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = processes_.find(pid);
    if (it == processes_.end() || virtualAddr > it->second.memSize || it->second.memSize - virtualAddr < 2) {
        return MemResult::AccessViolation;
    }
    const auto lo = it->second.flatFallback[static_cast<std::size_t>(virtualAddr)];
    const auto hi = it->second.flatFallback[static_cast<std::size_t>(virtualAddr + 1)];
    outValue = static_cast<std::uint16_t>(lo | (static_cast<std::uint16_t>(hi) << 8));
    return MemResult::Ok;
}

MemResult MemoryManager::writeUint16(int pid, std::uint64_t virtualAddr, std::uint16_t value) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = processes_.find(pid);
    if (it == processes_.end() || virtualAddr > it->second.memSize || it->second.memSize - virtualAddr < 2) {
        return MemResult::AccessViolation;
    }
    it->second.flatFallback[static_cast<std::size_t>(virtualAddr)] = static_cast<std::uint8_t>(value & 0xFFu);
    it->second.flatFallback[static_cast<std::size_t>(virtualAddr + 1)] = static_cast<std::uint8_t>((value >> 8) & 0xFFu);
    return MemResult::Ok;
}

void MemoryManager::releaseProcessMemory(int pid) {
    std::lock_guard<std::mutex> lock(mutex_);
    processes_.erase(pid);
}

std::size_t MemoryManager::getProcessResidentBytes(int) const { return 0; }

MemoryStats MemoryManager::getStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    MemoryStats s;
    s.totalMemoryBytes = maxOverallMem_;
    s.freeMemoryBytes = maxOverallMem_;
    s.frameSizeBytes = memPerFrame_;
    return s;
}

int MemoryManager::ensurePageLoadedLocked(int, ProcessMemory&, std::size_t) { return -1; }
std::uint8_t MemoryManager::readByteLocked(int, ProcessMemory&, std::uint64_t) { return 0; }
void MemoryManager::writeByteLocked(int, ProcessMemory&, std::uint64_t, std::uint8_t) {}
