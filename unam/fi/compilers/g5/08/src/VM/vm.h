#ifndef VM_VM_H
#define VM_VM_H

#include <array>
#include <ostream>
#include <string>
#include <vector>

#include "environment.h"
#include "value.h"
#include "../Assembler/program.h"
#include "../Common/diagnostics.h"

using namespace std;

// Maquina virtual: registros R0..R15 y RV, pila de datos y pila de llamadas.
class VirtualMachine {
public:
    VirtualMachine(const Program& program, ostream& out);

    void setTrace(ostream* stream) { traceStream = stream; }
    void setStepLimit(long long limit) { stepLimit = limit; }
    void setGlobal(const string& name, const Value& value);
    // Guarda las variables locales de esta funcion al terminar.
    void watchFunction(const string& name) { watched = name; }

    bool run(Diagnostics& diag);

    bool runFunction(const string& name, const vector<Value>& args,
                     Diagnostics& diag);

    Value returnValue() const { return regs[REG_RV]; }
    const Environment& globals() const { return globalVars; }
    const Environment& watchedLocals() const { return watchedVars; }
    long long steps() const { return stepCount; }

private:
    struct Frame {
        int returnPc;
        string function;
        Environment vars;
        array<Value, REG_COUNT> savedRegs;
    };

    struct RuntimeError {
        string code;
        string message;
    };

    bool execute(int startPc, const string& name, Diagnostics& diag);
    void step(const Instruction& ins, int& pc, bool& finished, bool& halted);

    Value read(const Operand& operand);
    void write(const Operand& operand, const Value& value);
    Value arithmetic(Op op, const Value& left, const Value& right);
    void callBuiltin(const Instruction& ins);
    void captureWatched();

    const Program& program;
    ostream& out;
    ostream* traceStream = nullptr;
    long long stepLimit = 5000000;
    long long stepCount = 0;
    int maxDepth = 5000;
    string watched;

    array<Value, REG_COUNT> regs;
    int compareFlag = 0;
    vector<Value> dataStack;
    vector<Frame> frames;
    Environment globalVars;
    Environment watchedVars;
};

#endif // VM_VM_H
