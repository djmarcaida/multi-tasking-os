#include "Scheduler.h"

Scheduler::Scheduler(const Config& config)
    : config_(config), cores_(config.numCpu), rng_(std::random_device{}()), barrier_(config.numCpu + 1) {}

Scheduler::~Scheduler() { stop(); }
void Scheduler::start() {}
void Scheduler::stop() {}
std::shared_ptr<Process> Scheduler::createProcess(const std::string&, std::size_t) { return nullptr; }
std::shared_ptr<Process> Scheduler::createCustomProcess(const std::string&, std::size_t, ParsedProgram) { return nullptr; }
std::shared_ptr<Process> Scheduler::find(const std::string&) const { return nullptr; }
void Scheduler::startGenerating() {}
void Scheduler::stopGenerating() {}
SystemSnapshot Scheduler::snapshot() const { return {}; }
ProcessSmiSnapshot Scheduler::processSmiSnapshot() const { return {}; }
VmstatSnapshot Scheduler::vmstatSnapshot() const { return {}; }
void Scheduler::clockLoop() {}
void Scheduler::coreLoop(int) {}
std::shared_ptr<Process> Scheduler::createProcessLocked(const std::string&, std::size_t) { return nullptr; }
std::size_t Scheduler::rollBatchMemorySize() { return config_.minMemPerProc; }
std::string Scheduler::nextGeneratedName() { return "p01"; }
void Scheduler::wakeSleepersLocked() {}
void Scheduler::dispatchLocked() {}
void Scheduler::collectLocked() {}
