#pragma once

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

enum class OpCode : std::uint8_t { Print, Declare, Add, Subtract, Sleep, For, Read, Write };

constexpr std::uint8_t kNoVar = 0xFF;
constexpr std::uint32_t kNoString = 0xFFFFFFFFu;
constexpr std::size_t kMaxVars = 32;
constexpr std::size_t kSymbolTableBytes = 64;
constexpr std::size_t kMinCustomInstructions = 1;
constexpr std::size_t kMaxCustomInstructions = 50;

// Either a uint16 literal or a reference to one of the process's symbol-table slots (0..31).
struct Operand {
    std::uint16_t value = 0;
    std::uint8_t var = kNoVar;
};

// One instruction in a process's program (stored flat in preorder for FOR bodies).
struct Instruction {
    OpCode op = OpCode::Print;
    std::uint8_t dst = kNoVar;
    Operand a;
    Operand b;
    std::uint64_t address = 0;
    std::uint32_t bodyLen = 0;
    std::uint32_t textIdx = kNoString;
    bool ignoreDeclaration = false;
};

struct ParsedProgram {
    std::vector<Instruction> instructions;
    std::vector<std::string> stringPool;
    std::uint64_t totalLines = 0;
};

// Generates a random program (including READ/WRITE) whose executed length is `lines`.
// FOR loops are nested at most three deep.
std::vector<Instruction> generateProgram(std::uint64_t lines, std::uint32_t seed,
                                         std::size_t memorySize = 256);

// Produces the same program as generateProgram one top-level piece at a time (a single
// instruction, or one FOR block with its whole body), so a process holds only a few dozen
// instructions however large its line count is.
class InstructionStream {
public:
    InstructionStream(std::uint64_t lines, std::uint32_t seed, std::size_t memorySize);

    // Replaces `out` with the next piece in preorder. Returns false (and leaves `out` empty)
    // once every line has been produced.
    bool next(std::vector<Instruction>& out);

private:
    std::mt19937 rng_;
    std::size_t memorySize_;
    std::uint64_t remaining_;
};
