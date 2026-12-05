#include "Config.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <unordered_set>

namespace {

constexpr std::uint64_t kMaxValue = 4294967296ULL;  // 2^32

std::string stripQuotes(std::string value) {
    if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') &&
        value.back() == value.front()) {
        value = value.substr(1, value.size() - 2);
    }
    return value;
}

std::string toLower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool parseRange(const std::string& key, const std::string& raw, std::uint64_t min, std::uint64_t max,
                std::uint64_t& out, std::string& error) {
    const std::string value = stripQuotes(raw);
    if (value.empty() || !std::all_of(value.begin(), value.end(),
                                      [](unsigned char c) { return std::isdigit(c); })) {
        error = "Invalid value for " + key + ": '" + raw + "' (expected a whole number).";
        return false;
    }
    std::uint64_t parsed = 0;
    for (char c : value) {
        parsed = parsed * 10 + static_cast<std::uint64_t>(c - '0');
        if (parsed > max) break;
    }
    if (parsed < min || parsed > max) {
        error = key + " must be in [" + std::to_string(min) + ", " + std::to_string(max) +
                "], got " + value + ".";
        return false;
    }
    out = parsed;
    return true;
}

bool parseMemorySizeRange(const std::string& raw, std::size_t minBytes, std::size_t& out) {
    const std::string value = stripQuotes(raw);
    if (value.empty() || !std::all_of(value.begin(), value.end(),
                                      [](unsigned char c) { return std::isdigit(c); })) {
        return false;
    }
    std::uint64_t parsed = 0;
    for (char c : value) {
        parsed = parsed * 10 + static_cast<std::uint64_t>(c - '0');
        if (parsed > kMaxMemoryBytes) return false;
    }
    const std::size_t bytes = static_cast<std::size_t>(parsed);
    if (bytes < minBytes || bytes > kMaxMemoryBytes || (bytes & (bytes - 1)) != 0) {
        return false;
    }
    out = bytes;
    return true;
}

}  // namespace

bool isValidMemorySize(std::size_t bytes) {
    if (bytes < kMinMemoryBytes || bytes > kMaxMemoryBytes) {
        return false;
    }
    return (bytes & (bytes - 1)) == 0;
}

bool parseMemorySize(const std::string& raw, std::size_t& out) {
    return parseMemorySizeRange(raw, kMinMemoryBytes, out);
}

std::string toString(SchedulerType type) {
    return type == SchedulerType::RR ? "rr" : "fcfs";
}

bool loadConfig(const std::string& path, Config& out, std::string& error,
                std::vector<std::string>& warnings) {
    std::ifstream file(path);
    if (!file) {
        error = "Could not open " + path + ".";
        return false;
    }

    Config config;
    std::unordered_set<std::string> seen;
    std::string key;
    std::string value;
    while (file >> key) {
        if (!(file >> value)) {
            error = "Missing value for " + key + ".";
            return false;
        }
        key = toLower(key);
        std::uint64_t number = 0;
        if (key == "num-cpu") {
            if (!parseRange(key, value, 1, 128, number, error)) return false;
            config.numCpu = static_cast<std::uint32_t>(number);
            seen.insert("num-cpu");
        } else if (key == "scheduler") {
            const std::string name = toLower(stripQuotes(value));
            if (name == "fcfs") {
                config.scheduler = SchedulerType::FCFS;
            } else if (name == "rr") {
                config.scheduler = SchedulerType::RR;
            } else {
                error = "scheduler must be \"fcfs\" or \"rr\", got " + value + ".";
                return false;
            }
            seen.insert("scheduler");
        } else if (key == "quantum-cycles") {
            if (!parseRange(key, value, 0, kMaxValue, config.quantumCycles, error)) return false;
            seen.insert("quantum-cycles");
        } else if (key == "batch-process-freq") {
            if (!parseRange(key, value, 1, kMaxValue, config.batchProcessFreq, error)) return false;
            seen.insert("batch-process-freq");
        } else if (key == "min-ins") {
            if (!parseRange(key, value, 1, kMaxValue, config.minIns, error)) return false;
            seen.insert("min-ins");
        } else if (key == "max-ins") {
            if (!parseRange(key, value, 1, kMaxValue, config.maxIns, error)) return false;
            seen.insert("max-ins");
        } else if (key == "delay-per-exec" || key == "delays-per-exec") {
            if (!parseRange(key, value, 0, kMaxValue, config.delayPerExec, error)) return false;
            seen.insert("delay-per-exec");
        } else if (key == "max-overall-mem") {
            if (!parseMemorySizeRange(value, kMinConfigMemoryBytes, config.maxOverallMem)) {
                error = "max-overall-mem must be a power of 2 in [8, 65536], got " + value + ".";
                return false;
            }
            seen.insert("max-overall-mem");
        } else if (key == "mem-per-frame") {
            if (!parseMemorySizeRange(value, kMinConfigMemoryBytes, config.memPerFrame)) {
                error = "mem-per-frame must be a power of 2 in [8, 65536], got " + value + ".";
                return false;
            }
            seen.insert("mem-per-frame");
        } else if (key == "min-mem-per-proc") {
            if (!parseMemorySizeRange(value, kMinConfigMemoryBytes, config.minMemPerProc)) {
                error = "min-mem-per-proc must be a power of 2 in [8, 65536], got " + value + ".";
                return false;
            }
            seen.insert("min-mem-per-proc");
        } else if (key == "max-mem-per-proc") {
            if (!parseMemorySizeRange(value, kMinConfigMemoryBytes, config.maxMemPerProc)) {
                error = "max-mem-per-proc must be a power of 2 in [8, 65536], got " + value + ".";
                return false;
            }
            seen.insert("max-mem-per-proc");
        } else if (key == "tick-ms") {
            if (!parseRange(key, value, 0, 60000, config.tickMs, error)) return false;
        } else {
            warnings.push_back("Ignoring unknown config key '" + key + "'.");
        }
    }

    const char* requiredKeys[] = {
        "num-cpu",          "scheduler",        "quantum-cycles", "batch-process-freq",
        "min-ins",          "max-ins",          "delay-per-exec", "max-overall-mem",
        "mem-per-frame",    "min-mem-per-proc", "max-mem-per-proc",
    };
    for (const char* req : requiredKeys) {
        if (!seen.count(req)) {
            error = std::string("Missing required config key: ") + req + ".";
            return false;
        }
    }

    if (config.scheduler == SchedulerType::RR && config.quantumCycles < 1) {
        error = "quantum-cycles must be in [1, 4294967296] when scheduler is \"rr\", got 0.";
        return false;
    }
    if (config.minIns > config.maxIns) {
        error = "min-ins (" + std::to_string(config.minIns) + ") cannot exceed max-ins (" +
                std::to_string(config.maxIns) + ").";
        return false;
    }
    if (config.memPerFrame > config.maxOverallMem) {
        error = "mem-per-frame (" + std::to_string(config.memPerFrame) +
                ") cannot exceed max-overall-mem (" + std::to_string(config.maxOverallMem) + ").";
        return false;
    }
    if (config.minMemPerProc > config.maxMemPerProc) {
        error = "min-mem-per-proc (" + std::to_string(config.minMemPerProc) +
                ") cannot exceed max-mem-per-proc (" + std::to_string(config.maxMemPerProc) + ").";
        return false;
    }

    out = config;
    return true;
}
