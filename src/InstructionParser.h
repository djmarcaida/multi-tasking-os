#pragma once

#include "Instruction.h"

#include <string>

// Parses semicolon-separated user instructions (1..50 top-level statements) for `screen -c`.
// Returns false and populates `error` on invalid count or syntax.
bool parseInstructions(const std::string& raw, ParsedProgram& out, std::string& error);
