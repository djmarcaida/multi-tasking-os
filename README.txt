CSOPESY MCO2 - Multitasking OS Emulator
========================================

Group Members (Max 4):
1. <Member 1 Name> - CLI Shell, Config & Diagnostics UI
2. <Member 2 Name> - Process Model, Instructions & Parsers
3. <Member 3 Name> - Multithreaded Scheduler & CPU Cores
4. <Member 4 Name> - Demand Paging Memory Manager & Backing Store

Entry Class / Main File:
- src/main.cpp (int main())

Build Instructions (CMake + C++17):
1. cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
2. cmake --build build --config Release

Run Instructions:
1. Ensure config.txt is in the current working directory.
2. Run ./build/csopesy (or .\build\csopesy.exe on Windows).
3. Type "initialize" to load config.txt and start the OS emulator.
