// Checks program generation, screen -c instruction parsing, symbol table, READ/WRITE,
// uint16 clamping, and memory access violations. Built by CMake as program_tests.
#include "src/Instruction.h"
#include "src/InstructionParser.h"
#include "src/MemoryManager.h"
#include "src/Process.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << "\n";
    }
}

std::uint64_t executedLength(const std::vector<Instruction>& program, std::size_t begin, std::size_t end,
                             int depth, int& maxDepth) {
    std::uint64_t total = 0;
    for (std::size_t i = begin; i < end; ++i) {
        const Instruction& ins = program[i];
        if (ins.op == OpCode::For) {
            maxDepth = std::max(maxDepth, depth + 1);
            total += ins.a.value * executedLength(program, i + 1, i + 1 + ins.bodyLen, depth + 1, maxDepth);
            i += ins.bodyLen;
        } else {
            ++total;
        }
    }
    return total;
}

void runToCompletion(Process& process, MemoryManager& mm, std::uint64_t delay = 0) {
    process.markDispatched(0);
    std::uint64_t tick = 0;
    while (process.state() != ProcessState::Finished &&
           process.state() != ProcessState::TerminatedViolation && tick < 200000) {
        ++tick;
        if (process.state() == ProcessState::Sleeping) {
            if (tick >= process.sleepUntil()) process.markDispatched(0);
            continue;
        }
        process.runTick(0, tick, delay, mm);
    }
}

}  // namespace

int main() {
    const std::string testStore = "test-program-backing-store.txt";

    // 1. MO1 Regression: 500 seeds produce exact line counts and FOR depth <= 3, incl. READ/WRITE.
    bool sawRead = false;
    bool sawWrite = false;
    for (std::uint32_t seed = 0; seed < 500; ++seed) {
        const std::uint64_t lines = 1 + seed * 7;
        const auto program = generateProgram(lines, seed, 512);
        int maxDepth = 0;
        const std::uint64_t length = executedLength(program, 0, program.size(), 0, maxDepth);
        check(length == lines, "seed " + std::to_string(seed) + ": expected " + std::to_string(lines) +
                                   " lines, got " + std::to_string(length));
        check(maxDepth <= 3, "seed " + std::to_string(seed) + ": FOR nested " + std::to_string(maxDepth) + " deep");
        for (const auto& ins : program) {
            if (ins.op == OpCode::Read) {
                sawRead = true;
                check(ins.address + 2 <= 512, "generated READ address out of bounds");
            } else if (ins.op == OpCode::Write) {
                sawWrite = true;
                check(ins.address + 2 <= 512, "generated WRITE address out of bounds");
            }
        }
    }
    check(sawRead && sawWrite, "generateProgram must include READ and WRITE instructions");

    // 2. MO1 Regression: 50 processes run their exact line count with MemoryManager.
    for (std::uint32_t seed = 0; seed < 50; ++seed) {
        MemoryManager mm(testStore);
        mm.initialize(4096, 64);
        mm.registerProcess(1, "t", 512);
        Process process(1, "t", 512, 300 + seed, seed);
        runToCompletion(process, mm, 0);
        const ProcessInfo info = process.info();
        check(info.state == ProcessState::Finished, "process " + std::to_string(seed) + " did not finish");
        check(info.executed == info.total, "process " + std::to_string(seed) + " executed " +
                                               std::to_string(info.executed) + " of " + std::to_string(info.total));
    }

    // 3. MO1 Regression: delay-per-exec busy-wait ticks.
    {
        MemoryManager mm(testStore);
        mm.initialize(4096, 64);
        mm.registerProcess(2, "d", 512);
        Process process(2, "d", 512, 50, 7);
        process.markDispatched(0);
        std::uint64_t tick = 0, runningTicks = 0;
        while (process.state() != ProcessState::Finished && tick < 100000) {
            ++tick;
            if (process.state() == ProcessState::Sleeping) {
                if (tick >= process.sleepUntil()) process.markDispatched(0);
                continue;
            }
            process.runTick(0, tick, 3, mm);
            ++runningTicks;
        }
        check(runningTicks == 50 * 4 - 3, "delay-per-exec 3: expected 197 ticks, got " + std::to_string(runningTicks));
    }

    // 4. MCO2: Spec exact screen -c example (both unescaped and escaped quotes).
    {
        const std::string raw =
            R"(DECLARE varA 10; DECLARE varB 5; ADD varA varA varB; WRITE 0x500 varA; READ varC 0x500; PRINT(\"Result: \" + varC))";
        ParsedProgram prog;
        std::string err;
        check(parseInstructions(raw, prog, err), "spec example should parse: " + err);
        check(prog.totalLines == 6, "spec example has 6 lines");

        MemoryManager mm(testStore);
        mm.initialize(4096, 64);
        mm.registerProcess(10, "process2", 2048);
        Process proc(10, "process2", 2048, std::move(prog));
        runToCompletion(proc, mm);

        check(proc.state() == ProcessState::Finished, "process2 must finish cleanly");
        const auto logs = proc.logs();
        check(logs.size() == 1 && logs[0].find("\"Result: 15\"") != std::string::npos,
              "process2 must print Result: 15");
    }

    // 5. MCO2: InstructionParser count bounds (0 and 51 rejected, 50 accepted).
    {
        ParsedProgram prog;
        std::string err;
        check(!parseInstructions("", prog, err), "empty instructions must fail");

        std::string fifty;
        for (int i = 0; i < 50; ++i) {
            if (i > 0) fifty += "; ";
            fifty += "DECLARE v0 1";
        }
        check(parseInstructions(fifty, prog, err), "50 instructions must succeed: " + err);

        std::string fiftyOne = fifty + "; DECLARE v0 2";
        check(!parseInstructions(fiftyOne, prog, err), "51 instructions must fail");
    }

    // 6. MCO2: Uninitialized READ returns 0 + uint16 saturating clamping.
    {
        const std::string raw =
            "READ u 0x100; DECLARE a 65530; ADD a a 100; DECLARE b 5; SUBTRACT b b 20; "
            "PRINT(\"u=\" + u); PRINT(\"a=\" + a); PRINT(\"b=\" + b)";
        ParsedProgram prog;
        std::string err;
        check(parseInstructions(raw, prog, err), "clamp/read test must parse: " + err);

        MemoryManager mm(testStore);
        mm.initialize(4096, 64);
        mm.registerProcess(11, "clamp", 512);
        Process proc(11, "clamp", 512, std::move(prog));
        runToCompletion(proc, mm);

        const auto logs = proc.logs();
        check(logs.size() == 3, "expected 3 PRINT logs");
        if (logs.size() == 3) {
            check(logs[0].find("\"u=0\"") != std::string::npos, "uninitialized read must be 0");
            check(logs[1].find("\"a=65535\"") != std::string::npos, "ADD must clamp at 65535");
            check(logs[2].find("\"b=0\"") != std::string::npos, "SUBTRACT must clamp at 0");
        }
    }

    // 7. MCO2: 32-variable symbol table cap (33rd..35th declarations ignored safely).
    {
        std::string raw;
        for (int i = 0; i < 35; ++i) {
            raw += "DECLARE var" + std::to_string(i) + " " + std::to_string(i + 1) + "; ";
        }
        raw += "PRINT(\"v31=\" + var31); PRINT(\"v34=\" + var34)";
        ParsedProgram prog;
        std::string err;
        check(parseInstructions(raw, prog, err), "35-var program must parse: " + err);

        MemoryManager mm(testStore);
        mm.initialize(4096, 64);
        mm.registerProcess(12, "cap", 256);
        Process proc(12, "cap", 256, std::move(prog));
        runToCompletion(proc, mm);

        check(proc.state() == ProcessState::Finished, "35-var program must finish without crash");
        const auto logs = proc.logs();
        check(logs.size() == 2 && logs[0].find("\"v31=32\"") != std::string::npos &&
                  logs[1].find("\"v34=0\"") != std::string::npos,
              "first 32 variables persist and excess declarations are ignored");
    }

    // 8. MCO2: Memory access violation terminates process and records HH:MM:SS + raw hex address.
    {
        ParsedProgram prog;
        std::string err;
        check(parseInstructions("DECLARE a 42; WRITE 0x500 a; PRINT(\"never\")", prog, err),
              "violation program must parse: " + err);

        MemoryManager mm(testStore);
        mm.initialize(4096, 64);
        mm.registerProcess(13, "faulty", 256);
        Process proc(13, "faulty", 256, std::move(prog));
        runToCompletion(proc, mm);

        const ProcessInfo info = proc.info();
        check(info.state == ProcessState::TerminatedViolation, "out-of-bounds WRITE must trigger TerminatedViolation");
        check(info.violationAddress == "0x500", "violationAddress should be 0x500, got " + info.violationAddress);
        check(info.violationTime.size() == 8 && info.violationTime[2] == ':' && info.violationTime[5] == ':',
              "violationTime must be HH:MM:SS, got " + info.violationTime);
        check(proc.logs().empty(), "instructions after violation must not run");
    }

    // 9. Streamed generation: the chunks concatenate to exactly generateProgram's output, and
    //    each chunk is one small top-level piece (a leaf, or one FOR block with its body).
    {
        const auto sameInstruction = [](const Instruction& x, const Instruction& y) {
            return x.op == y.op && x.dst == y.dst && x.a.value == y.a.value && x.a.var == y.a.var &&
                   x.b.value == y.b.value && x.b.var == y.b.var && x.address == y.address &&
                   x.bodyLen == y.bodyLen && x.textIdx == y.textIdx &&
                   x.ignoreDeclaration == y.ignoreDeclaration;
        };
        for (std::uint32_t seed = 0; seed < 200; ++seed) {
            const std::uint64_t lines = 1 + seed * 13;
            const std::size_t memory = 64u << (seed % 6);
            const auto expected = generateProgram(lines, seed, memory);

            InstructionStream stream(lines, seed, memory);
            std::vector<Instruction> joined;
            std::vector<Instruction> chunk;
            bool chunksOk = true;
            while (stream.next(chunk)) {
                int depth = 0;
                if (chunk.empty() || executedLength(chunk, 0, chunk.size(), 0, depth) == 0) chunksOk = false;
                joined.insert(joined.end(), chunk.begin(), chunk.end());
            }
            check(chunksOk, "seed " + std::to_string(seed) + ": every chunk must hold at least one line");
            check(!stream.next(chunk) && chunk.empty(), "exhausted stream must stay empty");
            bool same = joined.size() == expected.size();
            for (std::size_t i = 0; same && i < joined.size(); ++i) {
                same = sameInstruction(joined[i], expected[i]);
            }
            check(same, "seed " + std::to_string(seed) + ": streamed program differs from generateProgram");
        }

        InstructionStream big(1'000'000, 42, 4096);
        std::vector<Instruction> chunk;
        std::size_t largest = 0;
        std::uint64_t lines = 0;
        while (big.next(chunk)) {
            largest = std::max(largest, chunk.size());
            int depth = 0;
            lines += executedLength(chunk, 0, chunk.size(), 0, depth);
        }
        check(lines == 1'000'000, "streamed 1M-line program executes " + std::to_string(lines) + " lines");
        check(largest <= 32, "largest streamed chunk is " + std::to_string(largest) + " instructions");
    }

    // 10. A process at the spec's max-ins (2^32) starts at once and runs in bounded memory.
    {
        MemoryManager mm(testStore);
        mm.initialize(4096, 64);
        mm.registerProcess(14, "huge", 4096);
        Process process(14, "huge", 4096, 1ULL << 32, 9);
        process.markDispatched(0);
        std::uint64_t tick = 0;
        while (tick < 20000 && process.state() != ProcessState::Finished &&
               process.state() != ProcessState::TerminatedViolation) {
            ++tick;
            if (process.state() == ProcessState::Sleeping) {
                if (tick >= process.sleepUntil()) process.markDispatched(0);
                continue;
            }
            process.runTick(0, tick, 0, mm);
        }
        const ProcessInfo info = process.info();
        check(info.total == (1ULL << 32), "max-ins process keeps its 2^32 line total");
        check(info.executed > 0 && info.executed < info.total, "max-ins process runs partway through");
        check(info.state != ProcessState::Finished && info.state != ProcessState::TerminatedViolation,
              "max-ins process must still be alive");
    }

    std::error_code ec;
    std::filesystem::remove(testStore, ec);

    if (failures == 0) {
        std::cout << "All program tests passed.\n";
    }
    return failures == 0 ? 0 : 1;
}
