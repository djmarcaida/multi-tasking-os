#include "MemoryManager.h"

#include <algorithm>
#include <limits>

MemoryManager::MemoryManager(std::string backingStorePath)
    : backingStore_(std::move(backingStorePath)) {}

void MemoryManager::initialize(std::size_t maxOverallMem, std::size_t memPerFrame) {
    std::lock_guard<std::mutex> flushLock(flushMutex_);  // reset() writes the file too
    std::lock_guard<std::mutex> lock(mutex_);
    maxOverallMem_ = maxOverallMem;
    memPerFrame_ = memPerFrame > 0 ? memPerFrame : 64;
    const std::size_t totalFrames = maxOverallMem_ / memPerFrame_;

    ram_.assign(maxOverallMem_, 0);
    frames_.assign(totalFrames, Frame{});
    processes_.clear();
    accessCounter_ = 0;
    numPagedIn_ = 0;
    numPagedOut_ = 0;
    backingStore_.reset();
}

void MemoryManager::registerProcess(int pid, const std::string& name, std::size_t memSize) {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::size_t numPages = std::max<std::size_t>(1, (memSize + memPerFrame_ - 1) / memPerFrame_);
    ProcessMemory pm;
    pm.name = name;
    pm.memSize = memSize;
    pm.pageTable.assign(numPages, PageTableEntry{});
    processes_[pid] = std::move(pm);
}

MemResult MemoryManager::readUint16(int pid, std::uint64_t virtualAddr, std::uint16_t& outValue) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = processes_.find(pid);
    if (it == processes_.end() || frames_.empty()) {
        return MemResult::AccessViolation;
    }
    ProcessMemory& proc = it->second;
    if (virtualAddr > proc.memSize || proc.memSize - virtualAddr < 2) {
        return MemResult::AccessViolation;
    }

    const std::uint8_t lo = readByteLocked(pid, proc, virtualAddr);
    const std::uint8_t hi = readByteLocked(pid, proc, virtualAddr + 1);
    outValue = static_cast<std::uint16_t>(lo | (static_cast<std::uint16_t>(hi) << 8));
    return MemResult::Ok;
}

MemResult MemoryManager::writeUint16(int pid, std::uint64_t virtualAddr, std::uint16_t value) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = processes_.find(pid);
    if (it == processes_.end() || frames_.empty()) {
        return MemResult::AccessViolation;
    }
    ProcessMemory& proc = it->second;
    if (virtualAddr > proc.memSize || proc.memSize - virtualAddr < 2) {
        return MemResult::AccessViolation;
    }

    writeByteLocked(pid, proc, virtualAddr, static_cast<std::uint8_t>(value & 0xFFu));
    writeByteLocked(pid, proc, virtualAddr + 1, static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    return MemResult::Ok;
}

void MemoryManager::releaseProcessMemory(int pid) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (std::size_t i = 0; i < frames_.size(); ++i) {
        if (frames_[i].occupied && frames_[i].ownerPid == pid) {
            frames_[i] = Frame{};
            std::fill_n(ram_.begin() + static_cast<std::ptrdiff_t>(i * memPerFrame_), memPerFrame_, 0);
        }
    }
    backingStore_.removeProcess(pid);
    processes_.erase(pid);
}

std::size_t MemoryManager::getProcessResidentBytes(int pid) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = processes_.find(pid);
    if (it == processes_.end()) {
        return 0;
    }
    std::size_t residentPages = 0;
    for (const auto& pte : it->second.pageTable) {
        if (pte.valid) {
            ++residentPages;
        }
    }
    return residentPages * memPerFrame_;
}

MemoryStats MemoryManager::getStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t usedFrames = 0;
    for (const auto& frame : frames_) {
        if (frame.occupied) {
            ++usedFrames;
        }
    }

    MemoryStats stats;
    stats.totalMemoryBytes = maxOverallMem_;
    stats.frameSizeBytes = memPerFrame_;
    stats.totalFrames = frames_.size();
    stats.usedFrames = usedFrames;
    stats.usedMemoryBytes = usedFrames * memPerFrame_;
    stats.freeMemoryBytes = maxOverallMem_ >= stats.usedMemoryBytes
                                ? maxOverallMem_ - stats.usedMemoryBytes
                                : 0;
    stats.numPagedIn = numPagedIn_;
    stats.numPagedOut = numPagedOut_;
    return stats;
}

void MemoryManager::flushBackingStore() {
    std::lock_guard<std::mutex> flushLock(flushMutex_);
    std::optional<std::string> text;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        text = backingStore_.renderIfChanged();
    }
    if (text) {
        backingStore_.writeFile(*text);
    }
}

int MemoryManager::ensurePageLoadedLocked(int pid, ProcessMemory& proc, std::size_t virtualPage) {
    PageTableEntry& pte = proc.pageTable[virtualPage];
    if (pte.valid && pte.frameId >= 0) {
        frames_[static_cast<std::size_t>(pte.frameId)].lastAccess = ++accessCounter_;
        return pte.frameId;
    }

    // Page fault: look for a free physical frame first.
    int targetFrame = -1;
    for (std::size_t i = 0; i < frames_.size(); ++i) {
        if (!frames_[i].occupied) {
            targetFrame = static_cast<int>(i);
            break;
        }
    }

    // No free frames: evict the least-recently-used (LRU) frame to the backing store.
    if (targetFrame < 0) {
        std::size_t victimIdx = 0;
        std::uint64_t oldest = std::numeric_limits<std::uint64_t>::max();
        for (std::size_t i = 0; i < frames_.size(); ++i) {
            if (frames_[i].lastAccess < oldest) {
                oldest = frames_[i].lastAccess;
                victimIdx = i;
            }
        }

        Frame& victim = frames_[victimIdx];
        const std::size_t victimOffset = victimIdx * memPerFrame_;
        std::vector<std::uint8_t> victimBytes(
            ram_.begin() + static_cast<std::ptrdiff_t>(victimOffset),
            ram_.begin() + static_cast<std::ptrdiff_t>(victimOffset + memPerFrame_));

        auto victimProcIt = processes_.find(victim.ownerPid);
        const std::string victimName = victimProcIt != processes_.end() ? victimProcIt->second.name : "unknown";
        backingStore_.writePage(victim.ownerPid, victimName, victim.virtualPage, victimBytes);

        if (victimProcIt != processes_.end() && victim.virtualPage < victimProcIt->second.pageTable.size()) {
            PageTableEntry& victimPte = victimProcIt->second.pageTable[victim.virtualPage];
            victimPte.valid = false;
            victimPte.inBackingStore = true;
            victimPte.frameId = -1;
        }
        ++numPagedOut_;
        targetFrame = static_cast<int>(victimIdx);
    }

    // Load target page from backing store (if previously evicted) or demand-zero it.
    const std::size_t targetOffset = static_cast<std::size_t>(targetFrame) * memPerFrame_;
    if (pte.inBackingStore) {
        std::vector<std::uint8_t> restored;
        if (backingStore_.readPage(pid, virtualPage, restored, true) && restored.size() == memPerFrame_) {
            std::copy(restored.begin(), restored.end(),
                      ram_.begin() + static_cast<std::ptrdiff_t>(targetOffset));
        } else {
            std::fill_n(ram_.begin() + static_cast<std::ptrdiff_t>(targetOffset), memPerFrame_, 0);
        }
        pte.inBackingStore = false;
    } else {
        std::fill_n(ram_.begin() + static_cast<std::ptrdiff_t>(targetOffset), memPerFrame_, 0);
    }

    frames_[static_cast<std::size_t>(targetFrame)] = Frame{true, pid, virtualPage, ++accessCounter_};
    pte.valid = true;
    pte.frameId = targetFrame;
    ++numPagedIn_;
    return targetFrame;
}

std::uint8_t MemoryManager::readByteLocked(int pid, ProcessMemory& proc, std::uint64_t virtualAddr) {
    const std::size_t vPage = static_cast<std::size_t>(virtualAddr / memPerFrame_);
    const std::size_t offset = static_cast<std::size_t>(virtualAddr % memPerFrame_);
    const int frameId = ensurePageLoadedLocked(pid, proc, vPage);
    return ram_[static_cast<std::size_t>(frameId) * memPerFrame_ + offset];
}

void MemoryManager::writeByteLocked(int pid, ProcessMemory& proc, std::uint64_t virtualAddr, std::uint8_t byte) {
    const std::size_t vPage = static_cast<std::size_t>(virtualAddr / memPerFrame_);
    const std::size_t offset = static_cast<std::size_t>(virtualAddr % memPerFrame_);
    const int frameId = ensurePageLoadedLocked(pid, proc, vPage);
    ram_[static_cast<std::size_t>(frameId) * memPerFrame_ + offset] = byte;
}
