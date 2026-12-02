#include "Process.h"

Process::Process(int id, std::string name, std::size_t memorySize, std::uint64_t totalLines, std::uint32_t seed)
    : id_(id),
      name_(std::move(name)),
      memorySize_(memorySize),
      createdAt_(std::time(nullptr)),
      totalLines_(totalLines),
      seed_(seed) {}

Process::Process(int id, std::string name, std::size_t memorySize, ParsedProgram program)
    : id_(id),
      name_(std::move(name)),
      memorySize_(memorySize),
      createdAt_(std::time(nullptr)),
      totalLines_(program.totalLines),
      seed_(0),
      program_(std::move(program.instructions)),
      stringPool_(std::move(program.stringPool)),
      loaded_(true) {}

ProcessInfo Process::info() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return {state_, core_, executed_, totalLines_, memorySize_, finishedAt_, violationTime_, violationAddress_};
}

std::vector<std::string> Process::logs() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return logs_;
}

ProcessState Process::state() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

std::uint64_t Process::sleepUntil() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sleepUntil_;
}

void Process::markDispatched(int core) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_ = ProcessState::Running;
    core_ = core;
}

void Process::markReady() {
    std::lock_guard<std::mutex> lock(mutex_);
    state_ = ProcessState::Ready;
    core_ = -1;
}

void Process::runTick(int, std::uint64_t, std::uint64_t, MemoryManager&) {}
void Process::load() {}
void Process::executeNext(int, std::uint64_t, MemoryManager&) {}
void Process::execute(const Instruction&, int, std::uint64_t, MemoryManager&) {}
bool Process::readVar(std::uint8_t, MemoryManager&, std::uint16_t&) { return false; }
bool Process::writeVar(std::uint8_t, std::uint16_t, MemoryManager&) { return false; }
bool Process::readOperand(const Operand&, MemoryManager&, std::uint16_t&) { return false; }
void Process::failMemoryViolation(const Instruction&) {}
void Process::finish() {}
