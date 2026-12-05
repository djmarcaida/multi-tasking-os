#include "src/MemoryManager.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << "\n";
    }
}

std::string readFileText(const std::string& path) {
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

}  // namespace

int main() {
    const std::string testStore = "test-backing-store.txt";

    // 1. Lazy allocation + demand zeroing + bounds checks
    {
        MemoryManager mm(testStore);
        mm.initialize(256, 64);  // 4 frames
        mm.registerProcess(1, "p01", 256);

        MemoryStats s = mm.getStats();
        check(s.totalMemoryBytes == 256, "total memory should be 256");
        check(s.usedMemoryBytes == 0, "lazy allocation: 0 bytes used before first access");
        check(s.freeMemoryBytes == 256, "lazy allocation: all 256 bytes free");
        check(s.numPagedIn == 0 && s.numPagedOut == 0, "no paging before first access");

        std::uint16_t val = 999;
        check(mm.readUint16(1, 0x40, val) == MemResult::Ok, "read in-bounds should succeed");
        check(val == 0, "uninitialized memory must return 0");
        check(mm.getProcessResidentBytes(1) == 64, "1 frame (64B) resident after first touch");

        // Bounds checks (valid range for uint16 in 256B process is [0, 254])
        check(mm.readUint16(1, 254, val) == MemResult::Ok, "addr 254 (bytes 254..255) is valid");
        check(mm.readUint16(1, 255, val) == MemResult::AccessViolation, "addr 255 overflows 256B");
        check(mm.writeUint16(1, 256, 42) == MemResult::AccessViolation, "addr 256 is out of bounds");
        check(mm.writeUint16(1, 0xFFFFFFFFULL, 42) == MemResult::AccessViolation, "huge addr fails safely");
    }

    // 2. LRU eviction, backing store text persistence, reload integrity, and release
    {
        MemoryManager mm(testStore);
        mm.initialize(128, 64);  // Only 2 physical frames!
        mm.registerProcess(1, "p01", 256);
        mm.registerProcess(2, "p02", 256);

        check(mm.writeUint16(1, 0x00, 1234) == MemResult::Ok, "p01 write page 0");
        check(mm.writeUint16(1, 0x40, 5678) == MemResult::Ok, "p01 write page 1");
        check(mm.getStats().usedMemoryBytes == 128, "2 frames occupied");
        check(mm.getStats().numPagedOut == 0, "no evictions yet");

        // Touch p01 page 0 again so p01 page 1 becomes LRU
        std::uint16_t tmp = 0;
        check(mm.readUint16(1, 0x00, tmp) == MemResult::Ok && tmp == 1234, "p01 page 0 hit");

        // p02 page 0 forces eviction of p01 page 1 to backing store
        check(mm.writeUint16(2, 0x00, 9999) == MemResult::Ok, "p02 write page 0 triggers eviction");
        MemoryStats s = mm.getStats();
        check(s.numPagedOut == 1, "expected 1 page out");
        check(s.numPagedIn == 3, "expected 3 pages in");
        check(s.usedMemoryBytes + s.freeMemoryBytes == s.totalMemoryBytes, "used + free == total");

        // Page faults must not rewrite the file themselves (that serialized every core
        // on disk I/O); the file catches up on the next flush.
        check(readFileText(testStore).find("PID:") == std::string::npos,
              "eviction alone must not rewrite the backing store file");
        mm.flushBackingStore();
        const std::string storeText = readFileText(testStore);
        check(storeText.find("PID: 1 | Process: p01 | Page: 1") != std::string::npos,
              "backing store text file must record evicted p01 page 1 after flush");
        // 5678 = 0x162E, stored little-endian at the start of page 1.
        check(storeText.find("PID: 1 | Process: p01 | Page: 1 | Bytes: 2E 16 00 00") != std::string::npos,
              "page bytes must be written as uppercase two-digit hex");
        check(storeText.rfind("# CSOPESY Backing Store (1 page(s) stored)\n", 0) == 0,
              "file must start with the page-count header");

        // Reload p01 page 1 from backing store and verify data survived intact
        std::uint16_t reloaded = 0;
        check(mm.readUint16(1, 0x40, reloaded) == MemResult::Ok, "reload p01 page 1");
        check(reloaded == 5678, "reloaded value must match 5678, got " + std::to_string(reloaded));

        // Release p01 and p02 and confirm all frames + backing store are clean
        mm.releaseProcessMemory(1);
        mm.releaseProcessMemory(2);
        s = mm.getStats();
        check(s.usedMemoryBytes == 0 && s.freeMemoryBytes == 128, "all frames freed after release");
        mm.flushBackingStore();
        check(readFileText(testStore).find("PID:") == std::string::npos,
              "backing store must have no lingering pages after release");

        // A flush with nothing changed since the last one must not touch the file.
        std::error_code ec;
        std::filesystem::remove(testStore, ec);
        mm.flushBackingStore();
        check(!std::filesystem::exists(testStore), "flush with no changes must not rewrite the file");
    }

    // 3. Cross-page unaligned uint16 access AND extreme 1-frame thrashing
    {
        MemoryManager mm(testStore);
        mm.initialize(64, 64);  // Extreme: only 1 physical frame in the entire OS!
        mm.registerProcess(1, "solo", 256);

        // Address 63 spans byte 63 (page 0) and byte 64 (page 1)!
        check(mm.writeUint16(1, 63, 0xABCD) == MemResult::Ok, "cross-page write on 1-frame system");
        std::uint16_t got = 0;
        check(mm.readUint16(1, 63, got) == MemResult::Ok, "cross-page read on 1-frame system");
        check(got == 0xABCD, "cross-page value must match 0xABCD");
        check(mm.getStats().numPagedOut >= 2, "1-frame cross-page access must page out cleanly");
    }

    std::error_code ec;
    std::filesystem::remove(testStore, ec);

    if (failures == 0) {
        std::cout << "All memory tests passed.\n";
    }
    return failures == 0 ? 0 : 1;
}
