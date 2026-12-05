#include "Console.h"

#include "InstructionParser.h"
#include "Utils.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {

const char* const kGreen = "32";
const char* const kYellow = "33";
const char* const kCyan = "36";
const char* const kRed = "31";

const std::string kPrompt = "root:\\> ";
const std::string kDivider(50, '-');
const std::string kSmiDivider(44, '-');
const std::string kSmiEquals(44, '=');
const std::string kLastUpdated = "12-02-2026";
const std::vector<std::string> kDevelopers = {
    "Choa, Bryan Erving",
    "Descalzo, Alberto Miguel",
    "La Madrid, Elkan Ainer",
    "Marcaida, Duncan Joseph",
};

// 5-row glyphs for the banner letters.
const std::vector<std::vector<std::string>> kBannerGlyphs = {
    {"  ____ ", " / ___|", "| |    ", "| |___ ", " \\____|"},  // C
    {" ____  ", "/ ___| ", "\\___ \\ ", " ___) |", "|____/ "},  // S
    {"  ___  ", " / _ \\ ", "| | | |", "| |_| |", " \\___/ "},  // O
    {" ____  ", "|  _ \\ ", "| |_) |", "|  __/ ", "|_|    "},  // P
    {" _____ ", "| ____|", "|  _|  ", "| |___ ", "|_____|"},  // E
    {" ____  ", "/ ___| ", "\\___ \\ ", " ___) |", "|____/ "},  // S
    {"__   __", "\\ \\ / /", " \\ V / ", "  | |  ", "  |_|  "},  // Y
};

std::string trim(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    std::size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::vector<std::string> tokenize(const std::string& line) {
    std::istringstream in(line);
    std::vector<std::string> tokens;
    std::string token;
    while (in >> token) tokens.push_back(token);
    return tokens;
}

std::string formatPercent(double value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << value;
    std::string text = out.str();
    text.erase(text.find_last_not_of('0') + 1);
    if (!text.empty() && text.back() == '.') text.pop_back();
    return text;
}

// Consumes one whitespace-delimited token starting at `pos` in `line`.
bool consumeToken(const std::string& line, std::size_t& pos, std::string& outTok) {
    while (pos < line.size() && std::isspace(static_cast<unsigned char>(line[pos]))) ++pos;
    if (pos >= line.size()) return false;
    const std::size_t start = pos;
    while (pos < line.size() && !std::isspace(static_cast<unsigned char>(line[pos]))) ++pos;
    outTok = line.substr(start, pos - start);
    return true;
}

std::string unescapeInstructionString(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size()) {
            const char next = raw[i + 1];
            if (next == '"' || next == '\\') {
                out.push_back(next);
                ++i;
                continue;
            }
        }
        out.push_back(raw[i]);
    }
    return out;
}

}  // namespace

Console::Console(std::string exeDir, bool useColor)
    : exeDir_(std::move(exeDir)), useColor_(useColor) {}

void Console::run() {
    clearScreen();
    printHeader();
    std::string line;
    while (true) {
        std::cout << kPrompt << std::flush;
        if (!std::getline(std::cin, line)) break;
        const auto args = tokenize(line);
        if (args.empty()) continue;
        if (!handleMainCommand(line, args)) break;
    }
    if (scheduler_) scheduler_->stop();
}

bool Console::handleMainCommand(const std::string& rawLine, const std::vector<std::string>& args) {
    const std::string& command = args[0];

    if (command == "exit") {
        std::cout << "Terminating console...\n";
        return false;
    }
    if (command == "initialize") {
        initialize();
        return true;
    }
    if (!scheduler_) {
        std::cout << "Please run 'initialize' first. Only 'initialize' and 'exit' are available.\n";
        return true;
    }

    if (command == "screen") {
        screenCommand(rawLine, args);
    } else if (command == "screen-ls") {
        std::cout << utilizationReport();
    } else if (command == "scheduler-start" || command == "scheduler-test" ||
               command == "scheduler_start") {
        if (scheduler_->generating()) {
            std::cout << "Scheduler is already generating processes.\n";
        } else {
            scheduler_->startGenerating();
            std::cout << "Started generating a process every " << config_.batchProcessFreq
                      << " CPU cycle(s).\n";
        }
    } else if (command == "scheduler-stop") {
        if (!scheduler_->generating()) {
            std::cout << "Scheduler is not generating processes.\n";
        } else {
            scheduler_->stopGenerating();
            std::cout << "Stopped generating processes.\n";
        }
    } else if (command == "report-util") {
        reportUtil();
    } else if (command == "process-smi") {
        printGlobalProcessSmi();
    } else if (command == "vmstat") {
        printVmstat();
    } else if (command == "clear") {
        clearScreen();
        printHeader();
    } else if (command == "help") {
        printHelp();
    } else {
        std::cout << "Unknown command: " << command << ". Type 'help' to see available commands.\n";
    }
    return true;
}

void Console::initialize() {
    if (scheduler_) {
        std::cout << "Already initialized.\n";
        return;
    }

    std::vector<std::string> candidates = {"config.txt"};
    if (!exeDir_.empty()) {
        candidates.push_back((std::filesystem::path(exeDir_) / "config.txt").string());
    }

    std::string path;
    for (const auto& candidate : candidates) {
        if (std::filesystem::exists(candidate)) {
            path = candidate;
            break;
        }
    }
    if (path.empty()) {
        std::cout << color("Error: config.txt not found in the current directory.", kRed) << "\n";
        return;
    }

    std::string error;
    std::vector<std::string> warnings;
    if (!loadConfig(path, config_, error, warnings)) {
        std::cout << color("Error: " + error, kRed) << "\n";
        return;
    }
    for (const auto& warning : warnings) {
        std::cout << "Warning: " << warning << "\n";
    }

    scheduler_ = std::make_unique<Scheduler>(config_);
    scheduler_->start();

    std::cout << "Loaded " << std::filesystem::absolute(path).string() << "\n"
              << "  num-cpu            " << config_.numCpu << "\n"
              << "  scheduler          " << toString(config_.scheduler) << "\n"
              << "  quantum-cycles     " << config_.quantumCycles << "\n"
              << "  batch-process-freq " << config_.batchProcessFreq << "\n"
              << "  min-ins            " << config_.minIns << "\n"
              << "  max-ins            " << config_.maxIns << "\n"
              << "  delays-per-exec    " << config_.delayPerExec << "\n"
              << "  max-overall-mem    " << config_.maxOverallMem << "\n"
              << "  mem-per-frame      " << config_.memPerFrame << "\n"
              << "  min-mem-per-proc   " << config_.minMemPerProc << "\n"
              << "  max-mem-per-proc   " << config_.maxMemPerProc << "\n"
              << color("Processor initialized. Scheduler is running.", kGreen) << "\n";
}

void Console::screenCommand(const std::string& rawLine, const std::vector<std::string>& args) {
    const std::string flag = args.size() > 1 ? args[1] : "";

    if (flag == "-ls" && args.size() == 2) {
        std::cout << utilizationReport();
        return;
    }

    if (flag == "-s") {
        if (args.size() != 3 && args.size() != 4) {
            std::cout << "invalid memory allocation\n";
            return;
        }
        const std::string& name = args[2];
        std::size_t memSize = config_.minMemPerProc;
        if (args.size() == 4 && !parseMemorySize(args[3], memSize)) {
            std::cout << "invalid memory allocation\n";
            return;
        }
        auto process = scheduler_->createProcess(name, memSize);
        if (!process) {
            std::cout << "Process " << name << " already exists.\n";
            return;
        }
        attach(process);
        return;
    }

    if (flag == "-c") {
        const std::string trimmed = trim(rawLine);
        std::size_t pos = 0;
        std::string cmdTok, flagTok, name;
        if (!consumeToken(trimmed, pos, cmdTok) || !consumeToken(trimmed, pos, flagTok) ||
            !consumeToken(trimmed, pos, name)) {
            std::cout << "invalid command\n";
            return;
        }

        std::string rest = trim(trimmed.substr(pos));
        if (rest.empty()) {
            std::cout << "invalid command\n";
            return;
        }

        bool hasExplicitMem = false;
        std::size_t memSize = config_.maxMemPerProc;
        if (rest.front() != '"') {
            hasExplicitMem = true;
            std::string memTok;
            if (!consumeToken(trimmed, pos, memTok)) {
                std::cout << "invalid command\n";
                return;
            }
            if (!parseMemorySize(memTok, memSize)) {
                std::cout << "invalid memory allocation\n";
                return;
            }
            rest = trim(trimmed.substr(pos));
        }

        if (rest.size() < 2 || rest.front() != '"' || rest.back() != '"') {
            std::cout << "invalid command\n";
            return;
        }

        const std::string rawInstructions = unescapeInstructionString(rest.substr(1, rest.size() - 2));
        ParsedProgram parsed;
        std::string parseError;
        if (!parseInstructions(rawInstructions, parsed, parseError)) {
            std::cout << "invalid command\n";
            return;
        }

        if (!hasExplicitMem) {
            std::uint64_t requiredBytes = std::max<std::uint64_t>(config_.maxMemPerProc, kSymbolTableBytes);
            for (const auto& ins : parsed.instructions) {
                if ((ins.op == OpCode::Read || ins.op == OpCode::Write) &&
                    ins.address <= kMaxMemoryBytes - 2) {
                    requiredBytes = std::max<std::uint64_t>(requiredBytes, ins.address + 2);
                }
            }
            memSize = kMinMemoryBytes;
            while (memSize < requiredBytes && memSize < kMaxMemoryBytes) {
                memSize <<= 1;
            }
        }

        auto process = scheduler_->createCustomProcess(name, memSize, std::move(parsed));
        if (!process) {
            std::cout << "Process " << name << " already exists.\n";
            return;
        }
        attach(process);
        return;
    }

    if (flag == "-r" && args.size() == 3) {
        const std::string& name = args[2];
        auto process = scheduler_->find(name);
        if (process && process->state() == ProcessState::TerminatedViolation) {
            const ProcessInfo info = process->info();
            std::cout << "Process " << name
                      << " shut down due to memory access violation error that occurred at "
                      << info.violationTime << ". " << info.violationAddress << " invalid.\n";
            return;
        }
        if (!process || (process->state() == ProcessState::Finished && !process->isCustom())) {
            std::cout << "Process " << name << " not found.\n";
            return;
        }
        attach(process);
        return;
    }

    std::cout << "Usage: screen -s <name> <mem_size> | screen -c <name> <mem_size> \"<instructions>\" "
                 "| screen -r <name> | screen -ls\n";
}

void Console::attach(const std::shared_ptr<Process>& process) {
    clearScreen();
    printProcessSmi(*process);

    std::string line;
    while (true) {
        std::cout << "\n" << kPrompt << std::flush;
        if (!std::getline(std::cin, line)) break;
        const auto args = tokenize(line);
        if (args.empty()) continue;
        if (args[0] == "exit") break;
        if (args[0] == "process-smi") {
            std::cout << "\n";
            printProcessSmi(*process);
        } else {
            std::cout << "Unknown command: " << args[0] << ". Available: process-smi, exit\n";
        }
    }

    clearScreen();
    printHeader();
}

void Console::reportUtil() {
    const std::filesystem::path path = std::filesystem::absolute("csopesy-log.txt");
    std::ofstream file(path);
    if (!file) {
        std::cout << color("Error: could not write " + path.string(), kRed) << "\n";
        return;
    }
    file << utilizationReport();
    std::cout << "Report generated at " << path.string() << "!\n";
}

void Console::printHeader() const {
    std::string banner;
    for (std::size_t row = 0; row < kBannerGlyphs[0].size(); ++row) {
        for (const auto& glyph : kBannerGlyphs) banner += glyph[row];
        banner += "\n";
    }
    std::cout << color(banner, kCyan) << kDivider << "\n"
              << color("Welcome to CSOPESY Emulator!", kGreen) << "\n\n"
              << "Developers:\n";
    for (const auto& developer : kDevelopers) std::cout << developer << "\n";
    std::cout << "\nLast updated: " << color(kLastUpdated, kYellow) << "\n"
              << kDivider << "\n\n";
}

void Console::printHelp() const {
    std::cout << "initialize                                    read config.txt and start the OS emulator\n"
              << "screen -s <name> <mem_size>                   create a process and attach to its screen\n"
              << "screen -c <name> <mem_size> \"<instructions>\"  create a process with 1-50 custom instructions\n"
              << "screen -r <name>                              re-attach to a running process\n"
              << "screen -ls                                    show CPU utilization and running/finished processes\n"
              << "scheduler-start                               generate a process every batch-process-freq cycles\n"
              << "scheduler-stop                                stop generating dummy processes\n"
              << "report-util                                   save the screen -ls report to csopesy-log.txt\n"
              << "process-smi                                   show CPU/memory summary and running processes\n"
              << "vmstat                                        show detailed memory, CPU tick, and paging stats\n"
              << "clear                                         clear the screen\n"
              << "exit                                          terminate the console\n";
}

void Console::printProcessSmi(const Process& process) const {
    const ProcessInfo info = process.info();
    std::cout << "Process name: " << process.name() << "\n"
              << "ID: " << process.id() << "\n"
              << "Memory size: " << info.memorySize << " B\n"
              << "Logs:\n";
    for (const auto& entry : process.logs()) std::cout << entry << "\n";
    std::cout << "\n";
    if (info.state == ProcessState::Finished) {
        std::cout << "Finished!\n";
    } else if (info.state == ProcessState::TerminatedViolation) {
        std::cout << "Process " << process.name()
                  << " shut down due to memory access violation error that occurred at "
                  << info.violationTime << ". " << info.violationAddress << " invalid.\n";
    } else {
        std::cout << "Current instruction line: " << info.executed << "\n"
                  << "Lines of code: " << info.total << "\n";
    }
}

void Console::printGlobalProcessSmi() const {
    const ProcessSmiSnapshot snap = scheduler_->processSmiSnapshot();
    const double cpuUtil = snap.coresTotal ? 100.0 * snap.coresUsed / snap.coresTotal : 0.0;
    const double memUtil = snap.memory.totalMemoryBytes
                               ? 100.0 * static_cast<double>(snap.memory.usedMemoryBytes) /
                                     static_cast<double>(snap.memory.totalMemoryBytes)
                               : 0.0;

    std::cout << kSmiDivider << "\n"
              << "| PROCESS-SMI V01.00 Driver Version: 01.00 |\n"
              << kSmiDivider << "\n"
              << "CPU-Util: " << formatPercent(cpuUtil) << "%\n"
              << "Memory Usage: " << snap.memory.usedMemoryBytes << "B / "
              << snap.memory.totalMemoryBytes << "B\n"
              << "Memory Util: " << formatPercent(memUtil) << "%\n\n"
              << kSmiEquals << "\n"
              << "Running processes and memory usage:\n"
              << kSmiDivider << "\n";
    for (const auto& proc : snap.processes) {
        std::cout << proc.name << " " << proc.memoryBytes << "B\n";
    }
    std::cout << kSmiDivider << "\n";
}

void Console::printVmstat() const {
    const VmstatSnapshot snap = scheduler_->vmstatSnapshot();
    std::cout << std::right
              << std::setw(12) << snap.memory.totalMemoryBytes << " bytes total memory\n"
              << std::setw(12) << snap.memory.usedMemoryBytes << " bytes used memory\n"
              << std::setw(12) << snap.memory.freeMemoryBytes << " bytes free memory\n"
              << std::setw(12) << snap.idleCpuTicks << " idle cpu ticks\n"
              << std::setw(12) << snap.activeCpuTicks << " active cpu ticks\n"
              << std::setw(12) << snap.totalCpuTicks << " total cpu ticks\n"
              << std::setw(12) << snap.memory.numPagedIn << " num paged in\n"
              << std::setw(12) << snap.memory.numPagedOut << " num paged out\n";
}

std::string Console::utilizationReport() const {
    const SystemSnapshot snap = scheduler_->snapshot();
    const double utilization = snap.coresTotal ? 100.0 * snap.coresUsed / snap.coresTotal : 0.0;

    std::size_t nameWidth = 8;
    for (const auto& row : snap.running) nameWidth = std::max(nameWidth, row.name.size());
    for (const auto& row : snap.finished) nameWidth = std::max(nameWidth, row.name.size());

    std::ostringstream out;
    out << "CPU utilization: " << formatPercent(utilization) << "%\n"
        << "Cores used: " << snap.coresUsed << "\n"
        << "Cores available: " << (snap.coresTotal - snap.coresUsed) << "\n\n"
        << kDivider << "\n"
        << "Running processes:\n";
    for (const auto& row : snap.running) {
        out << std::left << std::setw(static_cast<int>(nameWidth)) << row.name << "  ("
            << formatTimestamp(row.timestamp) << ")   Core: " << std::setw(5) << row.core
            << row.executed << " / " << row.total << "\n";
    }
    out << "\nFinished processes:\n";
    for (const auto& row : snap.finished) {
        out << std::left << std::setw(static_cast<int>(nameWidth)) << row.name << "  ("
            << formatTimestamp(row.timestamp) << ")   Finished   " << row.executed << " / "
            << row.total << "\n";
    }
    out << kDivider << "\n";
    return out.str();
}

void Console::clearScreen() const {
    if (useColor_) std::cout << "\x1b[2J\x1b[3J\x1b[H" << std::flush;
}

std::string Console::color(const std::string& text, const char* code) const {
    if (!useColor_) return text;
    return "\x1b[" + std::string(code) + "m" + text + "\x1b[0m";
}
