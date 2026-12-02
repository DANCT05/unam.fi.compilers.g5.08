#include "diagnostics.h"

#include <sstream>

using namespace std;

void Diagnostics::setSource(const string& text, const string& label) {
    sourceLines.clear();
    sourceLabel = label;
    string current;
    for (char c : text) {
        if (c == '\n') {
            sourceLines.push_back(current);
            current.clear();
        } else if (c != '\r') {
            current += c;
        }
    }
    sourceLines.push_back(current);
}

void Diagnostics::report(Phase phase, const string& code, int line,
                         const string& message) {
    items.push_back({phase, code, line, message});
}

string Diagnostics::phaseName(Phase phase) {
    switch (phase) {
        case Phase::Lexical:  return "Lexical";
        case Phase::Syntax:   return "Syntax";
        case Phase::Semantic: return "Semantic";
        case Phase::CodeGen:  return "Code generation";
        case Phase::Link:     return "Linking";
        case Phase::Runtime:  return "Runtime";
    }
    return "Unknown";
}

void Diagnostics::print(ostream& out) const {
    for (const Diagnostic& item : items) {
        out << "[" << item.code << "] " << phaseName(item.phase) << " error";
        if (item.line > 0) {
            out << " at line " << item.line;
        }
        out << ": " << item.message << "\n";

        if (item.line > 0 && item.line <= (int)sourceLines.size()) {
            out << "    " << item.line << " | " << sourceLines[item.line - 1]
                << "\n";
        }
    }
    out << items.size() << " error(s) in total.\n";
}

int Diagnostics::exitCode() const {
    if (items.empty()) {
        return 0;
    }
    switch (items.front().phase) {
        case Phase::Lexical:  return 1;
        case Phase::Syntax:   return 2;
        case Phase::Semantic: return 3;
        case Phase::CodeGen:  return 4;
        case Phase::Link:     return 5;
        case Phase::Runtime:  return 6;
    }
    return 1;
}
