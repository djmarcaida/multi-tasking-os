# CSOPESY MCO2 – Multitasking OS Emulator

**Group Number 1**
- Choa, Bryan Erving
- Descalzo, Alberto Miguel
- La Madrid, Elkan Ainer
- Marcaida, Duncan Joseph

A command-line multitasking OS emulator in C++17 featuring a real-time multi-core CPU scheduler (FCFS / Round Robin), a `screen`-style process multiplexer with custom instruction execution (`screen -c`), a demand paging memory manager with LRU eviction, a persistent text backing store (`csopesy-backing-store.txt`), and memory/CPU diagnostics (`process-smi`, `vmstat`, `report-util`).

---

## Entry Point

- **Main Function / Entry File:** [`src/main.cpp`](src/main.cpp) contains `int main(int argc, char* argv[])`.
- **Entry Class:** The `Console` class in [`src/Console.h`](src/Console.h) and [`src/Console.cpp`](src/Console.cpp) is the primary controller class instantiated and run by `main()`.

---

## How to Build & Run

### Option 1: CMake (Recommended — Windows MinGW / Visual Studio / Linux / macOS)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

*(On Windows with MinGW, pass `-G "MinGW Makefiles"` to the first command if CMake defaults to another generator.)*

### Option 2: Direct `g++` Build on Windows

```bat
build.bat
```

This compiles all sources in `src/` into a standalone `csopesy.exe`.

### Running the Program

1. Ensure `config.txt` is in the current working directory (or next to the compiled executable; CMake automatically copies `config.txt` next to `csopesy.exe`).
2. Launch the emulator:
   - **Windows (CMake):** `.\build\csopesy.exe` (or `.\build\Release\csopesy.exe` with Visual Studio)
   - **Windows (`build.bat`):** `.\csopesy.exe`
   - **Linux / macOS:** `./build/csopesy`
3. At the `root:\>` prompt, type `initialize` first to load `config.txt` and start the scheduler and memory manager. (No other commands except `exit` are recognized before `initialize`.)

### Running Automated Tests (CMake)

```bash
.\build\memory_tests.exe
.\build\program_tests.exe
```

---

## Supported Commands

### Main Menu (`root:\>`)

| Command | Description |
| :--- | :--- |
| `initialize` | Read `config.txt` and start the scheduler, CPU cores, and demand paging memory manager |
| `screen -s <name> <mem_size>` | Create a process with `<mem_size>` bytes (power of 2 in `64..65536`) and attach to its screen |
| `screen -c <name> <mem_size> "<instructions>"` | Create a process with 1–50 semicolon-separated custom instructions and attach to its screen |
| `screen -r <name>` | Re-attach to an unfinished process (prints violation error if shut down by a memory access violation, or `Process <name> not found.` if missing/finished) |
| `screen -ls` | Display CPU utilization, cores used/available, and running/finished processes |
| `scheduler-start` | Generate a dummy process (`p01`, `p02`, ...) every `batch-process-freq` CPU cycles *(aliases: `scheduler-test`, `scheduler_start`)* |
| `scheduler-stop` | Stop generating batch processes |
| `process-smi` | Display summarized CPU utilization, memory usage, and running processes with resident memory |
| `vmstat` | Display detailed memory (bytes), CPU ticks (idle/active/total), and paging (`num paged in/out`) stats |
| `report-util` | Save the `screen -ls` report to `csopesy-log.txt` |
| `clear`, `help`, `exit` | Clear screen, show help, or exit the emulator |

### Inside an Attached Process Screen (`screen -s` / `screen -c` / `screen -r`)

- `process-smi` — Shows process name, ID, allocated memory size, `PRINT` logs, and current instruction progress (or `Finished!` / memory access violation details).
- `exit` — Returns to the main menu.

---

## Source Layout

```text
src/main.cpp              Entry point (contains main())
src/Console.*             Entry class (Console), CLI router, screen sessions, process-smi, vmstat, report-util
src/Config.*              config.txt parser & validation (11 MCO1+MCO2 parameters + optional tick-ms)
src/Utils.*               Timestamp formatting (MM/DD/YYYY + HH:MM:SS) and CyclicBarrier
src/Instruction.*         Instruction set (incl. READ/WRITE) and seeded program generator
src/InstructionParser.*   Semicolon/quote-aware parser for `screen -c` custom instructions
src/Process.*             Process PCB, 64-byte symbol table (32 uint16 vars), execution engine
src/Scheduler.*           Multi-core barrier scheduler (FCFS / RR), tick accounting, memory lifecycle
src/MemoryManager.*       Pre-allocated RAM, demand paging allocator, LRU eviction, memory stats
src/BackingStore.*        Persistent text backing store (`csopesy-backing-store.txt`)
tests/MemoryTests.cpp     Demand paging, LRU eviction, cross-page, and access violation unit tests
tests/ProgramTests.cpp    Generator, parser, symbol table, clamping, and process unit tests
```
