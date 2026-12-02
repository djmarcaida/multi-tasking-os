#include "Config.h"

bool isValidMemorySize(std::size_t bytes) {
    return bytes >= kMinMemoryBytes && bytes <= kMaxMemoryBytes && (bytes & (bytes - 1)) == 0;
}

bool parseMemorySize(const std::string&, std::size_t&) { return false; }

bool loadConfig(const std::string&, Config&, std::string& error, std::vector<std::string>&) {
    error = "Phase 0 Config stub";
    return false;
}

std::string toString(SchedulerType type) { return type == SchedulerType::RR ? "rr" : "fcfs"; }
