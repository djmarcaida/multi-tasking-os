#include "Instruction.h"

#include <algorithm>
#include <random>

namespace {

constexpr int kMaxForDepth = 3;
constexpr std::uint32_t kMaxForRepeats = 4;
constexpr std::uint64_t kMaxForBody = 8;
constexpr std::uint16_t kMaxLiteral = 500;
constexpr std::uint16_t kMaxSleepTicks = 10;

// Writes generated instructions into `out`, drawing from a caller-owned RNG so that a program
// can be produced all at once or one top-level piece at a time with the same result.
class Generator {
public:
    Generator(std::mt19937& rng, std::size_t memorySize, std::vector<Instruction>& out)
        : rng_(rng), memorySize_(memorySize), out_(out) {}

    // Appends instructions whose executed length is exactly `budget`.
    void emit(std::uint64_t budget, int depth) {
        while (budget > 0) {
            budget -= emitOne(budget, depth);
        }
    }

    // Appends one piece (a leaf, or a FOR block with its whole body) and returns how many
    // executed lines it accounts for: at least 1 and at most `budget` (which must be > 0).
    std::uint64_t emitOne(std::uint64_t budget, int depth) {
        if (depth < kMaxForDepth && budget >= 2 && roll(0, 99) < 10) {
            const std::uint32_t repeats = roll(2, kMaxForRepeats);
            const std::uint64_t maxBody = std::min<std::uint64_t>(budget / repeats, kMaxForBody);
            if (maxBody >= 1) {
                const std::uint64_t body = roll(1, static_cast<std::uint32_t>(maxBody));
                const std::size_t at = out_.size();
                Instruction loop;
                loop.op = OpCode::For;
                loop.a.value = static_cast<std::uint16_t>(repeats);
                out_.push_back(loop);
                emit(body, depth + 1);
                out_[at].bodyLen = static_cast<std::uint32_t>(out_.size() - at - 1);
                return repeats * body;
            }
        }
        out_.push_back(leaf());
        return 1;
    }

private:
    std::uint32_t roll(std::uint32_t lo, std::uint32_t hi) {
        return std::uniform_int_distribution<std::uint32_t>(lo, hi)(rng_);
    }

    std::uint8_t variable() {
        const std::size_t maxSlots = std::max<std::size_t>(1, std::min<std::size_t>(kMaxVars, memorySize_ / 2));
        return static_cast<std::uint8_t>(roll(0, static_cast<std::uint32_t>(maxSlots - 1)));
    }

    std::uint16_t literal() { return static_cast<std::uint16_t>(roll(0, kMaxLiteral)); }

    std::uint64_t validAddress() {
        if (memorySize_ > kSymbolTableBytes) {
            const std::uint32_t slotCount =
                static_cast<std::uint32_t>((memorySize_ - kSymbolTableBytes) / 2);
            return static_cast<std::uint64_t>(kSymbolTableBytes) + 2ULL * roll(0, slotCount - 1);
        }
        const std::uint32_t slotCount = static_cast<std::uint32_t>(std::max<std::size_t>(1, memorySize_ / 2));
        return 2ULL * roll(0, slotCount - 1);
    }

    Operand operand() {
        Operand op;
        if (roll(0, 1) == 0) {
            op.var = variable();
        } else {
            op.value = literal();
        }
        return op;
    }

    Instruction leaf() {
        Instruction ins;
        const std::uint32_t r = roll(0, 99);
        if (r < 25) {
            ins.op = OpCode::Print;
        } else if (r < 40) {
            ins.op = OpCode::Declare;
            ins.dst = variable();
            ins.a.value = literal();
        } else if (r < 55) {
            ins.op = OpCode::Add;
            ins.dst = variable();
            ins.a = operand();
            ins.b = operand();
        } else if (r < 70) {
            ins.op = OpCode::Subtract;
            ins.dst = variable();
            ins.a = operand();
            ins.b = operand();
        } else if (r < 80) {
            ins.op = OpCode::Write;
            ins.address = validAddress();
            ins.a = operand();
        } else if (r < 90) {
            ins.op = OpCode::Read;
            ins.dst = variable();
            ins.address = validAddress();
        } else {
            ins.op = OpCode::Sleep;
            ins.a.value = static_cast<std::uint16_t>(roll(1, kMaxSleepTicks));
        }
        return ins;
    }

    std::mt19937& rng_;
    std::size_t memorySize_;
    std::vector<Instruction>& out_;
};

}  // namespace

std::vector<Instruction> generateProgram(std::uint64_t lines, std::uint32_t seed,
                                         std::size_t memorySize) {
    std::mt19937 rng(seed);
    std::vector<Instruction> program;
    Generator(rng, memorySize, program).emit(lines, 0);
    return program;
}

InstructionStream::InstructionStream(std::uint64_t lines, std::uint32_t seed, std::size_t memorySize)
    : rng_(seed), memorySize_(memorySize), remaining_(lines) {}

bool InstructionStream::next(std::vector<Instruction>& out) {
    out.clear();
    if (remaining_ == 0) return false;
    remaining_ -= Generator(rng_, memorySize_, out).emitOne(remaining_, 0);
    return true;
}
