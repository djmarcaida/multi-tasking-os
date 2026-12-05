#include "BackingStore.h"

#include <filesystem>
#include <fstream>

BackingStore::BackingStore(std::string filePath) : filePath_(std::move(filePath)) {}

void BackingStore::reset() {
    pages_.clear();
    changed_ = false;
    writeFile(render());
}

void BackingStore::writePage(int pid, const std::string& processName, std::size_t virtualPage,
                             const std::vector<std::uint8_t>& data) {
    pages_[{pid, virtualPage}] = StoredPage{processName, data};
    changed_ = true;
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
        changed_ = true;
    }
    return true;
}

void BackingStore::removeProcess(int pid) {
    for (auto it = pages_.begin(); it != pages_.end();) {
        if (it->first.first == pid) {
            it = pages_.erase(it);
            changed_ = true;
        } else {
            ++it;
        }
    }
}

std::size_t BackingStore::storedPageCount() const {
    return pages_.size();
}

std::optional<std::string> BackingStore::renderIfChanged() {
    if (!changed_) {
        return std::nullopt;
    }
    changed_ = false;
    return render();
}

// Builds the text by hand rather than with iostream manipulators: with large frames the
// store holds megabytes of page bytes, and per-byte stream formatting made flushes slow.
std::string BackingStore::render() const {
    static constexpr char kHex[] = "0123456789ABCDEF";

    std::size_t byteCount = 0;
    for (const auto& entry : pages_) byteCount += entry.second.bytes.size();

    std::string text;
    text.reserve(64 + pages_.size() * 64 + byteCount * 3);
    text += "# CSOPESY Backing Store (" + std::to_string(pages_.size()) + " page(s) stored)\n";
    for (const auto& entry : pages_) {
        const StoredPage& sp = entry.second;
        text += "PID: " + std::to_string(entry.first.first) + " | Process: " + sp.processName +
                " | Page: " + std::to_string(entry.first.second) + " | Bytes:";
        for (std::uint8_t byte : sp.bytes) {
            text += ' ';
            text += kHex[byte >> 4];
            text += kHex[byte & 0x0F];
        }
        text += '\n';
    }
    return text;
}

void BackingStore::writeFile(const std::string& text) const {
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
