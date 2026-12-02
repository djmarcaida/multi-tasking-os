#include "BackingStore.h"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

BackingStore::BackingStore(std::string filePath) : filePath_(std::move(filePath)) {}

void BackingStore::reset() {
    pages_.clear();
    flushToDisk();
}

void BackingStore::writePage(int pid, const std::string& processName, std::size_t virtualPage,
                             const std::vector<std::uint8_t>& data) {
    pages_[{pid, virtualPage}] = StoredPage{processName, data};
    flushToDisk();
}

bool BackingStore::readPage(int pid, std::size_t virtualPage, std::vector<std::uint8_t>& outData,
                            bool eraseAfterRead) {
    auto it = pages_.find({pid, virtualPage});
    if (it == pages_.end()) {
        return false;
    }
    outData = it->second.bytes;
    if (eraseAfterRead) {
        pages_.erase(it);
        flushToDisk();
    }
    return true;
}

void BackingStore::removeProcess(int pid) {
    bool removedAny = false;
    for (auto it = pages_.begin(); it != pages_.end();) {
        if (it->first.first == pid) {
            it = pages_.erase(it);
            removedAny = true;
        } else {
            ++it;
        }
    }
    if (removedAny) {
        flushToDisk();
    }
}

std::size_t BackingStore::storedPageCount() const {
    return pages_.size();
}

void BackingStore::flushToDisk() const {
    std::ostringstream content;
    content << "# CSOPESY Backing Store (" << pages_.size() << " page(s) stored)\n";
    for (const auto& entry : pages_) {
        const int pid = entry.first.first;
        const std::size_t page = entry.first.second;
        const StoredPage& sp = entry.second;
        content << "PID: " << pid << " | Process: " << sp.processName << " | Page: " << page << " | Bytes:";
        content << std::hex << std::uppercase << std::setfill('0');
        for (std::uint8_t byte : sp.bytes) {
            content << ' ' << std::setw(2) << static_cast<unsigned int>(byte);
        }
        content << std::dec << '\n';
    }

    const std::string text = content.str();
    const std::string tmpPath = filePath_ + ".tmp";

    {
        std::ofstream tmp(tmpPath, std::ios::binary | std::ios::trunc);
        if (tmp) {
            tmp << text;
            tmp.flush();
        }
    }

    std::error_code ec;
    std::filesystem::rename(tmpPath, filePath_, ec);
    if (ec) {
        // Fallback when another viewer briefly holds filePath_ open on Windows.
        std::ofstream direct(filePath_, std::ios::binary | std::ios::trunc);
        if (direct) {
            direct << text;
            direct.flush();
        }
        std::filesystem::remove(tmpPath, ec);
    }
}
