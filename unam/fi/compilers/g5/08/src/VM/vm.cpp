#include "vm.h"

#include <cmath>

#include "builtins.h"

using namespace std;

VirtualMachine::VirtualMachine(const Program& programToRun, ostream& output)
    : program(programToRun), out(output) {
    for (const auto& global : program.globals) {
        globalVars.set(global.first, global.second);
    }
}

void VirtualMachine::setGlobal(const string& name, const Value& value) {
    globalVars.set(name, value);
}

bool VirtualMachine::run(Diagnostics& diag) {
    return execute(program.entry, "_start", diag);
}

bool VirtualMachine::runFunction(const string& name,
                                 const vector<Value>& args,
                                 Diagnostics& diag) {
    auto found = program.labels.find(name);
    if (found == program.labels.end()) {
        diag.report(Phase::Runtime, "RUN009", 0,
                    "function '" + name + "' is not defined");
        return false;
    }
    auto arity = program.arity.find(name);
    if (arity != program.arity.end() && arity->second != (int)args.size()) {
        diag.report(Phase::Runtime, "RUN008", 0,
                    "function '" + name + "' expects " +
                    to_string(arity->second) + " argument(s) but received " +
                    to_string(args.size()));
        return false;
    }

    // Primero se ejecutan los inicializadores de variables globales.
    auto init = program.labels.find("_init");
    if (init != program.labels.end()) {
        if (!execute(init->second, "_init", diag)) return false;
    }

    for (const Value& arg : args) dataStack.push_back(arg);
    return execute(found->second, name, diag);
}

Value VirtualMachine::read(const Operand& operand) {
    switch (operand.kind) {
        case Operand::Imm:
            return operand.imm;
        case Operand::Reg:
            if (!regs[operand.reg].isDefined()) {
                throw RuntimeError{"RUN002", "read from an uninitialized register"};
            }
            return regs[operand.reg];
        case Operand::Var: {
            if (!frames.empty()) {
                Value* local = frames.back().vars.find(operand.name);
                if (local != nullptr && local->isDefined()) return *local;
            }
            Value* global = globalVars.find(operand.name);
            if (global != nullptr && global->isDefined()) return *global;
            throw RuntimeError{"RUN002", "variable '" + operand.name +
                                         "' has no value"};
        }
        default:
            throw RuntimeError{"RUN006", "empty operand"};
    }
}

void VirtualMachine::write(const Operand& operand, const Value& value) {
    if (operand.kind == Operand::Reg) {
        regs[operand.reg] = value;
        return;
    }
    // Variable: local si ya existe, global si fue declarada, si no se
    // crea en el marco actual.
    if (!frames.empty() && frames.back().vars.has(operand.name)) {
        frames.back().vars.set(operand.name, value);
    } else if (globalVars.has(operand.name)) {
        globalVars.set(operand.name, value);
    } else if (!frames.empty()) {
        frames.back().vars.set(operand.name, value);
    } else {
        globalVars.set(operand.name, value);
    }
}

Value VirtualMachine::arithmetic(Op op, const Value& left, const Value& right) {
    if (!left.isNumeric() || !right.isNumeric()) {
        throw RuntimeError{"RUN006",
                           "arithmetic operation with non-numeric types (" +
                           left.typeName() + " and " + right.typeName() + ")"};
    }

    bool useFloat = left.getKind() == Value::Float ||
                    right.getKind() == Value::Float;

    if (op == Op::DIV) {
        if (right.asDouble() == 0.0) {
            throw RuntimeError{"RUN001", "division by zero"};
        }
    }

    if (useFloat) {
        double a = left.asDouble();
        double b = right.asDouble();
        switch (op) {
            case Op::ADD: return Value::makeFloat(a + b);
            case Op::SUB: return Value::makeFloat(a - b);
            case Op::MUL: return Value::makeFloat(a * b);
            default:      return Value::makeFloat(a / b);
        }
    }

    long long a = left.asInt();
    long long b = right.asInt();
    switch (op) {
        case Op::ADD: return Value::makeInt((long long)((unsigned long long)a + (unsigned long long)b));
        case Op::SUB: return Value::makeInt((long long)((unsigned long long)a - (unsigned long long)b));
        case Op::MUL: return Value::makeInt((long long)((unsigned long long)a * (unsigned long long)b));
        default:      return Value::makeInt(a / b);
    }
}

void VirtualMachine::callBuiltin(const Instruction& ins) {
    if ((int)dataStack.size() < ins.argc) {
        throw RuntimeError{"RUN007", "missing arguments on the stack for '" +
                                     ins.label + "'"};
    }
    vector<Value> args(dataStack.end() - ins.argc, dataStack.end());
    dataStack.resize(dataStack.size() - ins.argc);

    const BuiltinInfo* info = findBuiltin(ins.label);
    if (info != nullptr && info->numericArgs) {
        for (const Value& arg : args) {
            if (!arg.isNumeric()) {
                throw RuntimeError{"RUN006", "'" + ins.label +
                                   "' requires numeric arguments"};
            }
        }
    }

    Value result = Value::makeInt(0);
    if (ins.label == "sqrt") {
        if (args[0].asDouble() < 0.0) {
            throw RuntimeError{"RUN003", "sqrt of a negative number (" +
                                         args[0].toString() + ")"};
        }
        result = Value::makeFloat(sqrt(args[0].asDouble()));
    } else if (ins.label == "pow") {
        double value = pow(args[0].asDouble(), args[1].asDouble());
        if (std::isnan(value) || std::isinf(value)) {
            throw RuntimeError{"RUN003", "pow outside its domain"};
        }
        result = Value::makeFloat(value);
    } else if (ins.label == "abs") {
        if (args[0].getKind() == Value::Int) {
            long long v = args[0].asInt();
            result = Value::makeInt(v < 0 ? -v : v);
        } else {
            result = Value::makeFloat(fabs(args[0].asDouble()));
        }
    } else if (ins.label == "min") {
        result = args[0].asDouble() <= args[1].asDouble() ? args[0] : args[1];
    } else if (ins.label == "max") {
        result = args[0].asDouble() >= args[1].asDouble() ? args[0] : args[1];
    } else if (ins.label == "print") {
        for (size_t i = 0; i < args.size(); i++) {
            if (i > 0) out << " ";
            out << args[i].toString();
        }
        out << "\n";
    }
    regs[REG_RV] = result;
}

void VirtualMachine::captureWatched() {
    if (watched.empty()) return;
    for (const Frame& frame : frames) {
        if (frame.function == watched) watchedVars = frame.vars;
    }
}

bool VirtualMachine::execute(int startPc, const string& name,
                             Diagnostics& diag) {
    size_t baseDepth = frames.size();
    Frame base;
    base.returnPc = -1;
    base.function = name;
    base.savedRegs = regs;
    frames.push_back(base);

    int pc = startPc;
    bool finished = false;
    bool halted = false;

    try {
        while (!finished && !halted) {
            if (pc < 0 || pc >= (int)program.code.size()) {
                halted = true;   // se acabo el codigo: fin normal
                break;
            }
            const Instruction& ins = program.code[pc];

            stepCount++;
            if (stepCount > stepLimit) {
                throw RuntimeError{"RUN005",
                    "exceeded the limit of " + to_string(stepLimit) +
                    " instructions (possible infinite loop)"};
            }
            if (traceStream != nullptr) {
                *traceStream << "  [" << pc << "] " << ins.text << "\n";
            }

            int next = pc + 1;
            step(ins, next, finished, halted);
            pc = next;
        }
    } catch (const RuntimeError& error) {
        int line = (startPc >= 0 && !program.code.empty() && 
                    pc >= 0 && pc < (int)program.code.size())
                   ? program.code[pc].line : 0;
        diag.report(Phase::Runtime, error.code, line, error.message);
        captureWatched();
        frames.resize(baseDepth);
        return false;
    }

    if (halted) {
        captureWatched();
        frames.resize(baseDepth);
    }
    return true;
}

void VirtualMachine::step(const Instruction& ins, int& pc, bool& finished,
                          bool& halted) {
    switch (ins.op) {
        case Op::NOP:
            break;

        case Op::MOV:
            write(ins.a, read(ins.b));
            break;

        case Op::ADD:
        case Op::SUB:
        case Op::MUL:
        case Op::DIV:
            write(ins.a, arithmetic(ins.op, read(ins.a), read(ins.b)));
            break;

        case Op::NEG: {
            Value v = read(ins.a);
            if (!v.isNumeric()) {
                throw RuntimeError{"RUN006", "NEG requires a number"};
            }
            write(ins.a, v.getKind() == Value::Int
                         ? Value::makeInt(-v.asInt())
                         : Value::makeFloat(-v.asDouble()));
            break;
        }

        case Op::NOT:
            write(ins.a, Value::makeInt(read(ins.a).truthy() ? 0 : 1));
            break;

        case Op::CVTF: {
            Value v = read(ins.a);
            if (!v.isNumeric()) {
                throw RuntimeError{"RUN006", "CVTF requires a number"};
            }
            write(ins.a, Value::makeFloat(v.asDouble()));
            break;
        }

        case Op::CVTI: {
            Value v = read(ins.a);
            if (!v.isNumeric()) {
                throw RuntimeError{"RUN006", "CVTI requires a number"};
            }
            write(ins.a, Value::makeInt(v.asInt()));
            break;
        }

        case Op::CMP: {
            Value left = read(ins.a);
            Value right = read(ins.b);
            if (left.isNumeric() && right.isNumeric()) {
                if (left.getKind() == Value::Int && right.getKind() == Value::Int) {
                    long long a = left.asInt(), b = right.asInt();
                    compareFlag = a < b ? -1 : (a > b ? 1 : 0);
                } else {
                    double a = left.asDouble(), b = right.asDouble();
                    compareFlag = a < b ? -1 : (a > b ? 1 : 0);
                }
            } else if (left.getKind() == Value::String &&
                       right.getKind() == Value::String) {
                int c = left.asString().compare(right.asString());
                compareFlag = c < 0 ? -1 : (c > 0 ? 1 : 0);
            } else {
                throw RuntimeError{"RUN006", "CMP between incompatible types (" +
                                   left.typeName() + " and " + right.typeName() + ")"};
            }
            break;
        }

        case Op::JMP: pc = ins.target; break;
        case Op::JE:  if (compareFlag == 0) pc = ins.target; break;
        case Op::JNE: if (compareFlag != 0) pc = ins.target; break;
        case Op::JL:  if (compareFlag < 0)  pc = ins.target; break;
        case Op::JLE: if (compareFlag <= 0) pc = ins.target; break;
        case Op::JG:  if (compareFlag > 0)  pc = ins.target; break;
        case Op::JGE: if (compareFlag >= 0) pc = ins.target; break;

        case Op::PUSH:
            dataStack.push_back(read(ins.a));
            break;

        case Op::POP:
            if (dataStack.empty()) {
                throw RuntimeError{"RUN007", "POP with an empty data stack"};
            }
            write(ins.a, dataStack.back());
            dataStack.pop_back();
            break;

        case Op::PRINT:
            out << read(ins.a).toString() << "\n";
            break;

        case Op::CALL:
            if (ins.builtin) {
                callBuiltin(ins);
            } else {
                if ((int)frames.size() >= maxDepth) {
                    throw RuntimeError{"RUN004",
                        "call stack overflow (recursion too deep)"};
                }
                Frame frame;
                frame.returnPc = pc;       // pc ya apunta a la siguiente
                frame.function = ins.label;
                frame.savedRegs = regs;
                frames.push_back(frame);
                pc = ins.target;
            }
            break;

        case Op::RET: {
            Value result = regs[REG_RV];
            if (frames.back().function == watched) {
                watchedVars = frames.back().vars;
            }
            Frame frame = frames.back();
            frames.pop_back();
            regs = frame.savedRegs;
            regs[REG_RV] = result;
            if (frame.returnPc == -1) {
                finished = true;
            } else {
                pc = frame.returnPc;
            }
            break;
        }

        case Op::HALT:
            halted = true;
            break;
    }
}
