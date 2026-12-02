#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

// Persistent text-file backing store ("csopesy-backing-store.txt") for evicted pages.
class BackingStore {
public:
    explicit BackingStore(std::string filePath = "csopesy-backing-store.txt");

    void reset();
    void writePage(int pid, const std::string& processName, std::size_t virtualPage,
                   const std::vector<std::uint8_t>& data);
    bool readPage(int pid, std::size_t virtualPage, std::vector<std::uint8_t>& outData,
                  bool eraseAfterRead = true);
    void removeProcess(int pid);

    std::size_t storedPageCount() const;
    const std::string& filePath() const { return filePath_; }

private:
    struct StoredPage {
        std::string processName;
        std::vector<std::uint8_t> bytes;
    };

    void flushToDisk() const;

    std::string filePath_;
    std::map<std::pair<int, std::size_t>, StoredPage> pages_;
};
