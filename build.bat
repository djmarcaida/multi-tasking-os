@echo off
rem Builds csopesy.exe with g++ (MinGW). Use CMake for Visual Studio builds.
g++ -std=c++17 -O2 -Wall -Wextra -pthread -static src\*.cpp -o csopesy.exe
