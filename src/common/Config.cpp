#include "Config.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <limits>
#include <sstream>
#include <unordered_map>

namespace csopesy {

namespace {

constexpr uint64_t kMaxUint32 = 4294967296ULL; // 2^32

std::string stripQuotes(const std::string& s) {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

bool parseUint64(const std::string& raw, uint64_t& out) {
    if (raw.empty() || !std::all_of(raw.begin(), raw.end(), [](unsigned char c) { return std::isdigit(c); })) {
        return false;
    }
    try {
        size_t idx = 0;
        unsigned long long val = std::stoull(raw, &idx, 10);
        if (idx != raw.size()) {
            return false;
        }
        out = static_cast<uint64_t>(val);
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace

bool Config::isValidMemorySize(size_t bytes) {
    if (bytes < kMinMemoryBytes || bytes > kMaxMemoryBytes) {
        return false;
    }
    return (bytes & (bytes - 1)) == 0;
}

bool Config::loadFromFile(const std::string& path, Config& outConfig, std::string& outError) {
    std::ifstream file(path);
    if (!file.is_open()) {
        outError = "Failed to open config file: " + path;
        return false;
    }

    std::unordered_map<std::string, std::string> kv;
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream iss(line);
        std::string key;
        std::string value;
        if (!(iss >> key >> value)) {
            continue;
        }
        kv[key] = stripQuotes(value);
    }

    const char* requiredKeys[] = {
        "num-cpu",
        "scheduler",
        "quantum-cycles",
        "batch-process-freq",
        "min-ins",
        "max-ins",
        "delays-per-exec",
        "max-overall-mem",
        "mem-per-frame",
        "min-mem-per-proc",
        "max-mem-per-proc"
    };

    for (const char* key : requiredKeys) {
        if (kv.find(key) == kv.end()) {
            outError = std::string("Missing config parameter: ") + key;
            return false;
        }
    }

    Config cfg;
    uint64_t num = 0;

    if (!parseUint64(kv["num-cpu"], num) || num < 1 || num > 128) {
        outError = "num-cpu must be in [1, 128]";
        return false;
    }
    cfg.numCpu = static_cast<uint32_t>(num);

    const std::string& sched = kv["scheduler"];
    if (sched == "fcfs") {
        cfg.scheduler = SchedulerType::FCFS;
    } else if (sched == "rr") {
        cfg.scheduler = SchedulerType::RR;
    } else {
        outError = "scheduler must be \"fcfs\" or \"rr\"";
        return false;
    }

    if (!parseUint64(kv["quantum-cycles"], cfg.quantumCycles) || cfg.quantumCycles < 1 || cfg.quantumCycles > kMaxUint32) {
        outError = "quantum-cycles must be in [1, 2^32]";
        return false;
    }

    if (!parseUint64(kv["batch-process-freq"], cfg.batchProcessFreq) || cfg.batchProcessFreq < 1 || cfg.batchProcessFreq > kMaxUint32) {
        outError = "batch-process-freq must be in [1, 2^32]";
        return false;
    }

    if (!parseUint64(kv["min-ins"], cfg.minIns) || cfg.minIns < 1 || cfg.minIns > kMaxUint32) {
        outError = "min-ins must be in [1, 2^32]";
        return false;
    }

    if (!parseUint64(kv["max-ins"], cfg.maxIns) || cfg.maxIns < 1 || cfg.maxIns > kMaxUint32 || cfg.maxIns < cfg.minIns) {
        outError = "max-ins must be in [min-ins, 2^32]";
        return false;
    }

    if (!parseUint64(kv["delays-per-exec"], cfg.delaysPerExec) || cfg.delaysPerExec > kMaxUint32) {
        outError = "delays-per-exec must be in [0, 2^32]";
        return false;
    }

    auto parseMem = [&](const std::string& key, size_t& target) -> bool {
        uint64_t val = 0;
        if (!parseUint64(kv[key], val) || !isValidMemorySize(static_cast<size_t>(val))) {
            outError = key + " must be a power of 2 in [64, 65536]";
            return false;
        }
        target = static_cast<size_t>(val);
        return true;
    };

    if (!parseMem("max-overall-mem", cfg.maxOverallMem) ||
        !parseMem("mem-per-frame", cfg.memPerFrame) ||
        !parseMem("min-mem-per-proc", cfg.minMemPerProc) ||
        !parseMem("max-mem-per-proc", cfg.maxMemPerProc)) {
        return false;
    }

    if (cfg.memPerFrame > cfg.maxOverallMem) {
        outError = "mem-per-frame cannot exceed max-overall-mem";
        return false;
    }

    if (cfg.minMemPerProc > cfg.maxMemPerProc) {
        outError = "min-mem-per-proc cannot exceed max-mem-per-proc";
        return false;
    }

    outConfig = cfg;
    return true;
}

} // namespace csopesy
