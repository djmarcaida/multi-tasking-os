#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Text-file backing store ("csopesy-backing-store.txt") for evicted pages.
// Pages live in memory; page operations only mark the store as changed, and the
// owner writes the file with renderIfChanged() + writeFile() so page faults never
// wait on disk I/O.
class BackingStore {
public:
    explicit BackingStore(std::string filePath = "csopesy-backing-store.txt");

    // Drops every page and writes an empty file immediately.
    void reset();
    void writePage(int pid, const std::string& processName, std::size_t virtualPage,
                   const std::vector<std::uint8_t>& data);
    bool readPage(int pid, std::size_t virtualPage, std::vector<std::uint8_t>& outData,
                  bool eraseAfterRead = true);
    void removeProcess(int pid);

    std::size_t storedPageCount() const;
    const std::string& filePath() const { return filePath_; }

    // Returns the file text if pages changed since the last call, and clears the change flag.
    std::optional<std::string> renderIfChanged();
    // Replaces the file with `text` (temp file + rename, so readers never see a partial file).
    void writeFile(const std::string& text) const;

private:
    struct StoredPage {
        std::string processName;
        std::vector<std::uint8_t> bytes;
    };

    std::string render() const;

    std::string filePath_;
    std::map<std::pair<int, std::size_t>, StoredPage> pages_;
    bool changed_ = false;
};
