#ifndef ASSEMBLER_PROGRAM_H
#define ASSEMBLER_PROGRAM_H

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "../VM/value.h"

using namespace std;

// Registros de la maquina: R0..R15 y RV (registro de valor de retorno).
const int REG_COUNT = 17;
const int REG_RV = 16;

// Conjunto de instrucciones. Estilo de dos operandos, como el ejemplo del
// profesor: MOV Ri, a / CMP Ri, b / JNE ELSE_BLOCK / JMP END_IF.
enum class Op {
    MOV, ADD, SUB, MUL, DIV,
    NEG, NOT, CVTF, CVTI,
    CMP,
    JMP, JE, JNE, JL, JLE, JG, JGE,
    PUSH, POP,
    CALL, RET,
    PRINT, HALT, NOP
};

// Un operando: registro, constante inmediata o variable por nombre.
struct Operand {
    enum Kind { None, Reg, Imm, Var };
    Kind kind = None;
    int reg = -1;
    Value imm;
    string name;
};

struct Instruction {
    Op op = Op::NOP;
    Operand a;
    Operand b;
    string label;          // destino de saltos y llamadas (nombre)
    int target = -1;       // indice resuelto por el enlazador
    int argc = 0;          // numero de argumentos de CALL
    bool builtin = false;  // CALL a una funcion incorporada
    int line = 0;          // linea del fuente (o del .asm)
    string text;           // texto original, para trazas
};

// Resultado del ensamblado + enlace: listo para ejecutarse en la VM.
struct Program {
    vector<Instruction> code;
    map<string, int> labels;                  // etiqueta -> indice
    map<string, int> arity;                   // funcion -> n. de parametros
    vector<pair<string, Value>> globals;      // variables globales (.global)
    int entry = 0;
};

#endif // ASSEMBLER_PROGRAM_H
