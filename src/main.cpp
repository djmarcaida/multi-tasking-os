#include "Console.h"

#include <filesystem>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

// Turns on ANSI escape handling. Returns false when stdout is not an interactive
// terminal (e.g. piped to a file), in which case colors and screen clears are skipped.
bool enableVirtualTerminal() {
#ifdef _WIN32
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (out == INVALID_HANDLE_VALUE || !GetConsoleMode(out, &mode)) return false;
    return SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
#else
    return isatty(STDOUT_FILENO) != 0;
#endif
}

}  // namespace

int main(int argc, char* argv[]) {
    const std::string exeDir = argc > 0 ? std::filesystem::path(argv[0]).parent_path().string() : "";
    Console console(exeDir, enableVirtualTerminal());
    console.run();
    return 0;
}
