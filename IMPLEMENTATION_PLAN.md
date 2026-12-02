# CSOPESY MCO2 – Multitasking OS Emulator: Implementation Plan

**Group Number 1**
- Choa, Bryan Erving
- Descalzo, Alberto Miguel
- La Madrid, Elkan Ainer
- Marcaida, Duncan Joseph

**Core Strategy:** Evolve our working MO1 codebase (`../csopesy-mo1-process-scheduler`) directly rather than rewriting MO1 features from scratch. This preserves 100% of MO1's verified multithreaded CPU scheduler, `CyclicBarrier` tick engine, `Console` UI, and `FOR`/`SLEEP`/`PRINT` instruction model while layering on MCO2's demand paging memory manager, backing store, 64-byte symbol table (`READ`/`WRITE`), `screen -c`, `vmstat`, and global `process-smi`.

---

## 1. MO1 Codebase Audit: Reuse vs. Must-Fix vs. Upgrade

| MO1 File | Preserved MO1 Features (Port Directly) | Required MCO2 Fixes & Upgrades |
| :--- | :--- | :--- |
| `src/main.cpp` | Windows `enableVirtualTerminal()` ANSI escape detection (auto-disables when piped) + `exeDir` lookup for `config.txt`. | Keep as-is; instantiate `Console` once ported. |
| `src/Utils.h/.cpp` | `formatTimestamp` (`MM/DD/YYYY hh:mm:ssAM`) and `CyclicBarrier` (`arriveAndWait()`). | Add `formatTimeHMS(std::time_t)` (`HH:MM:SS`) for memory access violation error messages. |
| `src/Config.h/.cpp` | Space-separated `key value` parser supporting `num-cpu` `[1, 128]`, `scheduler` (`fcfs`/`rr`), `quantum-cycles`, `batch-process-freq`, `min-ins`, `max-ins`, both `delay-per-exec` and `delays-per-exec`, optional `tick-ms` (`0–60000`, default `10` ms), and `warnings` list. | Add `max-overall-mem`, `mem-per-frame`, `min-mem-per-proc`, `max-mem-per-proc` with power-of-2 `[64, 65536]` validation and required-key checks (`mem-per-frame <= max-overall-mem`, `min-mem-per-proc <= max-mem-per-proc`). |
| `src/Console.h/.cpp` | 5-row colored `CSOPESY` glyph banner, `initialize` gate (`Only 'initialize' and 'exit' are available`), `screen -ls` / `screen-ls`, `report-util` (`csopesy-log.txt`), `Console::attach()` sub-prompt (`process-smi` + `exit`), `scheduler-start` / `scheduler-test`, `scheduler-stop`, `clear`, `help`, `exit`. | **Fix whitespace `tokenize()`** to support quoted instruction blocks (`screen -c`); add `<process_memory_size>` to `screen -s`; implement `screen -c`; update `screen -r` for access violations; add `scheduler_start` alias; add global `process-smi` and `vmstat`. |
| `src/Instruction.h/.cpp` | Flat preorder `Instruction` vector (`Print`, `Declare`, `Add`, `Subtract`, `Sleep`, `For`), deterministic seeded `generateProgram(lines, seed)` with exact executed line count and `FOR` depth `<= 3`. | Add `OpCode::Read` and `OpCode::Write`; support custom `PRINT` strings/concatenation; update `generateProgram(lines, seed, memorySize)` to emit valid `READ`/`WRITE` addresses inside `[0x0040, memorySize - 2]`. |
| `src/Process.h/.cpp` | `Process` PCB, lazy `load()` on first CPU dispatch, `Frame` execution stack for nested `FOR` loops, `delayLeft_` busy-wait, `clampUint16` (`[0, 65535]`), timestamped `(MM/DD/YYYY hh:mm:ssAM) Core:X "..."` logs, and `shrink_to_fit()` cleanup on `finish()`. | **Replace hardcoded `std::array<uint16_t, 8> vars_`** with a 32-entry symbol directory (`name -> slot 0..31`) backed by virtual addresses `[0x0000, 0x003F]` in `MemoryManager`; add `TerminatedViolation` state + `violationTime_` + `violationAddressHex_`; add pre-parsed constructor for `screen -c`. |
| `src/Scheduler.h/.cpp` | Lock-step `clockThread_` + `numCpu` `coreThreads_` coordinated via two `CyclicBarrier` sync points per tick, FCFS & RR (`quantumCycles` preemption when `!ready_.empty()`), `sleeping_` wakeup list, `p01`/`p02` naming, `SystemSnapshot`. | **Fix `batch-process-freq` bug** (count CPU ticks via `ticksSinceBatch_` instead of `std::chrono::seconds`); roll random power-of-2 memory `[min, max]` for batch processes; own `MemoryManager` and release memory on finish/violation; track `idleCpuTicks` & `activeCpuTicks`. |
| `CMakeLists.txt` & `build.bat` | C++17, `-static` MinGW flags (standalone `.exe` for quiz), `POST_BUILD` copy of `config.txt`, `program_tests` target. | Register `InstructionParser.cpp`, `MemoryManager.cpp`, `BackingStore.cpp`, and add `memory_tests` target. |
| `tests/ProgramTests.cpp` | Automated 500-seed generator length/depth checks, process execution checks, and `delay-per-exec` tick timing checks. | Expand to test `InstructionParser`, `READ`/`WRITE`, 32-variable cap, clamping, and access violations. |

### 5 Critical MO1 Gaps / Bugs That Must Be Fixed for MCO2
1. **`Scheduler.cpp` `batch-process-freq` used wall-clock seconds instead of CPU cycles:** MO1 used `std::chrono::seconds(config_.batchProcessFreq)` and left `ticksSinceBatch_` unused. MCO2 specifies `batch-process-freq` in **CPU cycles**, so `clockLoop()` must spawn when `++ticksSinceBatch_ >= config_.batchProcessFreq`.
2. **`Console.cpp` whitespace `tokenize()` breaks `screen -c`:** `std::istringstream >> token` splits inside quotes. Must replace with a quote-aware tokenizer preserving `"..."` (including escaped `\"`) for `screen -c <name> <mem_size> "<instructions>"`.
3. **`Process.h` hardcoded `std::array<uint16_t, 8> vars_`:** MCO2 requires a **64-byte symbol table (max 32 `uint16_t` variables)** stored in emulated virtual memory `[0x0000, 0x003F]` (`slot * 2`) via `MemoryManager`, so variable declarations/reads/writes trigger page faults if page 0 is evicted.
4. **`Process.cpp` `PRINT` only handled default or `"Value from: X"`:** Must support custom string literals and variable concatenation (`PRINT("Result: " + varC)`) for `screen -c` while preserving MO1's generated `PRINT` behavior.
5. **`Scheduler.cpp` lacked per-core idle/active tick counters:** MO1 only tracked `tick_`. MCO2 `vmstat` requires cumulative `idleCpuTicks`, `activeCpuTicks`, and `totalCpuTicks` (`idle + active == tick_ * numCpu`).

---

## 2. Adjusted Repository Layout (MO1 Conventions + MCO2 Modules)

Once MO1 is ported into `multi-tasking-os`, the codebase will follow MO1's clean flat `src/` layout (replacing the Phase 0 `src/common/` stubs):

```text
multi-tasking-os/
├── CMakeLists.txt                     # csopesy + program_tests + memory_tests
├── build.bat                          # Direct g++ static build fallback
├── config.txt                         # 11-parameter MCO1+MCO2 runtime config
├── README.txt                         # Submission doc (members, entry class/file, run steps)
├── IMPLEMENTATION_PLAN.md
├── src/
│   ├── main.cpp                       # [Member 1] Entry point (main()) + ANSI terminal setup
│   ├── Utils.h / Utils.cpp            # [Member 1] Timestamps (MM/DD/YYYY + HH:MM:SS) & CyclicBarrier
│   ├── Config.h / Config.cpp          # [Member 1] 11-key config.txt parser & power-of-2 validator
│   ├── Console.h / Console.cpp        # [Member 1] Console entry class, CLI router, screen, smi, vmstat
│   ├── Instruction.h / Instruction.cpp# [Member 2] OpCodes (incl. READ/WRITE) & seeded generator
│   ├── InstructionParser.h / .cpp     # [Member 2] New: screen -c parser (1–50 semicolon instructions)
│   ├── Process.h / Process.cpp        # [Member 2] PCB, 32-var symbol dir, MemoryManager integration
│   ├── Scheduler.h / Scheduler.cpp    # [Member 3] Clock, Core threads, FCFS/RR, ticks, Mem lifecycle
│   ├── MemoryManager.h / .cpp         # [Member 4] New: FrameTable, PageTables, LRU demand paging
│   └── BackingStore.h / .cpp          # [Member 4] New: csopesy-backing-store.txt persistence
└── tests/
    ├── ProgramTests.cpp               # [Member 2] Expanded instruction, parser & process tests
    └── MemoryTests.cpp                # [Member 4] New: Demand paging, eviction & violation tests
```

---

## 3. Four-Person Work Division (MO1 Carryover + MCO2 Additions)

Each teammate owns one vertical slice of the codebase, its automated tests, and its corresponding section of the final PowerPoint technical report.

### Member 1 — CLI Shell, Config & Diagnostics UI
**Owned Files:** `src/main.cpp`, `src/Utils.*`, `src/Config.*`, `src/Console.*`, `README.txt`

- **(A) MO1 Features Ported/Adapted:**
  - `enableVirtualTerminal()` and `exeDir` config lookup in `main.cpp`.
  - `formatTimestamp()` and `CyclicBarrier` in `Utils.*`.
  - `Config` parser (`num-cpu`, `scheduler`, `quantum-cycles`, `batch-process-freq`, `min-ins`, `max-ins`, `delay-per-exec`/`delays-per-exec`, optional `tick-ms`, `warnings`).
  - `Console` banner/colors/prompt, strict `initialize` gate, `screen -ls` / `screen-ls`, `report-util` (`csopesy-log.txt`), `Console::attach()` (`process-smi` + `exit`), `scheduler-start`/`scheduler-test`/`scheduler-stop`, `clear`, `help`, `exit`.
- **(B) New MCO2 Features:**
  - Add `max-overall-mem`, `mem-per-frame`, `min-mem-per-proc`, `max-mem-per-proc` to `Config` with required-key validation and power-of-2 `[64, 65536]` checks (`mem-per-frame <= max-overall-mem`, `min-mem-per-proc <= max-mem-per-proc`); print them on `initialize`.
  - Add `formatTimeHMS(std::time_t)` (`%H:%M:%S`) to `Utils`.
  - Replace whitespace `tokenize()` in `Console.cpp` with a quote-aware command parser (handling `\"` escapes inside `screen -c` instruction strings).
  - Update `screen -s <name> <mem_size>`: validate power-of-2 in `[64, 65536]`, else print `"invalid memory allocation"`.
  - Implement `screen -c <name> <mem_size> "<instructions>"`: validate memory size (`"invalid memory allocation"`), delegate to `InstructionParser` (`"invalid command"` on parse error or count outside `1..50`), then attach.
  - Update `screen -r <name>`:
    - If `ProcessState::TerminatedViolation`: print `"Process <name> shut down due to memory access violation error that occurred at <HH:MM:SS>. <Hex memory address> invalid."`
    - If `ProcessState::Finished` or not found: print `"Process <name> not found."`
    - Inside `Console::attach()` / `printProcessSmi()`: handle `TerminatedViolation` cleanly if a process crashes while attached.
  - Add `scheduler_start` alias alongside `scheduler-start` and `scheduler-test` (and print cycle-based status message instead of `"every X second(s)"`).
  - Implement **Main-Menu `process-smi`**: `PROCESS-SMI V01.00 Driver Version: 01.00`, `CPU-Util`, `Memory Usage`, `Memory Util`, and list of running processes with resident memory (in bytes, matching `vmstat`).
  - Implement **Main-Menu `vmstat`**: `vmstat -s`-style aligned output showing `Total memory`, `Used memory`, `Free memory`, `Idle cpu ticks`, `Active cpu ticks`, `Total cpu ticks`, `Num paged in`, `Num paged out`.
- **PPT Section:** *Command Recognition & CLI Interface*.

---

### Member 2 — Process Model, Instruction Set, Symbol Table & `screen -c` Parser
**Owned Files:** `src/Instruction.*`, `src/InstructionParser.*`, `src/Process.*`, `tests/ProgramTests.cpp`

- **(A) MO1 Features Ported/Adapted:**
  - Preorder `Instruction` struct and deterministic `generateProgram(lines, seed)` (`FOR` depth `<= 3`, exact executed line budget).
  - `Process` PCB, lazy `load()` on first CPU dispatch, `Frame` nested `FOR` stack, `delayLeft_` busy-wait, `clampUint16`, `SLEEP`, timestamped `logs_`, `finish()` memory cleanup, and `ProgramTests.cpp`.
- **(B) New MCO2 Features:**
  - Replace `std::array<uint16_t, 8> vars_` with a **32-entry symbol directory** (`std::unordered_map<std::string, uint8_t>` mapping variable name $\rightarrow$ slot `0..31`, max `32` entries). Store actual 2-byte `uint16_t` values at virtual addresses `[0x0000, 0x003F]` (`slot * 2`) via `MemoryManager`. Silently ignore declarations beyond 32 variables.
  - Add `OpCode::Read` (`READ <var> <hex_addr>`) and `OpCode::Write` (`WRITE <hex_addr> <val_or_var>`):
    - Parse hex address as `uint64_t`; if `MemoryManager` returns `ACCESS_VIOLATION` (`addr + 2 > memorySize_`), transition to `ProcessState::TerminatedViolation`, record `violationTime_` (`HH:MM:SS`) and `violationAddressHex_`, and stop executing.
    - Uninitialized memory reads return `0`.
  - Extend `OpCode::Print` with a per-process `stringPool_` to support custom string literals and variable concatenation (`PRINT("Result: " + varC)`) alongside MO1's default `"Hello world from <name>!"` / `"Value from: <val>"`.
  - Update `generateProgram(lines, seed, memorySize)` to emit random `READ` and `WRITE` instructions targeting valid even-aligned addresses in `[0x0040, memorySize - 2]` (or `[0x0000, 62]` when `memorySize == 64`).
  - Implement `InstructionParser` (`parseInstructions(...)`):
    - Semicolon-split top-level instructions while ignoring `;` inside string literals or `FOR([...], N)` brackets.
    - Enforce `1 <= topLevelCount <= 50`.
    - Parse `DECLARE`, `ADD`, `SUBTRACT`, `SLEEP`, `FOR`, `READ`, `WRITE`, and `PRINT` (including `PRINT("..." + var)`), validating syntax and hex addresses.
  - Add a second `Process` constructor for `screen -c` pre-parsed programs (`loaded_ = true` upfront) while keeping MO1's lazy seeded constructor for `screen -s` and `scheduler-start`.
  - Expand `tests/ProgramTests.cpp` to verify `InstructionParser`, `READ`/`WRITE`, 32-variable cap, `uint16_t` clamping, and out-of-bounds access violations.
- **PPT Section:** *Process Representation & Memory Addressing (Symbol Table & Virtual Address Layout)*.

---

### Member 3 — Multithreaded Scheduler, CPU Tick Engine & Memory Lifecycle
**Owned Files:** `src/Scheduler.*`, `CMakeLists.txt`, `build.bat`

- **(A) MO1 Features Ported/Adapted:**
  - `clockThread_` + `numCpu` `coreThreads_` coordinated via two `CyclicBarrier` sync points per tick.
  - FCFS & RR (`quantumCycles` preemption when `!ready_.empty()`), `wakeSleepersLocked`, `dispatchLocked`, `collectLocked`, `p01`/`p02` naming, `SystemSnapshot`, `-static` MinGW `CMakeLists.txt` & `build.bat`.
- **(B) New MCO2 Features:**
  - **Fix `batch-process-freq`:** Replace `std::chrono::seconds` batch timing in `clockLoop()` with CPU-cycle counting (`if (++ticksSinceBatch_ >= config_.batchProcessFreq)`).
  - Roll random power-of-2 memory size in `[minMemPerProc, maxMemPerProc]` for each batch-generated process (pick uniform exponent $k \in [\log_2(\text{min}), \log_2(\text{max})]$, `memSize = 1ULL << k`).
  - Own `MemoryManager` inside `Scheduler`; initialize it in `Scheduler` constructor/start (`memoryManager_.initialize(maxOverallMem, memPerFrame)`).
  - Call `memoryManager_.registerProcess(id, name, memSize)` when creating any process (`createProcess`, `createCustomProcess`, or batch spawn) — registers Page Table metadata only (**zero frames allocated** until dispatched to a core).
  - Pass `memoryManager_` into `process->runTick(core, tick_, config_.delayPerExec, memoryManager_)` from `coreLoop()`.
  - In `collectLocked()` (while all cores are parked at the barrier), handle both `ProcessState::Finished` and `ProcessState::TerminatedViolation` by calling `memoryManager_.releaseProcessMemory(process->id())` immediately and freeing the core slot (`terminatedViolation_` / `byName_` retains the crashed process record so `screen -r` can report its violation).
  - Track cumulative `idleCpuTicks_` and `activeCpuTicks_` on every tick (`coresActive` vs `numCpu - coresActive`) so `idleCpuTicks + activeCpuTicks == totalCpuTicks`.
  - Expose `processSmiSnapshot()` and `vmstatSnapshot()` combining scheduler metrics with `MemoryManager` stats and per-process resident memory.
  - Update `CMakeLists.txt` and `build.bat` for new `.cpp` files and `memory_tests`.
- **PPT Section:** *Scheduler Implementation (FCFS/RR, Barrier Multithreading, Scheduler–Memory Interaction)*.

---

### Member 4 — Demand Paging Memory Manager & Backing Store
**Owned Files:** `src/MemoryManager.*`, `src/BackingStore.*`, `tests/MemoryTests.cpp`

- **(A) MO1 Features Ported/Adapted:**
  - Purely new MCO2 subsystem (plugs cleanly into MO1's `Process` and `Scheduler`).
- **(B) New MCO2 Features:**
  - **`FrameTable` inside `MemoryManager`:** Pre-allocate `std::vector<uint8_t>(maxOverallMem, 0)` on `initialize`; divide into `totalFrames = maxOverallMem / memPerFrame` frames (`occupied`, `ownerPid`, `virtualPage`, `lastAccessTick`).
  - **Per-Process Page Tables:** `P = std::max<size_t>(1, (memSize + memPerFrame - 1) / memPerFrame)` entries (`valid`, `inBackingStore`, `frameId`), all starting `valid = false`.
  - **Thread-Safe Virtual Memory Access (`readUint16` / `writeUint16`):**
    - Guarded by `MemoryManager::mutex_`.
    - Bounds check: if `virtualAddr + 2 > memSize`, return `MemResult::ACCESS_VIOLATION` immediately without touching frames.
    - Resolve each of the 2 bytes (little-endian) sequentially under `mutex_` so cross-page accesses (`addr % frameSize == frameSize - 1`) and even 1-frame configs (`maxOverallMem == memPerFrame`) work without deadlock.
    - On page fault (`!pte.valid`): pick free frame or evict **LRU** victim frame (`min lastAccessTick`) $\rightarrow$ write victim frame bytes to `BackingStore` (`numPagedOut++`) $\rightarrow$ load target page from `BackingStore` if `pte.inBackingStore` else zero-fill (`numPagedIn++`) $\rightarrow$ mark `pte.valid = true`, update `lastAccessTick`.
  - **`releaseProcessMemory(pid)`:** Free all frames owned by `pid` and remove all `pid` entries from `BackingStore`.
  - **`BackingStore` (`csopesy-backing-store.txt`):**
    - Thread-safe store keyed by `(pid, virtualPage)`.
    - Flush in-memory map to `csopesy-backing-store.txt` using temp-file write + atomic rename so the file is always valid, uncorrupted, human-readable text (`PID: 4 | Process: p04 | Page: 2 | Bytes: ...`) whenever opened mid-run.
    - Clear/reset `csopesy-backing-store.txt` on `initialize`.
  - **Telemetry Getters:** `totalMemoryBytes`, `usedMemoryBytes` (`occupiedFrames * memPerFrame`), `freeMemoryBytes`, `numPagedIn`, `numPagedOut`, `getProcessResidentBytes(pid)`.
  - **`tests/MemoryTests.cpp`:** Unit tests for lazy allocation, page faults, LRU eviction, backing-store round-trips, cross-page 2-byte read/write, 1-frame thrashing, bounds violations, and memory release on termination.
- **PPT Section:** *Memory Management – Demand Paging & Backing Store Operation*.

---

## 4. Concurrency, Barrier Integration & Lock Ordering

MO1's 2-barrier tick cycle makes scheduler–memory synchronization clean and race-free:

```text
clockLoop (thread 0)                          coreLoop (threads 1..numCpu)
-------------------------------------------   ----------------------------------------
1. Lock Scheduler::mutex_
   - tick_++, ticksSinceBatch_++ (spawn if >= freq)
   - registerProcess() -> MemoryManager (metadata only)
   - wakeSleepersLocked(), dispatchLocked()
   - Unlock Scheduler::mutex_
2. ------------ barrier_.arriveAndWait() ---> Released simultaneously for this tick
                                              3. if (process) process->runTick(..., mem)
                                                 - Locks Process::mutex_
                                                 - Executes 1 ins (or busy-wait)
                                                 - READ/WRITE/vars lock MemoryManager::mutex_
                                                   -> page faults -> BackingStore
4. <----------- barrier_.arriveAndWait() ---- Parked at barrier
5. Lock Scheduler::mutex_
   - accumulate activeCpuTicks_ / idleCpuTicks_
   - collectLocked():
       Finished / TerminatedViolation -> mem.releaseProcessMemory(pid)
       Sleeping -> sleeping_ queue
       RR quantum expired -> ready_ queue
   - dispatchLocked()
   - Unlock Scheduler::mutex_
```

**Strict Global Lock Ordering** (never acquire a lower-numbered lock while holding a higher-numbered lock):
1. `Scheduler::mutex_`
2. `Process::mutex_`
3. `MemoryManager::mutex_`
4. `BackingStore` file/map mutex (or guarded under `MemoryManager::mutex_`)

---

## 5. Phased Schedule

| Phase | Goal | Deliverables |
| :--- | :--- | :--- |
| **Phase 0: Port MO1 & Stubs** | Copy MO1 sources into `multi-tasking-os/src/`, add MCO2 header stubs (`InstructionParser.h`, `MemoryManager.h`, `BackingStore.h`), verify `csopesy` + `program_tests` build and pass. | Clean compiling baseline on `main`. |
| **Phase 1: Parallel Build** | Implement each member's MCO2 additions on feature branches (`feat/cli`, `feat/process`, `feat/scheduler`, `feat/memory`) + unit tests (`ProgramTests`, `MemoryTests`). | All 4 modules pass standalone unit tests. |
| **Phase 2: Integration** | Merge into `dev` in order: `MemoryManager`/`BackingStore` $\rightarrow$ `Process`/`InstructionParser` $\rightarrow$ `Scheduler` $\rightarrow$ `Console`/`Config`. | Verify barrier + paging concurrency under `num-cpu 8`, `max-overall-mem 256`, `mem-per-frame 64`. |
| **Phase 3: Black-Box Quiz Prep** | Freeze binary (Release build with `-static`) and run the 12-case Verification Matrix modifying **only** `config.txt`. | Zero hangs, leaks, or formatting issues. |
| **Phase 4: Submission** | Finalize `README.txt`, combine all 4 PPT sections, rehearse `.MP4` recording workflow. | Ready for Week 13 timed quiz. |

---

## 6. Pre-Quiz Verification Matrix (MO1 Regression + MCO2 Spec)

1. **Init Gate (MO1+MCO2):** Commands before `initialize` rejected cleanly; `initialize` reads all 11 parameters from `config.txt`.
2. **MO1 Scheduler & Instructions Regression:** `FOR` (up to depth 3), `SLEEP`, `delay-per-exec`, `FCFS`, `RR` (`quantum-cycles`), `report-util` (`csopesy-log.txt`), and `program_tests` all pass.
3. **`batch-process-freq` Cycle Fix:** With `batch-process-freq 5` and `tick-ms 10`, new processes spawn every 5 CPU ticks (not every 5 seconds).
4. **Memory Size Validation:** `screen -s p1 32`, `100`, `131072` print `"invalid memory allocation"`; `64`, `256`, `65536` succeed.
5. **`screen -c` Spec Example:**
   `screen -c process2 2048 "DECLARE varA 10; DECLARE varB 5; ADD varA varA varB; WRITE 0x500 varA; READ varC 0x500; PRINT(\"Result: \" + varC)"`
   $\rightarrow$ `screen -r process2` + `process-smi` prints `Result: 15`.
6. **`screen -c` Invalid Limits:** 0 instructions, 51 instructions, or syntax errors print `"invalid command"`.
7. **Lazy Allocation & Demand Paging Thrashing:** `max-overall-mem 256`, `mem-per-frame 64`, `num-cpu 4`, `rr` $\rightarrow$ `csopesy-backing-store.txt` populates cleanly mid-run, `Num paged in/out` increment, data stays intact across evictions.
8. **Memory Access Violation:** `screen -c faulty 256 "WRITE 0x500 42"` $\rightarrow$ process terminates, memory is freed, `screen -r faulty` prints:
   `Process faulty shut down due to memory access violation error that occurred at <HH:MM:SS>. 0x500 invalid.`
9. **32-Variable Symbol Table Cap:** Declaring 35 variables persists the first 32 in `[0x0000, 0x003F]` and ignores the 33rd–35th without crashing.
10. **Uninitialized Read & `uint16_t` Clamping:** Uninitialized `READ` returns `0`; `ADD`/`SUBTRACT` clamp to `[0, 65535]`.
11. **`vmstat` & `process-smi` Invariants:** `Idle + Active == Total cpu ticks`, `Used + Free == Total memory`, and after all processes finish, `Used memory == 0` and `csopesy-backing-store.txt` has no active pages.
12. **Zero-Recompile Config Matrix:** Swap `config.txt` across FCFS/RR, 1–16 cores, `delay-per-exec` `0`/`2`, and `64`–`4096` byte frames with zero recompilation.
