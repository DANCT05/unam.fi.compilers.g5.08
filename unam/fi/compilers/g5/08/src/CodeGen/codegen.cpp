#include "codegen.h"

#include <cctype>

#include "../VM/builtins.h"

using namespace std;

CodeGenerator::CodeGenerator(const ParseTree& parseTree,
                             const vector<Token>& tokenList, Diagnostics& d)
    : tree(parseTree), tokens(tokenList), diag(d) {}

int CodeGenerator::child(int node, int index) const {
    if (node < 0 || node >= (int)tree.nodes.size()) return -1;
    const ParseNode& n = tree.nodes[node];
    if (index < 0 || index >= (int)n.children.size()) return -1;
    return n.children[index];
}

int CodeGenerator::rule(int node) const {
    if (node < 0 || node >= (int)tree.nodes.size()) return 0;
    return tree.nodes[node].ruleNumber;
}

const string& CodeGenerator::symbol(int node) const {
    static const string none;
    if (node < 0 || node >= (int)tree.nodes.size()) return none;
    return tree.nodes[node].symbol;
}

bool CodeGenerator::isEmpty(int node) const {
    if (node < 0 || node >= (int)tree.nodes.size()) return true;
    const ParseNode& n = tree.nodes[node];
    if (n.children.empty()) return true;
    return tree.nodes[n.children[0]].symbol == "epsilon";
}

string CodeGenerator::lexeme(int node) const {
    if (node < 0 || node >= (int)tree.nodes.size()) return "";
    int index = tree.nodes[node].tokenIndex;
    if (index < 0 || index >= (int)tokens.size()) return "";
    return tokens[index].lexeme;
}

int CodeGenerator::firstToken(int node) const {
    if (node < 0 || node >= (int)tree.nodes.size()) return -1;
    const ParseNode& n = tree.nodes[node];
    if (n.tokenIndex >= 0) return n.tokenIndex;
    for (int c : n.children) {
        int found = firstToken(c);
        if (found >= 0) return found;
    }
    return -1;
}

int CodeGenerator::lineOf(int node) const {
    int index = firstToken(node);
    if (index < 0 || index >= (int)tokens.size()) return 0;
    return tokens[index].line;
}

void CodeGenerator::semanticError(const string& code, int node,
                                  const string& message) {
    failed = true;
    diag.report(Phase::Semantic, code, lineOf(node), message);
}

void CodeGenerator::codegenError(int node, const string& message) {
    failed = true;
    int line = lineOf(node);
    if (line == 0) line = lastLine > 0 ? lastLine : 0;
    diag.report(Phase::CodeGen, "GEN001", line, message);
}

void CodeGenerator::emit(const string& instruction) {
    *out << "    " << instruction << "\n";
}

void CodeGenerator::emitLabel(const string& name) {
    *out << name << ":\n";
}

void CodeGenerator::emitComment(const string& text) {
    *out << "    ; " << text << "\n";
}

void CodeGenerator::emitLine(int node) {
    int line = lineOf(node);
    if (line > 0 && line != lastLine) {
        *out << "    .line " << line << "\n";
        lastLine = line;
    }
}

string CodeGenerator::newLabel(const string& prefix, int number) {
    return prefix + "_" + to_string(number);
}

string CodeGenerator::reg(int depth) {
    if (depth > 15) {
        if (!depthReported) {
            depthReported = true;
            codegenError(-1, "expression too complex: ran out of "
                             "registers R0..R15");
        }
        depth = 15;
    }
    return "R" + to_string(depth);
}

// Politica del SDT: int -> float permitido; float -> int rechazado.
bool CodeGenerator::compatible(const string& declared, const string& value) {
    if (value == "unknown" || declared == "unknown") return true;
    if (declared == value) return true;
    if (declared == "float" && value == "int") return true;
    return false;
}

bool CodeGenerator::numeric(const string& type) {
    return type == "int" || type == "float" || type == "unknown";
}

string CodeGenerator::typeOfTipo(int node) const {
    const string& sym = symbol(node);
    if (sym == "Tipo" || sym == "TipoFuncion") return typeOfTipo(child(node, 0));
    return lexeme(node);
}

string CodeGenerator::defaultValue(const string& type) const {
    if (type == "float") return "0.0";
    if (type == "string") return "\"\"";
    return "0";
}

bool CodeGenerator::lookupVar(const string& name, VarInfo& info) const {
    for (int i = (int)scopes.size() - 1; i >= 0; i--) {
        auto found = scopes[i].find(name);
        if (found != scopes[i].end()) {
            info = found->second;
            return true;
        }
    }
    return false;
}

// Evita que una variable del programa se confunda con un registro (R3, RV).
static bool looksLikeRegister(const string& name) {
    string up;
    for (char c : name) up += (char)toupper((unsigned char)c);
    if (up == "RV") return true;
    if (up.size() >= 2 && up[0] == 'R') {
        for (size_t i = 1; i < up.size(); i++) {
            if (!isdigit((unsigned char)up[i])) return false;
        }
        return true;
    }
    return false;
}

string CodeGenerator::declareVar(const string& name, const string& type,
                                 int node) {
    if (scopes.back().count(name) > 0) {
        semanticError("SEM002", node,
                      "variable '" + name + "' is already declared");
    }

    string asmName = name;
    if (looksLikeRegister(asmName)) asmName += "_v";

    // Dentro de una funcion, un nombre repetido (sombra) o igual a una
    // global recibe un sufijo para que sea unico en el marco.
    if (scopes.size() > 1) {
        if (usedNames.count(asmName) > 0 || globalNames.count(asmName) > 0) {
            string base = asmName;
            do {
                asmName = base + "." + to_string(++duplicateCounter[base]);
            } while (usedNames.count(asmName) > 0);
        }
        usedNames.insert(asmName);
    }

    scopes.back()[name] = {asmName, type};
    return asmName;
}

void CodeGenerator::convert(const string& destType, const string& srcType,
                            int depth) {
    if (destType == "float" && (srcType == "int" || srcType == "unknown")) {
        emit("CVTF " + reg(depth));
    } else if (destType == "int" && srcType == "unknown") {
        emit("CVTI " + reg(depth));
    }
}

string CodeGenerator::combine(const string& left, const string& right,
                              int node) {
    if (!numeric(left) || !numeric(right)) {
        semanticError("SEM005", node,
                      "arithmetic operator requires numeric types (" +
                      left + " and " + right + ")");
        return "unknown";
    }
    if (left == "unknown" || right == "unknown") return "unknown";
    if (left == "float" || right == "float") return "float";
    return "int";
}

string CodeGenerator::checkComparable(const string& left, const string& right,
                                      int node) {
    if (left == "unknown" || right == "unknown") return "int";
    if (numeric(left) && numeric(right)) return "int";
    if (left == "string" && right == "string") return "int";
    semanticError("SEM005", node,
                  "cannot compare types " + left + " and " + right);
    return "int";
}

void CodeGenerator::collectProgram(int node) {
    while (node >= 0 && rule(node) == 90) {
        int element = child(node, 0);
        elements.push_back(element);
        collectElement(element);
        node = child(node, 1);
    }
}

void CodeGenerator::collectParams(int node, FuncInfo& info) {
    if (node < 0 || isEmpty(node)) return;
    int r = rule(node);
    if (r == 16) {
        info.paramTypes.push_back(typeOfTipo(child(node, 0)));
        info.paramIdNodes.push_back(child(node, 1));
        return;
    }
    const ParseNode& n = tree.nodes[node];
    for (int c : n.children) {
        if (rule(c) != 0) collectParams(c, info);
    }
}

void CodeGenerator::declareGlobal(int idNode, const string& type) {
    string name = lexeme(idNode);
    if (scopes[0].count(name) > 0) {
        semanticError("SEM002", idNode,
                      "variable '" + name + "' is already declared");
        return;
    }
    string asmName = name;
    if (looksLikeRegister(asmName)) asmName += "_v";
    scopes[0][name] = {asmName, type};
    globalNames.insert(asmName);
    globalVars.push_back({asmName, type});
}

void CodeGenerator::variableNodes(int idNode, int initNode, int primaNode,
                                  vector<pair<int, int>>& result) const {
    result.push_back({idNode, initNode});
    while (primaNode >= 0 && rule(primaNode) == 2) {
        int variable = child(primaNode, 1);
        result.push_back({child(variable, 0), child(variable, 1)});
        primaNode = child(primaNode, 2);
    }
}

void CodeGenerator::collectElement(int node) {
    int r = rule(node);

    if (r == 92) {
        string type = typeOfTipo(child(node, 0));
        int idNode = child(node, 1);
        int cont = child(node, 2);

        if (rule(cont) == 94) {
            FuncInfo info;
            info.name = lexeme(idNode);
            info.returnType = type;
            collectParams(child(cont, 1), info);
            info.blockNode = child(cont, 3);
            if (functions.count(info.name) > 0) {
                semanticError("SEM008", idNode,
                              "function '" + info.name + "' is defined more than once");
                return;
            }
            functions[info.name] = info;
            functionOrder.push_back(info.name);
        } else {
            vector<pair<int, int>> vars;
            variableNodes(idNode, child(cont, 0), child(cont, 1), vars);
            for (auto& v : vars) declareGlobal(v.first, type);
        }
    } else if (r == 93) {
        FuncInfo info;
        int idNode = child(node, 1);
        info.name = lexeme(idNode);
        info.returnType = "void";
        collectParams(child(node, 3), info);
        info.blockNode = child(node, 5);
        if (functions.count(info.name) > 0) {
            semanticError("SEM008", idNode,
                          "function '" + info.name + "' is defined more than once");
            return;
        }
        functions[info.name] = info;
        functionOrder.push_back(info.name);
    }
}

bool CodeGenerator::generate(string& assembly) {
    failed = false;
    scopes.clear();
    scopes.push_back(map<string, VarInfo>());   // ambito global

    // Pasada 1.
    collectProgram(tree.root);

    // Punto de entrada de _start.
    if (entry.empty()) {
        auto found = functions.find("main");
        if (found != functions.end() && found->second.paramTypes.empty()) {
            entry = "main";
        }
    }
    if (!entry.empty() && functions.count(entry) == 0) entry.clear();

    // Pasada 2: inicializadores globales.
    out = &initCode;
    lastLine = -1;
    for (int element : elements) {
        if (rule(element) != 92) continue;
        int cont = child(element, 2);
        if (rule(cont) != 95) continue;

        string type = typeOfTipo(child(element, 0));
        vector<pair<int, int>> vars;
        variableNodes(child(element, 1), child(cont, 0), child(cont, 1), vars);
        for (auto& v : vars) {
            string name = lexeme(v.first);
            VarInfo info;
            if (!lookupVar(name, info)) continue;
            emitLine(v.first);
            genInitializer(info.asmName, type, v.first, v.second);
        }
    }

    // Pasada 2: funciones.
    out = &functionCode;
    for (const string& name : functionOrder) {
        genFunction(functions[name], functions[name].blockNode);
    }

    // Ensamblado final.
    ostringstream result;

    for (const auto& global : globalVars) {
        result << ".global " << global.first << "\n";
    }
    result << "\n_start:\n";
    result << "    CALL _init, 0\n";
    if (!entry.empty()) {
        result << "    CALL " << entry << ", 0\n";
    }
    result << "    HALT\n\n";
    result << ".func _init, 0\n_init:\n";
    result << initCode.str();
    result << "    RET\n\n";
    result << functionCode.str();

    assembly = result.str();
    return !failed;
}

void CodeGenerator::genFunction(const FuncInfo& info, int blockNode) {
    currentFunction = &info;
    scopes.resize(1);
    scopes.push_back(map<string, VarInfo>());
    usedNames.clear();
    duplicateCounter.clear();
    lastLine = -1;

    emitComment("function " + info.name + " : " + info.returnType);
    *out << ".func " << info.name << ", " << info.paramTypes.size() << "\n";
    emitLabel(info.name);

    // Los argumentos se apilaron en orden; se sacan en orden inverso.
    vector<string> parameterNames;
    for (size_t i = 0; i < info.paramTypes.size(); i++) {
        string name = lexeme(info.paramIdNodes[i]);
        parameterNames.push_back(
            declareVar(name, info.paramTypes[i], info.paramIdNodes[i]));
    }
    for (int i = (int)parameterNames.size() - 1; i >= 0; i--) {
        emit("POP " + parameterNames[i]);
    }

    genBlock(blockNode, false);

    emit("MOV RV, 0");
    emit("RET");
    *out << "\n";

    scopes.resize(1);
    currentFunction = nullptr;
}

void CodeGenerator::genBlock(int node, bool newScope) {
    if (rule(node) != 68) return;
    if (newScope) scopes.push_back(map<string, VarInfo>());
    genStatements(child(node, 1));
    if (newScope) scopes.pop_back();
}

void CodeGenerator::genStatements(int node) {
    while (node >= 0 && rule(node) == 69) {
        genStatement(child(node, 0));
        node = child(node, 1);
    }
}

void CodeGenerator::genStatement(int node) {
    int r = rule(node);
    int inner = child(node, 0);
    emitLine(node);

    switch (r) {
        case 71:   // Declaracion
            genDeclaration(child(inner, 0), child(inner, 1));
            break;
        case 72:   // Asignacion ;
            genAssign(inner, 0, false);
            break;
        case 73:
            genReturn(inner);
            break;
        case 74:
            genIf(inner);
            break;
        case 75:
            genFor(inner);
            break;
        case 76:
            genWhile(inner);
            break;
        case 77:
            genBlock(inner, true);
            break;
        default:   // ';' vacio
            break;
    }
}

void CodeGenerator::genDeclaration(int typeNode, int listNode) {
    genVariableList(typeOfTipo(typeNode), listNode);
}

void CodeGenerator::genVariableList(const string& type, int node) {
    while (node >= 0 && !isEmpty(node)) {
        int r = rule(node);
        int variable = -1;
        int next = -1;
        if (r == 1) {
            variable = child(node, 0);
            next = child(node, 1);
        } else if (r == 2) {
            variable = child(node, 1);
            next = child(node, 2);
        } else {
            return;
        }
        genVariable(type, variable);
        node = next;
    }
}

void CodeGenerator::genVariable(const string& type, int variableNode) {
    int idNode = child(variableNode, 0);
    int initNode = child(variableNode, 1);
    // Politica del SDT: la variable se declara antes de su inicializador.
    string asmName = declareVar(lexeme(idNode), type, idNode);
    genInitializer(asmName, type, idNode, initNode);
}

void CodeGenerator::genInitializer(const string& name, const string& type,
                                   int idNode, int initNode) {
    if (isEmpty(initNode)) {
        // C deja la variable sin valor; aqui se inicializa en cero.
        emit("MOV " + name + ", " + defaultValue(type));
        return;
    }

    int assignment = child(initNode, 1);
    string operand, simpleType;
    if (simpleOperand(assignment, operand, simpleType)) {
        if (!compatible(type, simpleType)) {
            semanticError("SEM003", idNode,
                          "incompatible initialization of '" + lexeme(idNode) +
                          "': expected " + type + ", got " + simpleType);
            return;
        }
        bool needsConversion =
            (type == "float" && (simpleType == "int" || simpleType == "unknown")) ||
            (type == "int" && simpleType == "unknown");
        if (!needsConversion) {
            emit("MOV " + name + ", " + operand);
            return;
        }
    }

    string valueType = genAssign(assignment, 0, true);
    if (!compatible(type, valueType)) {
        semanticError("SEM003", idNode,
                      "incompatible initialization of '" + lexeme(idNode) +
                      "': expected " + type + ", got " + valueType);
        return;
    }
    convert(type, valueType, 0);
    emit("MOV " + name + ", R0");
}

void CodeGenerator::genReturn(int node) {
    // SentenciaRetorno -> return Asignacion ;
    int assignment = child(node, 1);
    string type = genAssign(assignment, 0, true);

    if (currentFunction == nullptr) return;
    const string& expected = currentFunction->returnType;

    if (expected == "void") {
        semanticError("SEM006", node,
                      "void function '" + currentFunction->name +
                      "' cannot return a value");
    } else if (!compatible(expected, type)) {
        semanticError("SEM006", node,
                      "incompatible return value in '" + currentFunction->name +
                      "': expected " + expected + ", got " + type);
    } else {
        convert(expected, type, 0);
    }
    emit("MOV RV, R0");
    emit("RET");
}

void CodeGenerator::genIf(int node) {
    // if ( ListaComparaciones ) Bloque ElseOpcional
    int n = ++labelCounter;
    int condition = child(node, 2);
    int thenBlock = child(node, 4);
    int elseNode = child(node, 5);
    bool hasElse = rule(elseNode) == 80;

    string elseLabel = newLabel("ELSE_BLOCK", n);
    string endLabel = newLabel("END_IF", n);

    emitComment("if: jump to the following label if the condition is false: " +
                string(hasElse ? "ELSE_BLOCK" : "END_IF"));
    genConditionJumpFalse(condition, hasElse ? elseLabel : endLabel);
    genBlock(thenBlock, true);

    if (hasElse) {
        emit("JMP " + endLabel);
        emitLabel(elseLabel);
        genBlock(child(elseNode, 1), true);
    }
    emitLabel(endLabel);
}

void CodeGenerator::genWhile(int node) {
    int n = ++labelCounter;
    string startLabel = newLabel("WHILE", n);
    string endLabel = newLabel("END_WHILE", n);

    emitLabel(startLabel);
    genConditionJumpFalse(child(node, 2), endLabel);
    genBlock(child(node, 4), true);
    emit("JMP " + startLabel);
    emitLabel(endLabel);
}

void CodeGenerator::genFor(int node) {
    // for ( Init ; Cond ; Update ) Bloque
    int n = ++labelCounter;
    string startLabel = newLabel("FOR", n);
    string endLabel = newLabel("END_FOR", n);

    scopes.push_back(map<string, VarInfo>());   // ambito del for

    int init = child(node, 2);
    if (rule(init) == 83) {
        genDeclaration(child(init, 0), child(init, 1));
    } else if (rule(init) == 84) {
        genAssign(child(init, 0), 0, false);
    }

    emitLabel(startLabel);
    genConditionJumpFalse(child(node, 4), endLabel);
    genBlock(child(node, 8), true);

    int update = child(node, 6);
    genAssign(child(update, 0), 0, false);
    emit("JMP " + startLabel);
    emitLabel(endLabel);

    scopes.pop_back();
}

bool CodeGenerator::emptyContinue(int node) const {
    return isEmpty(child(node, 0)) && isEmpty(child(node, 1));
}

// Detecta operandos que no necesitan registro: constantes, cadenas y
// variables. Sin efectos secundarios (no reporta errores).
bool CodeGenerator::simpleOperand(int node, string& operand,
                                  string& type) const {
    const string& sym = symbol(node);
    int r = rule(node);

    if (sym == "TOKEN_CONSTANT") {
        operand = lexeme(node);
        type = operand.find_first_of(".eE") != string::npos ? "float" : "int";
        return true;
    }
    if (sym == "TOKEN_LITERAL") {
        operand = lexeme(node);
        type = "string";
        return true;
    }
    if (sym == "TOKEN_IDENTIFIER") {
        string name = lexeme(node);
        VarInfo info;
        if (lookupVar(name, info)) {
            operand = info.asmName;
            type = info.type;
            return true;
        }
        if (lenient) {
            operand = name;
            type = "unknown";
            return true;
        }
        return false;
    }

    if (sym == "Asignacion") {
        if (r == 42) {
            int inicio = child(node, 0);
            if (rule(inicio) != 46 && rule(inicio) != 47) return false;
            if (!emptyContinue(child(node, 1))) return false;
            return simpleOperand(child(inicio, 0), operand, type);
        }
        if (r == 41) {
            int cont = child(node, 1);
            if (rule(cont) != 44) return false;
            if (rule(child(cont, 0)) != 39) return false;
            if (!emptyContinue(child(cont, 1))) return false;
            return simpleOperand(child(node, 0), operand, type);
        }
        return false;
    }
    if (sym == "Expresion" || sym == "Termino") {
        if (!isEmpty(child(node, 1))) return false;
        return simpleOperand(child(node, 0), operand, type);
    }
    if (sym == "Unario") {
        if (r != 33) return false;
        return simpleOperand(child(node, 0), operand, type);
    }
    if (sym == "Primario") {
        if (r == 34 || r == 35) return simpleOperand(child(node, 0), operand, type);
        if (r == 36 && rule(child(node, 1)) == 39) {
            return simpleOperand(child(node, 0), operand, type);
        }
        return false;
    }
    return false;
}

// Genera el operando derecho de una operacion: inmediato/variable si es
// simple; si no, evalua en el registro de profundidad 'depth'.
string CodeGenerator::genOperand(int node, int depth, string& operand) {
    string type;
    if (simpleOperand(node, operand, type)) return type;

    operand = reg(depth);
    const string& sym = symbol(node);
    if (sym == "Expresion") return genExpression(node, depth);
    if (sym == "Termino") return genTerm(node, depth);
    return genUnary(node, depth);
}

string CodeGenerator::genVariableLoad(int idNode, int depth) {
    string name = lexeme(idNode);
    VarInfo info;
    if (lookupVar(name, info)) {
        emit("MOV " + reg(depth) + ", " + info.asmName);
        return info.type;
    }
    if (lenient) {
        emit("MOV " + reg(depth) + ", " + name);
        return "unknown";
    }
    semanticError("SEM001", idNode, "variable '" + name + "' is not declared");
    emit("MOV " + reg(depth) + ", 0");
    return "unknown";
}

void CodeGenerator::collectArguments(int node, vector<int>& arguments) {
    // ListaArgumentos -> Expresion ListaArgumentosPrima | epsilon
    if (node < 0 || isEmpty(node)) return;
    arguments.push_back(child(node, 0));
    int prima = child(node, 1);
    while (prima >= 0 && rule(prima) == 9) {
        arguments.push_back(child(prima, 1));
        prima = child(prima, 2);
    }
}

string CodeGenerator::genCall(int idNode, int callNode, int depth) {
    string name = lexeme(idNode);
    vector<int> arguments;
    collectArguments(child(callNode, 1), arguments);

    auto user = functions.find(name);
    const BuiltinInfo* builtin = findBuiltin(name);
    string returnType = "unknown";

    if (user != functions.end()) {
        const FuncInfo& info = user->second;
        returnType = info.returnType;
        if (info.paramTypes.size() != arguments.size()) {
            semanticError("SEM007", idNode,
                          "function '" + name + "' expects " +
                          to_string(info.paramTypes.size()) +
                          " argument(s) but was called with " +
                          to_string(arguments.size()));
        }
    } else if (builtin != nullptr) {
        returnType = builtin->returnType;
        if (builtin->arity >= 0 && builtin->arity != (int)arguments.size()) {
            semanticError("SEM007", idNode,
                          "built-in function '" + name + "' expects " +
                          to_string(builtin->arity) +
                          " argument(s) but was called with " +
                          to_string(arguments.size()));
        }
    } else {
        semanticError("SEM007", idNode, "function '" + name + "' is not defined");
    }

    for (size_t i = 0; i < arguments.size(); i++) {
        string expected = "unknown";
        if (user != functions.end() && i < user->second.paramTypes.size()) {
            expected = user->second.paramTypes[i];
        }

        string operand, type;
        bool simple = simpleOperand(arguments[i], operand, type);
        if (!simple) {
            type = genExpression(arguments[i], depth);
            operand = reg(depth);
        }

        bool bad = false;
        if (user != functions.end()) {
            bad = !compatible(expected, type);
        } else if (builtin != nullptr && builtin->numericArgs) {
            bad = !numeric(type);
        }
        if (bad) {
            semanticError("SEM007", arguments[i],
                          "argument " + to_string(i + 1) + " of '" + name +
                          "': expected " +
                          (user != functions.end() ? expected : string("numeric")) +
                          ", got " + type);
        }

        bool needsConversion = user != functions.end() &&
            ((expected == "float" && (type == "int" || type == "unknown")) ||
             (expected == "int" && type == "unknown"));
        if (needsConversion) {
            if (simple) emit("MOV " + reg(depth) + ", " + operand);
            convert(expected, type, depth);
            operand = reg(depth);
        }
        emit("PUSH " + operand);
    }

    emit("CALL " + name + ", " + to_string(arguments.size()));
    if (returnType != "void") {
        emit("MOV " + reg(depth) + ", RV");
    }
    return returnType;
}

string CodeGenerator::genPrimary(int node, int depth) {
    switch (rule(node)) {
        case 34:
        case 35: {
            int terminal = child(node, 0);
            emit("MOV " + reg(depth) + ", " + lexeme(terminal));
            if (rule(node) == 35) return "string";
            string text = lexeme(terminal);
            return text.find_first_of(".eE") != string::npos ? "float" : "int";
        }
        case 36: {
            int suffix = child(node, 1);
            if (rule(suffix) == 38) return genCall(child(node, 0), suffix, depth);
            return genVariableLoad(child(node, 0), depth);
        }
        case 37:
            return genExpression(child(node, 1), depth);
    }
    return "unknown";
}

string CodeGenerator::genUnary(int node, int depth) {
    int r = rule(node);
    if (r == 33) return genPrimary(child(node, 0), depth);

    // Unario -> + Unario | - Unario
    string type = genUnary(child(node, 1), depth);
    if (!numeric(type)) {
        semanticError("SEM005", child(node, 0),
                      "unary operator requires a numeric type (got " +
                      type + ")");
        return "unknown";
    }
    if (r == 32) emit("NEG " + reg(depth));
    return type;
}

string CodeGenerator::genMulTail(int node, int depth, string type) {
    while (node >= 0 && !isEmpty(node)) {
        int r = rule(node);   // 28 = *, 29 = /
        int opNode = child(node, 0);
        int operandNode = child(node, 1);

        string operand;
        string rightType = genOperand(operandNode, depth + 1, operand);
        type = combine(type, rightType, opNode);
        emit(string(r == 28 ? "MUL " : "DIV ") + reg(depth) + ", " + operand);
        node = child(node, 2);
    }
    return type;
}

string CodeGenerator::genAddTail(int node, int depth, string type) {
    while (node >= 0 && !isEmpty(node)) {
        int r = rule(node);   // 24 = +, 25 = -
        int opNode = child(node, 0);
        int operandNode = child(node, 1);

        string operand;
        string rightType = genOperand(operandNode, depth + 1, operand);
        type = combine(type, rightType, opNode);
        emit(string(r == 24 ? "ADD " : "SUB ") + reg(depth) + ", " + operand);
        node = child(node, 2);
    }
    return type;
}

string CodeGenerator::genTerm(int node, int depth) {
    // Termino -> Unario TerminoPrima
    string type = genUnary(child(node, 0), depth);
    return genMulTail(child(node, 1), depth, type);
}

string CodeGenerator::genExpression(int node, int depth) {
    // Expresion -> Termino ExpresionPrima
    string type = genTerm(child(node, 0), depth);
    return genAddTail(child(node, 1), depth, type);
}

string CodeGenerator::genContinue(int node, int depth,
                                  const string& baseType) {
    // ContinuarExpresion -> TerminoPrima ExpresionPrima
    string type = genMulTail(child(node, 0), depth, baseType);
    return genAddTail(child(node, 1), depth, type);
}

string CodeGenerator::genInicio(int node, int depth) {
    switch (rule(node)) {
        case 46:
        case 47: {
            int terminal = child(node, 0);
            emit("MOV " + reg(depth) + ", " + lexeme(terminal));
            if (rule(node) == 47) return "string";
            string text = lexeme(terminal);
            return text.find_first_of(".eE") != string::npos ? "float" : "int";
        }
        case 48:
            return genExpression(child(node, 1), depth);
        case 49:
        case 50: {
            string type = genUnary(child(node, 1), depth);
            if (!numeric(type)) {
                semanticError("SEM005", child(node, 0),
                              "unary operator requires a numeric type (got " +
                              type + ")");
                return "unknown";
            }
            if (rule(node) == 50) emit("NEG " + reg(depth));
            return type;
        }
    }
    return "unknown";
}

// Asignacion -> id ContinuarAsignacion | InicioSinId ContinuarExpresion
// El valor de la asignacion queda en el registro 'depth' si needValue.
string CodeGenerator::genAssign(int node, int depth, bool needValue) {
    int r = rule(node);

    if (r == 42) {
        string type = genInicio(child(node, 0), depth);
        return genContinue(child(node, 1), depth, type);
    }

    if (r != 41) return "unknown";

    int idNode = child(node, 0);
    int suffix = child(node, 1);

    if (rule(suffix) == 44) {
        // id [llamada] ContinuarExpresion: es una expresion.
        int callPart = child(suffix, 0);
        string type;
        if (rule(callPart) == 38) {
            type = genCall(idNode, callPart, depth);
        } else {
            type = genVariableLoad(idNode, depth);
        }
        return genContinue(child(suffix, 1), depth, type);
    }

    // ContinuarAsignacion -> = Asignacion : id = valor
    string name = lexeme(idNode);
    VarInfo target;
    bool known = lookupVar(name, target);
    if (!known) {
        if (lenient) {
            target = {name, "unknown"};
        } else {
            semanticError("SEM001", idNode,
                          "variable '" + name + "' is not declared");
            target = {name, "unknown"};
        }
    }

    int inner = child(suffix, 1);
    string operand, simpleType;
    if (!needValue && simpleOperand(inner, operand, simpleType)) {
        if (!compatible(target.type, simpleType)) {
            semanticError("SEM004", idNode,
                          "incompatible assignment to '" + name +
                          "': expected " + target.type + ", got " +
                          simpleType);
            return target.type;
        }
        bool needsConversion =
            (target.type == "float" && (simpleType == "int" || simpleType == "unknown")) ||
            (target.type == "int" && simpleType == "unknown");
        if (!needsConversion) {
            emit("MOV " + target.asmName + ", " + operand);
            return target.type;
        }
    }

    string valueType = genAssign(inner, depth, true);
    if (!compatible(target.type, valueType)) {
        semanticError("SEM004", idNode,
                      "incompatible assignment to '" + name +
                      "': expected " + target.type + ", got " +
                      valueType);
        return target.type;
    }
    convert(target.type, valueType, depth);
    emit("MOV " + target.asmName + ", " + reg(depth));
    return target.type == "unknown" ? valueType : target.type;
}

// Salto cuando el operador es verdadero (invert = false) o falso (true).
string CodeGenerator::comparisonOperatorJump(int opNode, bool invert) const {
    switch (rule(opNode)) {
        case 54: return invert ? "JNE" : "JE";
        case 55: return invert ? "JL"  : "JGE";
        case 56: return invert ? "JG"  : "JLE";
        case 57: return invert ? "JLE" : "JG";
        case 58: return invert ? "JGE" : "JL";
        case 59: return invert ? "JE"  : "JNE";
    }
    return "JNE";
}

bool CodeGenerator::singleComparison(int listNode, int& comparisonNode) const {
    // ListaComparaciones -> Conjuncion ListaComparacionesPrima(vacia)
    if (!isEmpty(child(listNode, 1))) return false;
    int conj = child(listNode, 0);
    if (!isEmpty(child(conj, 1))) return false;
    int logical = child(conj, 0);
    if (rule(logical) != 66) return false;
    int comparison = child(logical, 0);
    if (rule(child(comparison, 1)) != 52) return false;
    comparisonNode = comparison;
    return true;
}

void CodeGenerator::genConditionJumpFalse(int listNode, const string& label) {
    int comparison = -1;
    if (singleComparison(listNode, comparison)) {
        // Caso comun: MOV R0, a / CMP R0, b / Jcc etiqueta
        string leftType = genExpression(child(comparison, 0), 0);
        int tail = child(comparison, 1);     // ComparacionOpc -> Op Expresion
        string operand;
        string rightType = genOperand(child(tail, 1), 1, operand);
        checkComparable(leftType, rightType, child(tail, 0));
        emit("CMP R0, " + operand);
        emit(comparisonOperatorJump(child(tail, 0), true) + " " + label);
        return;
    }

    genBool(listNode, 0);
    emit("CMP R0, 0");
    emit("JE " + label);
}

void CodeGenerator::genBool(int listNode, int depth) {
    // ListaComparaciones -> Conjuncion { || Conjuncion } (cortocircuito)
    string endLabel = newLabel("L_OR", ++labelCounter);
    bool usedLabel = false;

    genConjunction(child(listNode, 0), depth);
    int prima = child(listNode, 1);
    while (prima >= 0 && rule(prima) == 61) {
        emit("CMP " + reg(depth) + ", 0");
        emit("JNE " + endLabel);
        usedLabel = true;
        genConjunction(child(prima, 1), depth);
        prima = child(prima, 2);
    }
    if (usedLabel) emitLabel(endLabel);
}

void CodeGenerator::genConjunction(int node, int depth) {
    // Conjuncion -> ComparacionLogica { && ComparacionLogica }
    string endLabel = newLabel("L_AND", ++labelCounter);
    bool usedLabel = false;

    genLogical(child(node, 0), depth);
    int prima = child(node, 1);
    while (prima >= 0 && rule(prima) == 64) {
        emit("CMP " + reg(depth) + ", 0");
        emit("JE " + endLabel);
        usedLabel = true;
        genLogical(child(prima, 1), depth);
        prima = child(prima, 2);
    }
    if (usedLabel) emitLabel(endLabel);
}

void CodeGenerator::genLogical(int node, int depth) {
    if (rule(node) == 66) {
        genComparisonValue(child(node, 0), depth);
    } else {
        // ! ( Comparacion )
        genComparisonValue(child(node, 2), depth);
        emit("NOT " + reg(depth));
    }
}

// Deja 0 o 1 en el registro 'depth'.
void CodeGenerator::genComparisonValue(int node, int depth) {
    string leftType = genExpression(child(node, 0), depth);
    int tail = child(node, 1);
    string setLabel = newLabel("L_CMP", ++labelCounter);

    if (rule(tail) == 52) {
        string operand;
        string rightType = genOperand(child(tail, 1), depth + 1, operand);
        checkComparable(leftType, rightType, child(tail, 0));
        emit("CMP " + reg(depth) + ", " + operand);
        emit("MOV " + reg(depth) + ", 1");
        emit(comparisonOperatorJump(child(tail, 0), false) + " " + setLabel);
        emit("MOV " + reg(depth) + ", 0");
    } else {
        // Sin operador: verdadero si es distinto de cero.
        emit("CMP " + reg(depth) + ", 0");
        emit("MOV " + reg(depth) + ", 1");
        emit("JNE " + setLabel);
        emit("MOV " + reg(depth) + ", 0");
    }
    emitLabel(setLabel);
}
