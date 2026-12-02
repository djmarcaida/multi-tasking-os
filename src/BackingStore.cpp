#include "BackingStore.h"

BackingStore::BackingStore(std::string filePath) : filePath_(std::move(filePath)) {}
void BackingStore::reset() { pages_.clear(); }
void BackingStore::writePage(int, const std::string&, std::size_t, const std::vector<std::uint8_t>&) {}
bool BackingStore::readPage(int, std::size_t, std::vector<std::uint8_t>&, bool) { return false; }
void BackingStore::removeProcess(int) {}
std::size_t BackingStore::storedPageCount() const { return pages_.size(); }
void BackingStore::flushToDisk() const {}
