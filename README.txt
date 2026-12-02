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
2. cmake --build build --config Release

Run Instructions:
1. Ensure config.txt is in the current working directory (or next to the executable).
2. Run ./build/csopesy (or .\build\csopesy.exe on Windows).
3. Type "initialize" to load config.txt and start the OS emulator.
