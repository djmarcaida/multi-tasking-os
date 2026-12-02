#pragma once

#include "Config.h"
#include "Scheduler.h"

#include <memory>
#include <string>
#include <vector>

// Entry class: manages the main menu CLI, screen sessions, and memory diagnostics.
class Console {
public:
    Console(std::string exeDir, bool useColor);

    void run();

private:
    bool handleMainCommand(const std::string& rawLine, const std::vector<std::string>& args);

    void initialize();
    void screenCommand(const std::string& rawLine, const std::vector<std::string>& args);
    void attach(const std::shared_ptr<Process>& process);
    void reportUtil();

    void printHeader() const;
    void printHelp() const;
    void printProcessSmi(const Process& process) const;
    void printGlobalProcessSmi() const;
    void printVmstat() const;
    std::string utilizationReport() const;
    void clearScreen() const;
    std::string color(const std::string& text, const char* code) const;

    const std::string exeDir_;
    const bool useColor_;
    Config config_;
    std::unique_ptr<Scheduler> scheduler_;
};
