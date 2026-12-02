#ifndef ASSEMBLER_ASSEMBLER_H
#define ASSEMBLER_ASSEMBLER_H

#include <string>

#include "program.h"
#include "../Common/diagnostics.h"

using namespace std;

// Ensamblador de dos pasadas: lee instrucciones y etiquetas, luego enlaza
// saltos y llamadas.
class Assembler {
public:
    bool assemble(const string& text, Program& program, Diagnostics& diag);

private:
    bool parseLine(const string& rawLine, int lineNumber, Program& program,
                   int& sourceLine, Diagnostics& diag);
    bool link(Program& program, Diagnostics& diag);
};

#endif // ASSEMBLER_ASSEMBLER_H
