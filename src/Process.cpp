#include "Process.h"

#include "Utils.h"

#include <algorithm>
#include <limits>

namespace {

constexpr std::int64_t kUint16Max = std::numeric_limits<std::uint16_t>::max();

std::uint16_t clampUint16(std::int64_t value) {
    return static_cast<std::uint16_t>(std::clamp<std::int64_t>(value, 0, kUint16Max));
}

}  // namespace

Process::Process(int id, std::string name, std::size_t memorySize, std::uint64_t totalLines,
                 std::uint32_t seed)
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
      isCustom_(true),
      program_(std::move(program.instructions)),
      stringPool_(std::move(program.stringPool)),
      loaded_(true) {
    if (!program_.empty()) {
        frames_.push_back({0, static_cast<std::uint32_t>(program_.size()), 0, 1});
    }
}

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

void Process::runTick(int core, std::uint64_t tick, std::uint64_t delayPerExec, MemoryManager& memory) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != ProcessState::Running) return;
    if (!loaded_) load();

    // Busy-wait: the process keeps the core but does no work this tick.
    if (delayLeft_ > 0) {
        --delayLeft_;
        return;
    }

    executeNext(core, tick, memory);
    if (state_ != ProcessState::Finished && state_ != ProcessState::TerminatedViolation) {
        delayLeft_ = delayPerExec;
    }
}

void Process::load() {
    stream_.emplace(totalLines_, seed_, memorySize_);
    loaded_ = true;
}

bool Process::loadNextChunk() {
    if (!stream_ || !stream_->next(program_)) return false;
    frames_.push_back({0, static_cast<std::uint32_t>(program_.size()), 0, 1});
    return true;
}

void Process::executeNext(int core, std::uint64_t tick, MemoryManager& memory) {
    for (;;) {
        if (frames_.empty() && !loadNextChunk()) break;
        Frame& frame = frames_.back();
        if (frame.pc >= frame.end) {
            if (--frame.repeatsLeft > 0) {
                frame.pc = frame.begin;
            } else {
                frames_.pop_back();
            }
            continue;
        }

        const Instruction ins = program_[frame.pc];
        if (ins.op == OpCode::For) {
            const std::uint32_t bodyBegin = frame.pc + 1;
            const std::uint32_t bodyEnd = bodyBegin + ins.bodyLen;
            frame.pc = bodyEnd;
            frames_.push_back({bodyBegin, bodyEnd, bodyBegin, ins.a.value});
            continue;
        }

        ++frame.pc;
        execute(ins, core, tick, memory);
        if (state_ == ProcessState::TerminatedViolation) {
            return;
        }
        if (++executed_ >= totalLines_) {
            finish();
        }
        return;
    }
    finish();
}

void Process::execute(const Instruction& ins, int core, std::uint64_t tick, MemoryManager& memory) {
    switch (ins.op) {
        case OpCode::Print: {
            std::string message;
            if (ins.textIdx != kNoString && ins.textIdx < stringPool_.size()) {
                message = stringPool_[ins.textIdx];
                if (ins.a.var != kNoVar) {
                    std::uint16_t val = 0;
                    if (!readVar(ins.a.var, memory, val)) {
                        failMemoryViolation(ins);
                        return;
                    }
                    message += std::to_string(val);
                }
            } else if (ins.a.var == kNoVar) {
                message = "Hello world from " + name_ + "!";
            } else {
                std::uint16_t val = 0;
                if (!readVar(ins.a.var, memory, val)) {
                    failMemoryViolation(ins);
                    return;
                }
                message = "Value from: " + std::to_string(val);
            }
            logs_.push_back("(" + formatTimestamp(std::time(nullptr)) + ") Core:" + std::to_string(core) +
                            " \"" + message + "\"");
            break;
        }
        case OpCode::Declare: {
            if (!ins.ignoreDeclaration && ins.dst != kNoVar) {
                if (!writeVar(ins.dst, ins.a.value, memory)) {
                    failMemoryViolation(ins);
                }
            }
            break;
        }
        case OpCode::Add: {
            if (!ins.ignoreDeclaration && ins.dst != kNoVar) {
                std::uint16_t lhs = 0;
                std::uint16_t rhs = 0;
                if (!readOperand(ins.a, memory, lhs) || !readOperand(ins.b, memory, rhs)) {
                    failMemoryViolation(ins);
                    return;
                }
                const std::uint16_t result = clampUint16(static_cast<std::int64_t>(lhs) + rhs);
                if (!writeVar(ins.dst, result, memory)) {
                    failMemoryViolation(ins);
                }
            }
            break;
        }
        case OpCode::Subtract: {
            if (!ins.ignoreDeclaration && ins.dst != kNoVar) {
                std::uint16_t lhs = 0;
                std::uint16_t rhs = 0;
                if (!readOperand(ins.a, memory, lhs) || !readOperand(ins.b, memory, rhs)) {
                    failMemoryViolation(ins);
                    return;
                }
                const std::uint16_t result = clampUint16(static_cast<std::int64_t>(lhs) - rhs);
                if (!writeVar(ins.dst, result, memory)) {
                    failMemoryViolation(ins);
                }
            }
            break;
        }
        case OpCode::Read: {
            std::uint16_t value = 0;
            if (memory.readUint16(id_, ins.address, value) != MemResult::Ok) {
                failMemoryViolation(ins);
                return;
            }
            if (!ins.ignoreDeclaration && ins.dst != kNoVar) {
                if (!writeVar(ins.dst, value, memory)) {
                    failMemoryViolation(ins);
                }
            }
            break;
        }
        case OpCode::Write: {
            std::uint16_t value = 0;
            if (!readOperand(ins.a, memory, value)) {
                failMemoryViolation(ins);
                return;
            }
            if (memory.writeUint16(id_, ins.address, value) != MemResult::Ok) {
                failMemoryViolation(ins);
            }
            break;
        }
        case OpCode::Sleep: {
            state_ = ProcessState::Sleeping;
            sleepUntil_ = tick + ins.a.value;
            break;
        }
        case OpCode::For:
            break;  // handled by executeNext
    }
}

bool Process::readVar(std::uint8_t slot, MemoryManager& memory, std::uint16_t& outVal) {
    if (slot >= kMaxVars) {
        outVal = 0;
        return true;
    }
    const std::size_t maxSlots = (!isCustom_ && memorySize_ < kSymbolTableBytes)
                                     ? std::max<std::size_t>(1, memorySize_ / 2)
                                     : kMaxVars;
    const std::uint64_t addr = static_cast<std::uint64_t>(slot % maxSlots) * 2ULL;
    return memory.readUint16(id_, addr, outVal) == MemResult::Ok;
}

bool Process::writeVar(std::uint8_t slot, std::uint16_t value, MemoryManager& memory) {
    if (slot >= kMaxVars) return true;
    const std::size_t maxSlots = (!isCustom_ && memorySize_ < kSymbolTableBytes)
                                     ? std::max<std::size_t>(1, memorySize_ / 2)
                                     : kMaxVars;
    const std::uint64_t addr = static_cast<std::uint64_t>(slot % maxSlots) * 2ULL;
    return memory.writeUint16(id_, addr, value) == MemResult::Ok;
}

bool Process::readOperand(const Operand& op, MemoryManager& memory, std::uint16_t& outVal) {
    if (op.var == kNoVar) {
        outVal = op.value;
        return true;
    }
    return readVar(op.var, memory, outVal);
}

void Process::failMemoryViolation(const Instruction& ins) {
    const std::time_t now = std::time(nullptr);
    state_ = ProcessState::TerminatedViolation;
    finishedAt_ = now;
    violationTime_ = formatTimeHMS(now);
    if (ins.textIdx != kNoString && ins.textIdx < stringPool_.size()) {
        violationAddress_ = stringPool_[ins.textIdx];
    } else {
        violationAddress_ = formatHexAddress(ins.address);
    }
    program_.clear();
    program_.shrink_to_fit();
    frames_.clear();
    frames_.shrink_to_fit();
    stream_.reset();
}

void Process::finish() {
    state_ = ProcessState::Finished;
    finishedAt_ = std::time(nullptr);
    program_.clear();
    program_.shrink_to_fit();
    frames_.clear();
    frames_.shrink_to_fit();
    stream_.reset();
}
