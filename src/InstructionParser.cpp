#include "InstructionParser.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <sstream>
#include <unordered_map>

namespace {

constexpr int kMaxForDepth = 3;

std::string trim(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    std::size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string toUpper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

bool isIdentifier(const std::string& s) {
    if (s.empty()) return false;
    const unsigned char first = static_cast<unsigned char>(s[0]);
    if (!(std::isalpha(first) || first == '_')) return false;
    return std::all_of(s.begin() + 1, s.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_';
    });
}

bool parseClampedUint16(const std::string& raw, std::uint16_t& out) {
    if (raw.empty()) return false;
    std::size_t i = 0;
    bool negative = false;
    if (raw[0] == '-' || raw[0] == '+') {
        negative = (raw[0] == '-');
        i = 1;
    }
    if (i >= raw.size()) return false;
    for (std::size_t j = i; j < raw.size(); ++j) {
        if (!std::isdigit(static_cast<unsigned char>(raw[j]))) return false;
    }
    if (negative) {
        out = 0;
        return true;
    }
    std::uint64_t val = 0;
    for (std::size_t j = i; j < raw.size(); ++j) {
        val = val * 10 + static_cast<std::uint64_t>(raw[j] - '0');
        if (val >= 65535ULL) {
            out = 65535u;
            return true;
        }
    }
    out = static_cast<std::uint16_t>(val);
    return true;
}

bool parseHexAddress(const std::string& raw, std::uint64_t& out) {
    if (raw.size() < 3 || raw[0] != '0' || (raw[1] != 'x' && raw[1] != 'X')) {
        return false;
    }
    for (std::size_t i = 2; i < raw.size(); ++i) {
        if (!std::isxdigit(static_cast<unsigned char>(raw[i]))) return false;
    }
    try {
        std::size_t idx = 0;
        unsigned long long val = std::stoull(raw, &idx, 16);
        if (idx != raw.size()) return false;
        out = static_cast<std::uint64_t>(val);
        return true;
    } catch (const std::out_of_range&) {
        // Huge hex address: preserve valid syntax so runtime triggers AccessViolation.
        out = std::numeric_limits<std::uint64_t>::max();
        return true;
    } catch (...) {
        return false;
    }
}

// Splits `input` by delimiter `delim` while ignoring delimiters inside quotes, (), or [].
bool splitTopLevel(const std::string& input, char delim, std::vector<std::string>& outParts,
                   std::string& error) {
    outParts.clear();
    std::string current;
    bool inQuote = false;
    int parenDepth = 0;
    int bracketDepth = 0;

    for (std::size_t i = 0; i < input.size(); ++i) {
        const char c = input[i];
        if (inQuote) {
            if (c == '\\' && i + 1 < input.size()) {
                current.push_back(c);
                current.push_back(input[++i]);
                continue;
            }
            if (c == '"') inQuote = false;
            current.push_back(c);
            continue;
        }

        if (c == '\\' && i + 1 < input.size() && input[i + 1] == '"') {
            // Handle raw escaped quotes like PRINT(\"Result: \" + varC).
            inQuote = true;
            current.push_back('"');
            ++i;
            continue;
        }
        if (c == '"') {
            inQuote = true;
            current.push_back(c);
        } else if (c == '(') {
            ++parenDepth;
            current.push_back(c);
        } else if (c == ')') {
            if (--parenDepth < 0) {
                error = "Unmatched ')'";
                return false;
            }
            current.push_back(c);
        } else if (c == '[') {
            ++bracketDepth;
            current.push_back(c);
        } else if (c == ']') {
            if (--bracketDepth < 0) {
                error = "Unmatched ']'";
                return false;
            }
            current.push_back(c);
        } else if (c == delim && parenDepth == 0 && bracketDepth == 0) {
            outParts.push_back(trim(current));
            current.clear();
        } else {
            current.push_back(c);
        }
    }

    if (inQuote || parenDepth != 0 || bracketDepth != 0) {
        error = "Unclosed quote, parenthesis, or bracket";
        return false;
    }
    const std::string tail = trim(current);
    if (!tail.empty() || outParts.empty()) {
        outParts.push_back(tail);
    }
    return true;
}

// Extracts opcode and argument tokens for space-separated or parenthesized calls like:
//   ADD a b c   or   ADD(a, b, c)   or   READ (var, 0x1000)
bool splitCallTokens(const std::string& stmt, std::string& opcode, std::vector<std::string>& args) {
    args.clear();
    std::size_t pos = 0;
    while (pos < stmt.size() && (std::isalnum(static_cast<unsigned char>(stmt[pos])) || stmt[pos] == '_')) {
        ++pos;
    }
    if (pos == 0) return false;
    opcode = toUpper(stmt.substr(0, pos));
    std::string rest = trim(stmt.substr(pos));
    if (rest.empty()) return true;

    if (rest.front() == '(') {
        if (rest.back() != ')') return false;
        rest = trim(rest.substr(1, rest.size() - 2));
        if (rest.empty()) return true;
    }

    // Replace commas with spaces for argument splitting on non-PRINT/non-FOR instructions.
    for (char& c : rest) {
        if (c == ',') c = ' ';
    }
    std::istringstream iss(rest);
    std::string tok;
    while (iss >> tok) args.push_back(tok);
    return true;
}

class Parser {
public:
    explicit Parser(ParsedProgram& out) : out_(out) {}

    bool parseSequence(const std::string& raw, int depth, std::uint64_t& executedLines, std::string& error) {
        std::vector<std::string> statements;
        if (!splitTopLevel(raw, ';', statements, error)) {
            return false;
        }
        if (depth == 0) {
            if (statements.size() < kMinCustomInstructions || statements.size() > kMaxCustomInstructions) {
                error = "Instruction count must be between 1 and 50";
                return false;
            }
        } else if (statements.empty()) {
            error = "FOR body cannot be empty";
            return false;
        }

        executedLines = 0;
        for (const std::string& stmt : statements) {
            if (stmt.empty()) {
                error = "Empty instruction statement";
                return false;
            }
            std::uint64_t stmtLines = 0;
            if (!parseStatement(stmt, depth, stmtLines, error)) {
                return false;
            }
            executedLines += stmtLines;
        }
        return true;
    }

private:
    std::uint32_t addString(const std::string& text) {
        const std::uint32_t idx = static_cast<std::uint32_t>(out_.stringPool.size());
        out_.stringPool.push_back(text);
        return idx;
    }

    // Returns symbol-table slot (0..31), or kNoVar if the 32-variable limit is exceeded.
    std::uint8_t declareOrLookupVar(const std::string& name) {
        auto it = varSlots_.find(name);
        if (it != varSlots_.end()) return it->second;
        if (varSlots_.size() >= kMaxVars) return kNoVar;
        const std::uint8_t slot = static_cast<std::uint8_t>(varSlots_.size());
        varSlots_[name] = slot;
        return slot;
    }

    bool parseOperand(const std::string& tok, Operand& outOp) {
        std::uint16_t lit = 0;
        if (parseClampedUint16(tok, lit)) {
            outOp.var = kNoVar;
            outOp.value = lit;
            return true;
        }
        if (isIdentifier(tok)) {
            const std::uint8_t slot = declareOrLookupVar(tok);
            if (slot == kNoVar) {
                // Beyond 32-variable cap: evaluates as uninitialized 0.
                outOp.var = kNoVar;
                outOp.value = 0;
            } else {
                outOp.var = slot;
                outOp.value = 0;
            }
            return true;
        }
        return false;
    }

    bool parsePrint(const std::string& stmt, std::string& error) {
        // Normalize raw \" escapes to " inside PRINT(...)
        std::string normalized;
        normalized.reserve(stmt.size());
        for (std::size_t i = 0; i < stmt.size(); ++i) {
            if (stmt[i] == '\\' && i + 1 < stmt.size() && stmt[i + 1] == '"') {
                normalized.push_back('"');
                ++i;
            } else {
                normalized.push_back(stmt[i]);
            }
        }

        std::string rest = trim(normalized.substr(5));
        Instruction ins;
        ins.op = OpCode::Print;

        if (rest.empty()) {
            out_.instructions.push_back(ins);
            return true;
        }
        if (rest.front() != '(' || rest.back() != ')') {
            error = "Invalid PRINT syntax";
            return false;
        }
        std::string inner = trim(rest.substr(1, rest.size() - 2));
        if (inner.empty()) {
            out_.instructions.push_back(ins);
            return true;
        }

        // Case 1: Starts with a quoted string literal: PRINT("...") or PRINT("..." + var)
        if (inner.front() == '"') {
            std::size_t closeQuote = std::string::npos;
            std::string literal;
            for (std::size_t i = 1; i < inner.size(); ++i) {
                if (inner[i] == '\\' && i + 1 < inner.size()) {
                    literal.push_back(inner[++i]);
                    continue;
                }
                if (inner[i] == '"') {
                    closeQuote = i;
                    break;
                }
                literal.push_back(inner[i]);
            }
            if (closeQuote == std::string::npos) {
                error = "Unclosed string literal in PRINT";
                return false;
            }
            std::string after = trim(inner.substr(closeQuote + 1));
            if (after.empty()) {
                ins.textIdx = addString(literal);
                out_.instructions.push_back(ins);
                return true;
            }
            if (after.front() != '+') {
                error = "Expected '+' after string literal in PRINT";
                return false;
            }
            const std::string varName = trim(after.substr(1));
            if (!isIdentifier(varName)) {
                error = "Invalid variable name in PRINT concatenation";
                return false;
            }
            const std::uint8_t slot = declareOrLookupVar(varName);
            if (slot == kNoVar) {
                ins.textIdx = addString(literal + "0");
            } else {
                ins.textIdx = addString(literal);
                ins.a.var = slot;
            }
            out_.instructions.push_back(ins);
            return true;
        }

        // Case 2: Single variable: PRINT(varName)
        if (isIdentifier(inner)) {
            const std::uint8_t slot = declareOrLookupVar(inner);
            if (slot == kNoVar) {
                ins.textIdx = addString("0");
            } else {
                ins.textIdx = addString("");
                ins.a.var = slot;
            }
            out_.instructions.push_back(ins);
            return true;
        }

        error = "Invalid PRINT argument";
        return false;
    }

    bool parseFor(const std::string& stmt, int depth, std::uint64_t& executedLines, std::string& error) {
        if (depth >= kMaxForDepth) {
            error = "FOR nesting exceeds maximum depth of 3";
            return false;
        }
        std::string rest = trim(stmt.substr(3));
        if (rest.size() < 4 || rest.front() != '(' || rest.back() != ')') {
            error = "Invalid FOR syntax";
            return false;
        }
        std::string inner = trim(rest.substr(1, rest.size() - 2));
        if (inner.empty() || inner.front() != '[') {
            error = "FOR body must be enclosed in [...]";
            return false;
        }

        // Find matching ']'
        int bracketDepth = 0;
        bool inQuote = false;
        std::size_t closeBracket = std::string::npos;
        for (std::size_t i = 0; i < inner.size(); ++i) {
            const char c = inner[i];
            if (inQuote) {
                if (c == '\\' && i + 1 < inner.size()) {
                    ++i;
                    continue;
                }
                if (c == '"') inQuote = false;
                continue;
            }
            if (c == '"') {
                inQuote = true;
            } else if (c == '[') {
                ++bracketDepth;
            } else if (c == ']') {
                if (--bracketDepth == 0) {
                    closeBracket = i;
                    break;
                }
            }
        }
        if (closeBracket == std::string::npos) {
            error = "Unclosed '[' in FOR";
            return false;
        }

        std::string bodyRaw = trim(inner.substr(1, closeBracket - 1));
        std::string after = trim(inner.substr(closeBracket + 1));
        if (after.empty() || after.front() != ',') {
            error = "Expected ', <repeats>' in FOR";
            return false;
        }
        std::uint16_t repeats = 0;
        if (!parseClampedUint16(trim(after.substr(1)), repeats) || repeats == 0) {
            error = "Invalid FOR repeat count";
            return false;
        }

        // Allow either comma-separated or semicolon-separated statements inside FOR([...]).
        std::vector<std::string> bodyStmts;
        if (!splitTopLevel(bodyRaw, ';', bodyStmts, error)) return false;
        if (bodyStmts.size() == 1) {
            std::vector<std::string> commaStmts;
            std::string dummyErr;
            if (splitTopLevel(bodyRaw, ',', commaStmts, dummyErr) && commaStmts.size() > 1) {
                bodyStmts = std::move(commaStmts);
            }
        }
        if (bodyStmts.empty()) {
            error = "FOR body cannot be empty";
            return false;
        }

        const std::size_t loopIdx = out_.instructions.size();
        Instruction loopIns;
        loopIns.op = OpCode::For;
        loopIns.a.value = repeats;
        out_.instructions.push_back(loopIns);

        std::uint64_t bodyLines = 0;
        for (const std::string& sub : bodyStmts) {
            if (sub.empty()) {
                error = "Empty statement in FOR body";
                return false;
            }
            std::uint64_t subLines = 0;
            if (!parseStatement(sub, depth + 1, subLines, error)) return false;
            bodyLines += subLines;
        }

        out_.instructions[loopIdx].bodyLen =
            static_cast<std::uint32_t>(out_.instructions.size() - loopIdx - 1);
        executedLines = static_cast<std::uint64_t>(repeats) * bodyLines;
        return true;
    }

    bool parseStatement(const std::string& stmt, int depth, std::uint64_t& executedLines, std::string& error) {
        std::size_t pos = 0;
        while (pos < stmt.size() && (std::isalnum(static_cast<unsigned char>(stmt[pos])) || stmt[pos] == '_')) {
            ++pos;
        }
        if (pos == 0) {
            error = "Missing instruction opcode";
            return false;
        }
        const std::string opUpper = toUpper(stmt.substr(0, pos));

        if (opUpper == "PRINT") {
            executedLines = 1;
            return parsePrint(stmt, error);
        }
        if (opUpper == "FOR") {
            return parseFor(stmt, depth, executedLines, error);
        }

        std::string opcode;
        std::vector<std::string> args;
        if (!splitCallTokens(stmt, opcode, args)) {
            error = "Malformed instruction: " + stmt;
            return false;
        }

        Instruction ins;
        if (opcode == "DECLARE") {
            if (args.size() != 2 || !isIdentifier(args[0])) {
                error = "Invalid DECLARE syntax";
                return false;
            }
            std::uint16_t val = 0;
            if (!parseClampedUint16(args[1], val)) {
                error = "Invalid DECLARE value";
                return false;
            }
            ins.op = OpCode::Declare;
            ins.dst = declareOrLookupVar(args[0]);
            ins.ignoreDeclaration = (ins.dst == kNoVar);
            ins.a.value = val;
        } else if (opcode == "ADD" || opcode == "SUBTRACT") {
            if (args.size() != 3 || !isIdentifier(args[0])) {
                error = "Invalid " + opcode + " syntax";
                return false;
            }
            ins.op = (opcode == "ADD") ? OpCode::Add : OpCode::Subtract;
            ins.dst = declareOrLookupVar(args[0]);
            ins.ignoreDeclaration = (ins.dst == kNoVar);
            if (!parseOperand(args[1], ins.a) || !parseOperand(args[2], ins.b)) {
                error = "Invalid operand in " + opcode;
                return false;
            }
        } else if (opcode == "SLEEP") {
            if (args.size() != 1) {
                error = "Invalid SLEEP syntax";
                return false;
            }
            std::uint16_t ticks = 0;
            if (!parseClampedUint16(args[0], ticks)) {
                error = "Invalid SLEEP duration";
                return false;
            }
            ins.op = OpCode::Sleep;
            ins.a.value = ticks;
        } else if (opcode == "READ") {
            if (args.size() != 2 || !isIdentifier(args[0])) {
                error = "Invalid READ syntax";
                return false;
            }
            std::uint64_t addr = 0;
            if (!parseHexAddress(args[1], addr)) {
                error = "Invalid hex address in READ";
                return false;
            }
            ins.op = OpCode::Read;
            ins.dst = declareOrLookupVar(args[0]);
            ins.ignoreDeclaration = (ins.dst == kNoVar);
            ins.address = addr;
            ins.textIdx = addString(args[1]);
        } else if (opcode == "WRITE") {
            if (args.size() != 2) {
                error = "Invalid WRITE syntax";
                return false;
            }
            std::uint64_t addr = 0;
            if (!parseHexAddress(args[0], addr)) {
                error = "Invalid hex address in WRITE";
                return false;
            }
            if (!parseOperand(args[1], ins.a)) {
                error = "Invalid value/variable in WRITE";
                return false;
            }
            ins.op = OpCode::Write;
            ins.address = addr;
            ins.textIdx = addString(args[0]);
        } else {
            error = "Unknown instruction: " + opcode;
            return false;
        }

        out_.instructions.push_back(ins);
        executedLines = 1;
        return true;
    }

    ParsedProgram& out_;
    std::unordered_map<std::string, std::uint8_t> varSlots_;
};

}  // namespace

bool parseInstructions(const std::string& raw, ParsedProgram& out, std::string& error) {
    out = ParsedProgram{};
    std::string normalized;
    normalized.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size() && raw[i + 1] == '"') {
            normalized.push_back('"');
            ++i;
        } else {
            normalized.push_back(raw[i]);
        }
    }
    const std::string trimmed = trim(normalized);
    if (trimmed.empty()) {
        error = "Instruction list cannot be empty";
        return false;
    }

    Parser parser(out);
    std::uint64_t totalLines = 0;
    if (!parser.parseSequence(trimmed, 0, totalLines, error)) {
        out = ParsedProgram{};
        return false;
    }
    out.totalLines = totalLines;
    return true;
}
