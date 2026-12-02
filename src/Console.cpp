#include "Console.h"

Console::Console(std::string exeDir, bool useColor) : exeDir_(std::move(exeDir)), useColor_(useColor) {}
void Console::run() {}
bool Console::handleMainCommand(const std::string&, const std::vector<std::string>&) { return false; }
void Console::initialize() {}
void Console::screenCommand(const std::string&, const std::vector<std::string>&) {}
void Console::attach(const std::shared_ptr<Process>&) {}
void Console::reportUtil() {}
void Console::printHeader() const {}
void Console::printHelp() const {}
void Console::printProcessSmi(const Process&) const {}
void Console::printGlobalProcessSmi() const {}
void Console::printVmstat() const {}
std::string Console::utilizationReport() const { return {}; }
void Console::clearScreen() const {}
std::string Console::color(const std::string& text, const char*) const { return text; }
