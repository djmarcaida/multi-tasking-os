CSOPESY MCO2 - Multitasking OS Emulator
========================================

Group Number 1:
1. Choa, Bryan Erving - Process Model, Instructions & screen -c Parser
2. Descalzo, Alberto Miguel - Demand Paging Memory Manager & Backing Store
3. La Madrid, Elkan Ainer - Multithreaded Scheduler, CPU Cores & Tick Engine
4. Marcaida, Duncan Joseph - CLI Shell, Config & Diagnostics UI

Entry File / Entry Class:
- Entry File: src/main.cpp (contains int main(int argc, char* argv[]))
- Entry Class: Console (defined in src/Console.h and src/Console.cpp)

Build Instructions (CMake + C++17):
1. cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   (On Windows with MinGW: cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release)
2. cmake --build build --config Release

Alternative Build (Windows MinGW g++):
- Run build.bat to compile a standalone csopesy.exe.

Run Instructions:
1. Ensure config.txt is in the current working directory (or next to the executable).
2. Run .\build\csopesy.exe (Windows CMake), .\csopesy.exe (build.bat), or ./build/csopesy (Linux/macOS).
3. Type "initialize" at the root:\> prompt to load config.txt and start the OS emulator.
4. Type "help" for the list of available commands, or "exit" to quit.

Automated Tests (CMake):
- .\build\memory_tests.exe
- .\build\program_tests.exe
