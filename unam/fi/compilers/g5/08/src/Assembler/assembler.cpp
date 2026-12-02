#include "assembler.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

#include "../VM/builtins.h"

using namespace std;

namespace {

string trim(const string& s) {
    size_t start = 0;
    while (start < s.size() && isspace((unsigned char)s[start])) start++;
    size_t end = s.size();
    while (end > start && isspace((unsigned char)s[end - 1])) end--;
    return s.substr(start, end - start);
}

string upper(string s) {
    for (char& c : s) c = (char)toupper((unsigned char)c);
    return s;
}

// Quita el comentario que empieza con ';' (fuera de cadenas).
string stripComment(const string& line) {
    bool inString = false;
    for (size_t i = 0; i < line.size(); i++) {
        if (line[i] == '"') inString = !inString;
        if (line[i] == ';' && !inString) return line.substr(0, i);
    }
    return line;
}

// Separa por comas fuera de cadenas.
vector<string> splitOperands(const string& text) {
    vector<string> parts;
    string current;
    bool inString = false;
    for (char c : text) {
        if (c == '"') inString = !inString;
        if (c == ',' && !inString) {
            parts.push_back(trim(current));
            current.clear();
        } else {
            current += c;
        }
    }
    if (!trim(current).empty() || !parts.empty()) parts.push_back(trim(current));
    return parts;
}

bool isIdentifier(const string& s) {
    if (s.empty()) return false;
    if (!(isalpha((unsigned char)s[0]) || s[0] == '_')) return false;
    for (char c : s) {
        if (!(isalnum((unsigned char)c) || c == '_' || c == '.')) return false;
    }
    return true;
}

bool isNumber(const string& s, bool& isFloat) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[i] == '+' || s[i] == '-') i++;
    size_t digits = 0;
    isFloat = false;
    while (i < s.size() && isdigit((unsigned char)s[i])) { i++; digits++; }
    if (i < s.size() && s[i] == '.') {
        isFloat = true;
        i++;
        while (i < s.size() && isdigit((unsigned char)s[i])) { i++; digits++; }
    }
    if (digits == 0) return false;
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
        isFloat = true;
        i++;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) i++;
        size_t expDigits = 0;
        while (i < s.size() && isdigit((unsigned char)s[i])) { i++; expDigits++; }
        if (expDigits == 0) return false;
    }
    return i == s.size();
}

// Convierte el texto de un operando. Devuelve false si no es valido.
bool parseOperand(const string& text, Operand& operand) {
    if (text.empty()) return false;

    if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
        operand.kind = Operand::Imm;
        operand.imm = Value::makeString(text.substr(1, text.size() - 2));
        return true;
    }

    bool isFloat = false;
    if (isNumber(text, isFloat)) {
        operand.kind = Operand::Imm;
        operand.imm = isFloat ? Value::makeFloat(strtod(text.c_str(), nullptr))
                              : Value::makeInt(strtoll(text.c_str(), nullptr, 10));
        return true;
    }

    string up = upper(text);
    if (up == "RV") {
        operand.kind = Operand::Reg;
        operand.reg = REG_RV;
        return true;
    }
    if (up.size() >= 2 && up[0] == 'R' &&
        all_of(up.begin() + 1, up.end(),
               [](char c) { return isdigit((unsigned char)c) != 0; })) {
        int number = atoi(up.c_str() + 1);
        if (number >= REG_RV) return false;   // R0..R15
        operand.kind = Operand::Reg;
        operand.reg = number;
        return true;
    }

    if (isIdentifier(text)) {
        operand.kind = Operand::Var;
        operand.name = text;
        return true;
    }
    return false;
}

struct OpInfo {
    const char* mnemonic;
    Op op;
    // 'W' = destino (reg/var), 'S' = fuente (cualquiera), 'L' = etiqueta,
    // 'N' = numero de argumentos (opcional), '-' = sin operando.
    const char* form;
};

const OpInfo OP_TABLE[] = {
    {"MOV", Op::MOV, "WS"}, {"ADD", Op::ADD, "WS"}, {"SUB", Op::SUB, "WS"},
    {"MUL", Op::MUL, "WS"}, {"DIV", Op::DIV, "WS"},
    {"NEG", Op::NEG, "W"},  {"NOT", Op::NOT, "W"},
    {"CVTF", Op::CVTF, "W"}, {"CVTI", Op::CVTI, "W"},
    {"CMP", Op::CMP, "SS"},
    {"JMP", Op::JMP, "L"}, {"JE", Op::JE, "L"}, {"JNE", Op::JNE, "L"},
    {"JL", Op::JL, "L"},   {"JLE", Op::JLE, "L"},
    {"JG", Op::JG, "L"},   {"JGE", Op::JGE, "L"},
    {"PUSH", Op::PUSH, "S"}, {"POP", Op::POP, "W"},
    {"CALL", Op::CALL, "LN"}, {"RET", Op::RET, "-"},
    {"PRINT", Op::PRINT, "S"}, {"HALT", Op::HALT, "-"}, {"NOP", Op::NOP, "-"},
};

const OpInfo* findOp(const string& mnemonic) {
    string up = upper(mnemonic);
    for (const OpInfo& info : OP_TABLE) {
        if (up == info.mnemonic) return &info;
    }
    return nullptr;
}

} // namespace

bool Assembler::assemble(const string& text, Program& program,
                         Diagnostics& diag) {
    program = Program();
    size_t errorsBefore = diag.count();

    int lineNumber = 0;
    int sourceLine = 0;   // lo fija la directiva .line
    string current;
    for (size_t i = 0; i <= text.size(); i++) {
        if (i == text.size() || text[i] == '\n') {
            lineNumber++;
            parseLine(current, lineNumber, program, sourceLine, diag);
            current.clear();
        } else {
            current += text[i];
        }
    }

    if (diag.count() == errorsBefore) {
        link(program, diag);
    }
    return diag.count() == errorsBefore;
}

bool Assembler::parseLine(const string& rawLine, int lineNumber,
                          Program& program, int& sourceLine,
                          Diagnostics& diag) {
    string line = trim(stripComment(rawLine));
    if (line.empty()) return true;

    // Linea de la cual se reportan los errores de ejecucion.
    int reportLine = sourceLine > 0 ? sourceLine : lineNumber;

    // Etiqueta al inicio: "NOMBRE:" (puede seguir una instruccion).
    size_t colon = line.find(':');
    if (colon != string::npos) {
        string name = trim(line.substr(0, colon));
        if (isIdentifier(name)) {
            if (program.labels.count(name) > 0) {
                diag.report(Phase::Link, "LNK002", lineNumber,
                            "label '" + name + "' is defined more than once");
                return false;
            }
            program.labels[name] = (int)program.code.size();
            line = trim(line.substr(colon + 1));
            if (line.empty()) return true;
        }
    }

    // Directivas.
    if (line[0] == '.') {
        size_t space = line.find_first_of(" \t");
        string directive = upper(line.substr(0, space));
        string rest = space == string::npos ? "" : trim(line.substr(space));

        if (directive == ".LINE") {
            sourceLine = atoi(rest.c_str());
            return true;
        }
        if (directive == ".FUNC") {
            vector<string> parts = splitOperands(rest);
            if (parts.size() != 2 || !isIdentifier(parts[0])) {
                diag.report(Phase::Link, "LNK003", lineNumber,
                            "usage: .func name, parameter_count");
                return false;
            }
            program.arity[parts[0]] = atoi(parts[1].c_str());
            return true;
        }
        if (directive == ".GLOBAL") {
            size_t equal = rest.find('=');
            string name = trim(rest.substr(0, equal));
            if (!isIdentifier(name)) {
                diag.report(Phase::Link, "LNK003", lineNumber,
                            "usage: .global name [= value]");
                return false;
            }
            Value initial;
            if (equal != string::npos) {
                Operand operand;
                if (!parseOperand(trim(rest.substr(equal + 1)), operand) ||
                    operand.kind != Operand::Imm) {
                    diag.report(Phase::Link, "LNK003", lineNumber,
                                "the initial value of .global must be a constant");
                    return false;
                }
                initial = operand.imm;
            }
            program.globals.push_back({name, initial});
            return true;
        }
        diag.report(Phase::Link, "LNK003", lineNumber,
                    "unknown directive '" + directive + "'");
        return false;
    }

    // Instruccion.
    size_t space = line.find_first_of(" \t");
    string mnemonic = line.substr(0, space);
    string rest = space == string::npos ? "" : trim(line.substr(space));

    const OpInfo* info = findOp(mnemonic);
    if (info == nullptr) {
        diag.report(Phase::Link, "LNK003", lineNumber,
                    "unknown instruction '" + mnemonic + "'");
        return false;
    }

    vector<string> operands = splitOperands(rest);
    string form = info->form;
    size_t required = 0;
    for (char c : form) {
        if (c == 'W' || c == 'S' || c == 'L') required++;
    }
    size_t maximum = required + (form.find('N') != string::npos ? 1 : 0);
    if (operands.size() < required || operands.size() > maximum) {
        diag.report(Phase::Link, "LNK003", lineNumber,
                    "invalid operands for " + upper(mnemonic) +
                    " (expected " + to_string(required) + ")");
        return false;
    }

    Instruction instruction;
    instruction.op = info->op;
    instruction.line = reportLine;
    instruction.text = upper(mnemonic) + (rest.empty() ? "" : " " + rest);

    for (size_t i = 0; i < operands.size(); i++) {
        char kind = form[i];
        Operand operand;

        if (kind == 'L') {
            if (!isIdentifier(operands[i])) {
                diag.report(Phase::Link, "LNK003", lineNumber,
                            "invalid label '" + operands[i] + "'");
                return false;
            }
            instruction.label = operands[i];
            continue;
        }
        if (kind == 'N') {
            bool isFloat = false;
            if (!isNumber(operands[i], isFloat) || isFloat) {
                diag.report(Phase::Link, "LNK003", lineNumber,
                            "the argument count must be an integer");
                return false;
            }
            instruction.argc = atoi(operands[i].c_str());
            continue;
        }

        if (!parseOperand(operands[i], operand)) {
            diag.report(Phase::Link, "LNK003", lineNumber,
                        "invalid operand '" + operands[i] + "'");
            return false;
        }
        if (kind == 'W' && operand.kind == Operand::Imm) {
            diag.report(Phase::Link, "LNK003", lineNumber,
                        "the destination of " + upper(mnemonic) +
                        " cannot be a constant");
            return false;
        }
        if (i == 0) instruction.a = operand;
        else instruction.b = operand;
    }

    program.code.push_back(instruction);
    return true;
}

bool Assembler::link(Program& program, Diagnostics& diag) {
    size_t errorsBefore = diag.count();

    for (Instruction& instruction : program.code) {
        bool isJump = instruction.op == Op::JMP || instruction.op == Op::JE ||
                      instruction.op == Op::JNE || instruction.op == Op::JL ||
                      instruction.op == Op::JLE || instruction.op == Op::JG ||
                      instruction.op == Op::JGE;

        if (isJump) {
            auto found = program.labels.find(instruction.label);
            if (found == program.labels.end()) {
                diag.report(Phase::Link, "LNK001", instruction.line,
                            "undefined reference to label '" +
                            instruction.label + "'");
                continue;
            }
            instruction.target = found->second;
        }

        if (instruction.op == Op::CALL) {
            auto found = program.labels.find(instruction.label);
            if (found != program.labels.end()) {
                instruction.target = found->second;
                auto arity = program.arity.find(instruction.label);
                if (arity != program.arity.end() &&
                    arity->second != instruction.argc) {
                    diag.report(Phase::Link, "LNK004", instruction.line,
                                "function '" + instruction.label +
                                "' expects " + to_string(arity->second) +
                                " argument(s) but was called with " +
                                to_string(instruction.argc));
                }
                continue;
            }
            const BuiltinInfo* builtin = findBuiltin(instruction.label);
            if (builtin == nullptr) {
                diag.report(Phase::Link, "LNK001", instruction.line,
                            "undefined reference to function '" +
                            instruction.label + "'");
                continue;
            }
            instruction.builtin = true;
            if (builtin->arity >= 0 && builtin->arity != instruction.argc) {
                diag.report(Phase::Link, "LNK004", instruction.line,
                            "built-in function '" + instruction.label +
                            "' expects " + to_string(builtin->arity) +
                            " argument(s) but was called with " +
                            to_string(instruction.argc));
            }
        }
    }

    auto start = program.labels.find("_start");
    program.entry = start != program.labels.end() ? start->second : 0;

    return diag.count() == errorsBefore;
}
