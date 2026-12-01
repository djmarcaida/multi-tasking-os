# CSOPESY MCO2 – Multitasking OS Emulator: Implementation Plan

This document defines the architecture, shared contracts, 4-person work split, and verification checklist for the **CSOPESY MCO2 Multitasking OS Emulator** in **C++17**.

---

## 1. Specification Summary & Edge Cases

1. **Initialization Gate**:
   - Only `initialize` (and optionally `exit`) should work before initialization. All other commands are rejected until `initialize` loads and validates `config.txt`.
   - `config.txt` is space-separated and contains 11 parameters:
     - MCO1: `num-cpu` `[1, 128]`, `scheduler` (`"fcfs"` or `"rr"`), `quantum-cycles` `[1, 2^32]`, `batch-process-freq` `[1, 2^32]`, `min-ins` `[1, 2^32]`, `max-ins` `[1, 2^32]`, `delays-per-exec` `[0, 2^32]`
     - MCO2: `max-overall-mem`, `mem-per-frame`, `min-mem-per-proc`, `max-mem-per-proc` (all powers of 2 in `[64, 65536]`)
   - Use `uint64_t` for `[1, 2^32]` parameters so `2^32` does not overflow 32-bit integers.
2. **Memory Bounds & Power-of-2 Validation**:
   - All memory sizes (`config.txt` and `screen -s` / `screen -c`) must be powers of 2 in `[2^6, 2^16]` (`64` to `65536` bytes).
   - Invalid `screen -s` / `screen -c` memory sizes print `"invalid memory allocation"`.
   - Page count per process: `P = max(1, ceil(M / mem_per_frame))`.
3. **Demand Paging & Backing Store**:
   - **Lazy allocation**: Do **not** allocate physical frames when a process is created (`screen -s`, `screen -c`, or `scheduler-start`). Frames are allocated only on demand when an instruction is executed on a CPU worker.
   - Evicted frames are written to `csopesy-backing-store.txt` in human-readable text format and restored on subsequent page faults.
   - All frames and backing-store entries belonging to a process are released upon normal completion or memory access violation.
4. **Symbol Table & `READ`/`WRITE`**:
   - Each process has a 64-byte symbol table segment at virtual addresses `[0x0000, 0x003F]` holding up to **32 `uint16_t` variables** (2 bytes each, clamped to `[0, 65535]`).
   - Variable declarations beyond 32 are silently ignored.
   - Accessing `READ`/`WRITE` or variables triggers demand paging through `IMemoryManager`.
   - Invalid addresses (`addr + 2 > M`) terminate the process with `TERMINATED_VIOLATION`, record wall-clock `HH:MM:SS` and the raw hex address, and release its memory.
5. **Spec Nuances to Keep Consistent**:
   - `screen -c <process_name> <process_memory_size> "<instructions>"` supports 1–50 semicolon-separated instructions (`"invalid command"` if out of range or malformed).
   - Alias `scheduler-start`, `scheduler-test`, and `scheduler_start` to the same handler.
   - Route `process-smi` based on active view: global CPU/RAM + running processes in main menu; process logs + instruction progress when attached via `screen -r <name>`.

---

## 2. Repository Structure

```text
multi-tasking-os/
├── CMakeLists.txt
├── config.txt
├── README.txt
├── IMPLEMENTATION_PLAN.md
├── src/
│   ├── main.cpp                       # Entry point
│   ├── common/                        # Shared Phase 0 contracts
│   │   ├── Types.hpp                  # Enums, POD structs, telemetry snapshots
│   │   ├── Config.hpp / .cpp          # config.txt parser & validator
│   │   └── Interfaces.hpp             # IMemoryManager, IScheduler contracts
│   ├── cli/                           # [Person 1]
│   ├── process/                       # [Person 2]
│   ├── scheduler/                     # [Person 3]
│   └── memory/                        # [Person 4]
└── tests/
```

---

## 3. Four-Person Work Division

Each teammate owns one vertical module, its unit tests, and its corresponding section of the final PowerPoint technical report.

### Person 1 — CLI Shell, Configuration & Diagnostics UI (`src/cli/`, `src/main.cpp`, `README.txt`)
- Startup CSOPESY banner, `root:\>` prompt, strict `initialize` gate.
- `CommandParser` for `initialize`, `exit`, `clear`, `screen -s`, `screen -c`, `screen -r`, `screen -ls`, `scheduler-start`/`stop`, `process-smi`, `vmstat`, `report-util`.
- `ScreenView` (attached process `process-smi` + `exit` back to main menu) and violation error formatting:
  `Process <name> shut down due to memory access violation error that occurred at <HH:MM:SS>. <Hex memory address> invalid.`
- `DiagnosticsView`: global `process-smi`, `vmstat` (all 8 metrics), `screen -ls`, `report-util` (`csopesy-log.txt`).
- **PPT Section**: *Command Recognition & CLI Interface*.

### Person 2 — Process Model, Instruction Set & Parsers (`src/process/`)
- `Process` (PCB): PID, name, `memorySize`, timestamps, `ProcState`, output logs, violation info, sleep wake-tick, 32-entry symbol directory (`name -> slot 0..31` stored at `0x0000..0x003F`).
- Instructions: `PRINT`, `DECLARE`, `ADD`, `SUBTRACT`, `SLEEP`, `FOR` (execution call stack, max depth 3), `READ`, `WRITE` with `uint16_t` saturating clamp `[0, 65535]`.
- `InstructionParser` for `screen -c` (quotes, escaped `\"`, `;` outside quotes/brackets, 1–50 instruction limit).
- `ProcessGenerator` for `scheduler-start` (random instruction mix including valid `READ`/`WRITE` within `[0x0040, M - 2]`, random power-of-2 memory in `[min-mem-per-proc, max-mem-per-proc]`).
- **PPT Section**: *Process Representation & Memory Addressing*.

### Person 3 — Multithreaded Scheduler, CPU Cores & Clock (`src/scheduler/`)
- Synchronized `Clock` + `num-cpu` `CpuCore` worker threads with clean shutdown.
- `Scheduler`: thread-safe Ready Queue, Sleeping List, Active Core slots, Process Registry.
- FCFS and Round-Robin (`quantum-cycles`) scheduling + `delays-per-exec` busy-wait.
- `BatchGenerator`: spawns 1 process every `batch-process-freq` ticks when `scheduler-start` is active.
- Calls `IMemoryManager::releaseProcessMemory(pid)` immediately on process finish or violation.
- Exposes thread-safe `SchedulerStats` snapshots (`idleCpuTicks`, `activeCpuTicks`, `totalCpuTicks`, `coresUsed`, `totalCores`).
- **PPT Section**: *Scheduler Implementation (FCFS/RR, Multithreading, Scheduler–Memory Interaction)*.

### Person 4 — Demand Paging Memory Manager & Backing Store (`src/memory/`)
- `FrameTable`: pre-allocated `std::vector<uint8_t>(max_overall_mem, 0)` divided into `max_overall_mem / mem_per_frame` frames with pinning support.
- `MemoryManager`: implements `IMemoryManager` with per-process Page Tables (`valid`, `inBackingStore`, `frameId`, `lastAccessTick`).
- Page fault handling with **LRU** (or FIFO) eviction of unpinned frames, cross-page 2-byte `uint16_t` read/write safety, and `ACCESS_VIOLATION` detection (`addr + 2 > memSize`).
- `BackingStore`: thread-safe persistence to `csopesy-backing-store.txt` (temp file + atomic replace so it is readable at any time).
- **PPT Section**: *Memory Management – Demand Paging & Backing Store Operation*.

---

## 4. Concurrency & Lock Ordering

To prevent deadlocks across all 4 modules, always acquire mutexes in strict order:
1. `Scheduler` mutex
2. `Process` mutex
3. `MemoryManager` mutex
4. `BackingStore` mutex

Never acquire a lower-numbered mutex while holding a higher-numbered mutex.

---

## 5. Phased Schedule

| Phase | Timeline | Goal |
| :--- | :--- | :--- |
| **Phase 0** | Days 1–2 | Freeze `src/common/` contracts, `CMakeLists.txt`, `config.txt`, and `README.txt`. |
| **Phase 1** | Days 3–6 | Parallel development on feature branches (`feat/cli`, `feat/process`, `feat/scheduler`, `feat/memory`) with unit tests. |
| **Phase 2** | Days 7–9 | Integrate into `dev` in order: `Memory` -> `Process` -> `Scheduler` -> `CLI`. |
| **Phase 3** | Days 10–12 | Run the 10-case Black-Box Quiz Stress Matrix (changing only `config.txt`). |
| **Phase 4** | Days 13–14 | Finalize Release binary, `README.txt`, combined PPT report, and `.MP4` recording workflow. |

---

## 6. Pre-Quiz Black-Box Verification Matrix

1. **Init Gate**: Commands before `initialize` are rejected cleanly.
2. **Memory Validation**: `32`, `100`, `131072` fail with `"invalid memory allocation"`; `64`, `256`, `65536` succeed.
3. **`screen -c` Spec Example**: `DECLARE`, `ADD`, `WRITE`, `READ`, `PRINT` produces `Result: 15`.
4. **`screen -c` Limits**: 0 or 51 instructions print `"invalid command"`.
5. **Forced Demand Paging**: `max-overall-mem 256`, `mem-per-frame 64`, `num-cpu 4`, `rr` -> `csopesy-backing-store.txt` populates, `Num paged in/out` increment, data stays intact.
6. **Memory Access Violation**: Out-of-bounds `READ`/`WRITE` terminates process, frees memory, and `screen -r` prints the exact violation message with `HH:MM:SS` and hex address.
7. **32-Variable Cap**: Declaring 35 variables keeps 32 and ignores the rest.
8. **Uninitialized Read & Clamping**: Uninitialized `READ` returns `0`; arithmetic clamps to `[0, 65535]`.
9. **Telemetry Invariants**: `Idle + Active == Total cpu ticks`, `Used + Free == Total memory`, and `Used == 0` after all processes finish.
10. **Zero-Recompile Config Matrix**: Swap `config.txt` across FCFS/RR, 1–16 cores, and 64–4096B frames without recompiling.
