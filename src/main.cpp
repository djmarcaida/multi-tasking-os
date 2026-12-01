#include "common/Config.hpp"

#include <iostream>
#include <string>

namespace {

void printHeader() {
    std::cout << R"(
  ____ ____   ___  ____  _____ ______   __
 / ___/ ___| / _ \|  _ \| ____/ ___\ \ / /
| |   \___ \| | | | |_) |  _| \___ \\ V / 
| |___ ___) | |_| |  __/| |___ ___) || |  
 \____|____/ \___/|_|   |_____|____/ |_|  
-------------------------------------------
Welcome to CSOPESY Emulator!
Type "initialize" to load config.txt, or "exit" to quit.
-------------------------------------------
)" << '\n';
}

} // namespace

int main() {
    printHeader();

    bool initialized = false;
    csopesy::Config config;
    std::string line;

    while (true) {
        std::cout << "root:\\> ";
        if (!std::getline(std::cin, line)) {
            break;
        }

        if (line == "exit") {
            break;
        }

        if (!initialized) {
            if (line == "initialize") {
                std::string error;
                if (csopesy::Config::loadFromFile("config.txt", config, error)) {
                    initialized = true;
                    std::cout << "Initialized successfully ("
                              << config.numCpu << " CPUs, "
                              << config.maxOverallMem << "B RAM, "
                              << config.memPerFrame << "B/frame).\n";
                    // TODO(Person 1/3/4): Initialize MemoryManager, Scheduler, and ConsoleManager.
                } else {
                    std::cout << "Initialization error: " << error << '\n';
                }
            } else if (!line.empty()) {
                std::cout << "Emulator is not initialized. Please run \"initialize\" first.\n";
            }
            continue;
        }

        // TODO(Person 1): Dispatch commands via ConsoleManager / CommandParser.
        if (!line.empty()) {
            std::cout << "Command \"" << line << "\" recognized (Phase 0 stub).\n";
        }
    }

    return 0;
}
