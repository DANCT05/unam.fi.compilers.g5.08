#include "sdt.h"
#include "symbol_table.h"
#include "../Parser/grammar.h"
#include <set>
#include <iomanip>
#include <algorithm>
#include <vector>

using namespace std;

// Devuelve el indice de un hijo; -1 significa que no existe.
int getChild(const ParseTree& tree, int nodeIndex, int childIndex) {
    if (nodeIndex < 0 || nodeIndex >= (int)tree.nodes.size()) {
        return -1;
    }
    const ParseNode& node = tree.nodes[nodeIndex];
    if (childIndex < 0 || childIndex >= (int)node.children.size()) {
        return -1;
    }
    return node.children[childIndex];
}

int getRule(const ParseTree& tree, int nodeIndex) {
    if (nodeIndex < 0 || nodeIndex >= (int)tree.nodes.size()) {
        return 0;
    }
    return tree.nodes[nodeIndex].ruleNumber;
}

string getLexeme(const ParseTree& tree,
                 const vector<Token>& tokens, int nodeIndex) {
    if (nodeIndex < 0 || nodeIndex >= (int)tree.nodes.size()) {
        return "";
    }
    int index = tree.nodes[nodeIndex].tokenIndex;
    if (index < 0 || index >= (int)tokens.size()) {
        return "";
    }
    return tokens[index].lexeme;
}

int getLine(const ParseTree& tree,
            const vector<Token>& tokens, int nodeIndex) {
    if (nodeIndex < 0 || nodeIndex >= (int)tree.nodes.size()) {
        return 1;
    }
    int index = tree.nodes[nodeIndex].tokenIndex;
    if (index < 0 || index >= (int)tokens.size()) {
        return 1;
    }
    return tokens[index].line;
}

bool isEmpty(const ParseTree& tree, int nodeIndex) {
    if (nodeIndex < 0 || nodeIndex >= (int)tree.nodes.size()) {
        return true;
    }
    const ParseNode& node = tree.nodes[nodeIndex];
    if (node.children.empty()) {
        return true;
    }
    int firstChild = node.children[0];
    if (firstChild < 0 || firstChild >= (int)tree.nodes.size()) {
        return true;
    }
    return tree.nodes[firstChild].symbol == "epsilon";
}

string getType(const ParseTree& tree,
               const vector<Token>& tokens, int nodeIndex) {
    if (nodeIndex < 0 || nodeIndex >= (int)tree.nodes.size()) {
        return "";
    }
    string symbol = tree.nodes[nodeIndex].symbol;
    if (symbol == "Tipo" || symbol == "TipoFuncion") {
        return getType(tree, tokens, getChild(tree, nodeIndex, 0));
    }
    return getLexeme(tree, tokens, nodeIndex);
}

// Politica de tipos: int->float se permite, float->int se rechaza.
bool compatibleTypes(const string& declared, const string& value) {
    // Una llamada a funcion produce un tipo desconocido que no validamos.
    if (value == "unknown") {
        return true;
    }
    if (declared == value) {
        return true;
    }
    if (declared == "float" && value == "int") {
        return true;
    }
    return false;
}

bool numericType(const string& type) {
    return type == "int" || type == "float";
}

// Produce un mensaje de error para un nodo que tiene un token valido.
string semanticError(const ParseTree& tree, const vector<Token>& tokens,
                     int nodeIndex, const string& detail) {
    return "Semantic error at line "
         + to_string(getLine(tree, tokens, nodeIndex)) + ": " + detail;
}

static void logSemantic(const SymbolTable& table, const string& message) {
    if (table.trace) table.trace->push_back(message);
}

// Declaracion anticipada: estas funciones se llaman mutuamente.
string inferExpressionType(SymbolTable& table, const ParseTree& tree,
                           const vector<Token>& tokens, int nodeIndex,
                           string& error);

// Consume los sufijos de operadores +, -, * y /.
string inferArithmeticTail(SymbolTable& table, const ParseTree& tree,
                           const vector<Token>& tokens, int nodeIndex,
                           const string& baseType, string& error) {
    if (error != "" || nodeIndex < 0 || isEmpty(tree, nodeIndex)) {
        return baseType;
    }
    int rule = getRule(tree, nodeIndex);
    if (rule == 45) {
        string afterTerm = inferArithmeticTail(
            table, tree, tokens, getChild(tree, nodeIndex, 0), baseType, error);
        if (error != "") {
            return "";
        }
        return inferArithmeticTail(
            table, tree, tokens, getChild(tree, nodeIndex, 1), afterTerm, error);
    }
    if (rule == 24 || rule == 25 || rule == 28 || rule == 29) {
        string rightType = inferExpressionType(
            table, tree, tokens, getChild(tree, nodeIndex, 1), error);
        if (error != "") {
            return "";
        }
        string op = getLexeme(tree, tokens, getChild(tree, nodeIndex, 0));
        // Si interviene una funcion, el resultado queda sin tipo conocido.
        if (baseType == "unknown" || rightType == "unknown") {
            logSemantic(table, "[EXPRESSION] " + baseType + " " + op + " " + rightType + " -> unknown (deferred)");
            return inferArithmeticTail(
                table, tree, tokens, getChild(tree, nodeIndex, 2),
                "unknown", error);
        }

        if (!numericType(baseType) || !numericType(rightType)) {
            logSemantic(table, "[EXPRESSION] " + baseType + " " + op + " " + rightType + " -> ERROR");
            error = semanticError(tree, tokens, getChild(tree, nodeIndex, 0),
                                  "arithmetic operator requires numeric types ("
                                  + baseType + " and " + rightType + ")");
            return "";
        }
        string combined = "int";
        if (baseType == "float" || rightType == "float") {
            combined = "float";
        }
        logSemantic(table, "[EXPRESSION] " + baseType + " " + op + " " + rightType + " -> " + combined);
        return inferArithmeticTail(
            table, tree, tokens, getChild(tree, nodeIndex, 2), combined, error);
    }
    error = "Semantic error: unknown arithmetic continuation";
    return "";
}

// Calcula un tipo sintetizado para una expresion de la gramatica.
string inferExpressionType(SymbolTable& table, const ParseTree& tree,
                           const vector<Token>& tokens, int nodeIndex,
                           string& error) {
    if (error != "") {
        return "";
    }
    if (nodeIndex < 0 || nodeIndex >= (int)tree.nodes.size()) {
        error = "Semantic error: invalid expression node";
        return "";
    }

    string symbol = tree.nodes[nodeIndex].symbol;
    int rule = getRule(tree, nodeIndex);

    // Tipos inferidos directamente del lexer.
    if (symbol == "TOKEN_CONSTANT") {
        string value = getLexeme(tree, tokens, nodeIndex);
        string type = value.find_first_of(".eE") != string::npos ? "float" : "int";
        logSemantic(table, "[LITERAL] " + value + " -> " + type);
        return type;
    }
    if (symbol == "TOKEN_LITERAL") {
        logSemantic(table, "[LITERAL] " + getLexeme(tree, tokens, nodeIndex) + " -> string");
        return "string";
    }
    if (symbol == "TOKEN_IDENTIFIER") {
        string name = getLexeme(tree, tokens, nodeIndex);
        auto found = table.symbols.find(name);
        if (found == table.symbols.end()) {
            logSemantic(table, "[LOOKUP] " + name + " -> ERROR (not declared)");
            error = semanticError(tree, tokens, nodeIndex,
                                  "variable '" + name + "' is not declared");
            return "";
        }
        logSemantic(table, "[LOOKUP] " + name + " -> " + found->second.type);
        return found->second.type;
    }

    // Expresion -> Termino ExpresionPrima
    // Termino -> Unario TerminoPrima
    if (rule == 23 || rule == 27) {
        string base = inferExpressionType(
            table, tree, tokens, getChild(tree, nodeIndex, 0), error);
        if (error != "") {
            return "";
        }
        return inferArithmeticTail(
            table, tree, tokens, getChild(tree, nodeIndex, 1), base, error);
    }

    // Unario -> (+|-) Unario
    // InicioSinId -> (+|-) Unario
    if (rule == 31 || rule == 32 || rule == 49 || rule == 50) {
        string valueType = inferExpressionType(
            table, tree, tokens, getChild(tree, nodeIndex, 1), error);
        if (error == "" && valueType != "unknown" && !numericType(valueType)) {
            error = semanticError(tree, tokens, getChild(tree, nodeIndex, 0),
                                  "unary operator requires a numeric type");
            return "";
        }
        return valueType;
    }

    // Unario -> Primario
    if (rule == 33) {
        return inferExpressionType(
            table, tree, tokens, getChild(tree, nodeIndex, 0), error);
    }

    // Primario o InicioSinId con numero/cadena.
    if (rule == 34 || rule == 35 || rule == 46 || rule == 47) {
        return inferExpressionType(
            table, tree, tokens, getChild(tree, nodeIndex, 0), error);
    }

    // Primario o InicioSinId con parentesis.
    if (rule == 37 || rule == 48) {
        return inferExpressionType(
            table, tree, tokens, getChild(tree, nodeIndex, 1), error);
    }

    // Primario -> id LlamadaFuncionPrima
    if (rule == 36) {
        int suffix = getChild(tree, nodeIndex, 1);
        if (getRule(tree, suffix) == 38) {
            // No validamos existencia, argumentos ni retorno de funciones.
            logSemantic(table, "[CALL] " + getLexeme(tree, tokens, getChild(tree, nodeIndex, 0)) + " -> unknown (deferred to CodeGen)");
            return "unknown";
        }
        return inferExpressionType(
            table, tree, tokens, getChild(tree, nodeIndex, 0), error);
    }

    // Asignacion -> id ContinuarAsignacion
    if (rule == 41) {
        int suffix = getChild(tree, nodeIndex, 1);
        if (getRule(tree, suffix) == 43) {
            error = "Semantic error: chained assignments are not supported";
            return "";
        }
        if (getRule(tree, suffix) != 44) {
            error = "Semantic error: unexpected assignment";
            return "";
        }
        int callSuffix = getChild(tree, suffix, 0);
        if (getRule(tree, callSuffix) == 38) {
            // El tipo del resultado de la llamada no se comprueba.
            logSemantic(table, "[CALL] " + getLexeme(tree, tokens, getChild(tree, nodeIndex, 0)) + " -> unknown (deferred to CodeGen)");
            return inferArithmeticTail(
                table, tree, tokens, getChild(tree, suffix, 1),
                "unknown", error);
        }
        string base = inferExpressionType(
            table, tree, tokens, getChild(tree, nodeIndex, 0), error);
        if (error != "") {
            return "";
        }
        return inferArithmeticTail(
            table, tree, tokens, getChild(tree, suffix, 1), base, error);
    }

    // Asignacion -> InicioSinId ContinuarExpresion
    if (rule == 42) {
        string base = inferExpressionType(
            table, tree, tokens, getChild(tree, nodeIndex, 0), error);
        if (error != "") {
            return "";
        }
        return inferArithmeticTail(
            table, tree, tokens, getChild(tree, nodeIndex, 1), base, error);
    }

    error = "Semantic error: unsupported expression (rule "
          + to_string(rule) + ", node " + displayGrammarSymbol(symbol) + ")";
    return "";
}

// Compara el tipo inferido de la inicializacion con el tipo declarado.
bool validateInitialization(SymbolTable& table, const ParseTree& tree,
                            const vector<Token>& tokens, int identifierNode,
                            int initNode, const string& declaredType,
                            string& error) {
    const string name = getLexeme(tree, tokens, identifierNode);
    if (isEmpty(tree, initNode)) {
        logSemantic(table, "[INITIALIZATION] " + name + " -> no initializer");
        return true; // Por ejemplo, int x;
    }
    if (getRule(tree, initNode) != 5) {
        error = "Semantic error: unexpected initialization";
        return false;
    }
    int assignmentNode = getChild(tree, initNode, 1);
    string valueType = inferExpressionType(
        table, tree, tokens, assignmentNode, error);
    if (error != "") {
        return false;
    }
    const bool compatible = compatibleTypes(declaredType, valueType);
    logSemantic(table, "[TYPE CHECK] " + name + ": " + declaredType + " = " + valueType
                         + (valueType == "unknown" ? " -> DEFERRED" : (compatible ? " -> OK" : " -> ERROR")));
    if (!compatible) {
        error = semanticError(tree, tokens, identifierNode,
                              "incompatible initialization of '" + name
                              + "': expected " + declaredType
                              + ", got " + valueType);
        return false;
    }
    return true;
}

// Contexto del analisis: una tabla de simbolos con las variables visibles
// y un conjunto de nombres declarados en cada ambito.
struct SDTContext {
    SymbolTable table;
    vector<set<string>> namesByScope;
    vector<SymbolTable> previousTables;
    SemanticReport* report = nullptr;
    vector<string> scopePaths;
    unsigned nextScope = 0;
};

// Al entrar en un bloque guardamos las variables visibles.
void enterScope(SDTContext& context, const string& label) {
    context.scopePaths.push_back(context.scopePaths.back() + "::" + label + "#" + to_string(++context.nextScope));
    logSemantic(context.table, "[SCOPE] Enter " + context.scopePaths.back());
    context.previousTables.push_back(context.table);
    context.namesByScope.push_back(set<string>());
}

// Al salir recuperamos las variables del ambito exterior.
void leaveScope(SDTContext& context) {
    if (context.previousTables.empty()) {
        return;
    }
    logSemantic(context.table, "[SCOPE] Exit " + context.scopePaths.back());
    context.scopePaths.pop_back();
    context.table = context.previousTables.back();
    context.previousTables.pop_back();
    context.namesByScope.pop_back();
}

// Registra una variable. Solo rechaza duplicados del mismo ambito.
bool registerVariable(SDTContext& context, const ParseTree& tree,
                      const vector<Token>& tokens, int identifierNode,
                      const string& type, string& error, const string& kind = "variable") {
    string name = getLexeme(tree, tokens, identifierNode);
    int line = getLine(tree, tokens, identifierNode);

    if (context.namesByScope.empty()) {
        error = "Semantic error: no active scope";
        return false;
    }

    set<string>& currentNames = context.namesByScope.back();
    if (currentNames.find(name) != currentNames.end()) {
        logSemantic(context.table, "[DECLARATION] " + name + " -> ERROR (duplicate in " + context.scopePaths.back() + ")");
        error = semanticError(tree, tokens, identifierNode,
                              "variable '" + name + "' is already declared");
        return false;
    }

    Symbol symbol;
    symbol.name = name;
    symbol.type = type;
    symbol.line = line;

    // Si ya existe fuera del ambito actual, permitimos ocultarla.
    // Si es un nombre nuevo, usamos el registro de la tabla de simbolos.
    if (context.table.symbols.find(name) == context.table.symbols.end()) {
        if (!declareSymbol(context.table, symbol)) {
            error = semanticError(tree, tokens, identifierNode,
                                  "could not register variable '" + name + "'");
            return false;
        }
    } else {
        context.table.symbols[name] = symbol;
    }

    currentNames.insert(name);
    if (context.report && context.report->showSymbols) {
        context.report->symbols.push_back({name, type, context.scopePaths.back(), kind, line});
    }
    logSemantic(context.table, "[DECLARATION] " + kind + " " + name + " : " + type
                               + " (line " + to_string(line) + ", " + context.scopePaths.back() + ") -> OK");
    return true;
}

// Recorre ListaVariables y ListaVariablesPrima, separadas por comas.
bool registerVariableList(SDTContext& context, const ParseTree& tree,
                          const vector<Token>& tokens, int nodeIndex,
                          const string& type, string& error) {
    if (isEmpty(tree, nodeIndex)) {
        return true;
    }

    int rule = getRule(tree, nodeIndex);
    int variableNode = -1;
    int nextNode = -1;

    if (rule == 1) {
        variableNode = getChild(tree, nodeIndex, 0);
        nextNode = getChild(tree, nodeIndex, 1);
    } else if (rule == 2) {
        variableNode = getChild(tree, nodeIndex, 1);
        nextNode = getChild(tree, nodeIndex, 2);
    } else {
        error = "Semantic error: unexpected variable list";
        return false;
    }

    if (getRule(tree, variableNode) != 4) {
        error = "Semantic error: unexpected variable node";
        return false;
    }

    int identifierNode = getChild(tree, variableNode, 0);
    int initNode = getChild(tree, variableNode, 1);

    if (!registerVariable(context, tree, tokens, identifierNode, type, error)) {
        return false;
    }
    if (!validateInitialization(context.table, tree, tokens,
                                identifierNode, initNode, type, error)) {
        return false;
    }
    return registerVariableList(context, tree, tokens, nextNode, type, error);
}

// Los parametros pertenecen al mismo ambito que el cuerpo de la funcion.
bool registerParameters(SDTContext& context, const ParseTree& tree,
                        const vector<Token>& tokens, int nodeIndex,
                        string& error) {
    if (nodeIndex < 0 || isEmpty(tree, nodeIndex)) {
        return true;
    }

    int rule = getRule(tree, nodeIndex);
    if (rule == 16) {
        int typeNode = getChild(tree, nodeIndex, 0);
        int identifierNode = getChild(tree, nodeIndex, 1);
        return registerVariable(context, tree, tokens, identifierNode,
                                getType(tree, tokens, typeNode), error, "parameter");
    }

    const ParseNode& node = tree.nodes[nodeIndex];
    for (int i = 0; i < (int)node.children.size(); i++) {
        int child = node.children[i];
        if (getRule(tree, child) != 0) {
            if (!registerParameters(context, tree, tokens, child, error)) {
                return false;
            }
        }
    }
    return true;
}

bool analyzeNode(SDTContext& context, const ParseTree& tree,
                 const vector<Token>& tokens, int nodeIndex, string& error);

// El bloque que forma el cuerpo principal de la funcion comparte ambito
// con los parametros. Los demas bloques abren uno nuevo.
bool analyzeBlock(SDTContext& context, const ParseTree& tree,
                  const vector<Token>& tokens, int blockNode,
                  bool newScope, string& error) {
    if (getRule(tree, blockNode) != 68) {
        error = "Semantic error: expected a block";
        return false;
    }

    if (newScope) {
        enterScope(context, "block");
    }

    // Bloque -> { ListaSentencias }
    bool result = analyzeNode(context, tree, tokens,
                              getChild(tree, blockNode, 1), error);

    if (newScope) {
        leaveScope(context);
    }
    return result;
}

// Analiza una funcion sin comprobar su existencia, retorno o llamadas.
// Solo registra parametros y revisa las declaraciones del cuerpo.
bool analyzeFunction(SDTContext& context, const ParseTree& tree,
                     const vector<Token>& tokens, int parametersNode,
                     int blockNode, string& error, const string& functionName) {
    enterScope(context, functionName);
    bool result = registerParameters(context, tree, tokens,
                                     parametersNode, error);
    if (result) {
        result = analyzeBlock(context, tree, tokens,
                              blockNode, false, error);
    }
    leaveScope(context);
    return result;
}

// Recorre el arbol y procesa declaraciones globales y locales.
bool analyzeNode(SDTContext& context, const ParseTree& tree,
                 const vector<Token>& tokens, int nodeIndex, string& error) {
    if (nodeIndex < 0) {
        return true;
    }

    int rule = getRule(tree, nodeIndex);

    // ElementoGlobal -> Tipo id ContinuacionGlobal
    if (rule == 92) {
        int typeNode = getChild(tree, nodeIndex, 0);
        int identifierNode = getChild(tree, nodeIndex, 1);
        int continuationNode = getChild(tree, nodeIndex, 2);
        int continuationRule = getRule(tree, continuationNode);

        if (continuationRule == 94) {
            // ContinuacionGlobal -> ( ParametrosOpc ) Bloque
            return analyzeFunction(context, tree, tokens,
                                   getChild(tree, continuationNode, 1),
                                   getChild(tree, continuationNode, 3), error,
                                   getLexeme(tree, tokens, identifierNode));
        }

        if (continuationRule != 95) {
            error = "Semantic error: unexpected global declaration";
            return false;
        }

        string type = getType(tree, tokens, typeNode);
        if (!registerVariable(context, tree, tokens,
                              identifierNode, type, error)) {
            return false;
        }
        int initNode = getChild(tree, continuationNode, 0);
        int variableListNode = getChild(tree, continuationNode, 1);
        if (!validateInitialization(context.table, tree, tokens,
                                    identifierNode, initNode, type, error)) {
            return false;
        }
        return registerVariableList(context, tree, tokens,
                                    variableListNode, type, error);
    }

    // ElementoGlobal -> void id ( ParametrosOpc ) Bloque
    if (rule == 93) {
        return analyzeFunction(context, tree, tokens,
                               getChild(tree, nodeIndex, 3),
                               getChild(tree, nodeIndex, 5), error,
                               getLexeme(tree, tokens, getChild(tree, nodeIndex, 1)));
    }

    // DefinicionFuncion, por si se utiliza esta produccion directamente.
    if (rule == 88) {
        return analyzeFunction(context, tree, tokens,
                               getChild(tree, nodeIndex, 3),
                               getChild(tree, nodeIndex, 5), error,
                               getLexeme(tree, tokens, getChild(tree, nodeIndex, 1)));
    }

    // Declaracion -> Tipo ListaVariables ;
    if (rule == 40) {
        string type = getType(tree, tokens, getChild(tree, nodeIndex, 0));
        return registerVariableList(context, tree, tokens,
                                    getChild(tree, nodeIndex, 1), type, error);
    }

    // InicializacionFor -> Tipo ListaVariables
    if (rule == 83) {
        string type = getType(tree, tokens, getChild(tree, nodeIndex, 0));
        return registerVariableList(context, tree, tokens,
                                    getChild(tree, nodeIndex, 1), type, error);
    }

    // SentenciaFor: su declaracion inicial dura hasta terminar el for.
    if (rule == 82) {
        enterScope(context, "for");
        const ParseNode& node = tree.nodes[nodeIndex];
        bool result = true;
        for (int i = 0; i < (int)node.children.size(); i++) {
            if (!analyzeNode(context, tree, tokens, node.children[i], error)) {
                result = false;
                break;
            }
        }
        leaveScope(context);
        return result;
    }

    // Bloque -> { ListaSentencias }
    if (rule == 68) {
        return analyzeBlock(context, tree, tokens, nodeIndex, true, error);
    }

    // Para las demas producciones, recorrer los hijos en orden.
    const ParseNode& node = tree.nodes[nodeIndex];
    for (int i = 0; i < (int)node.children.size(); i++) {
        if (!analyzeNode(context, tree, tokens, node.children[i], error)) {
            return false;
        }
    }
    return true;
}

bool verifySDT(const ParseTree& tree, const vector<Token>& tokens,
               string& error, SemanticReport* report) {
    error.clear();
    if (report) { report->symbols.clear(); report->actions.clear(); }
    if (tree.root < 0 || tree.root >= (int)tree.nodes.size()) {
        error = "Semantic error: empty parse tree";
        return false;
    }

    SDTContext context;
    initializeSymbolTable(context.table);
    context.report = report;
    if (report && report->showTrace) context.table.trace = &report->actions;
    context.scopePaths.push_back("global");
    logSemantic(context.table, "[SCOPE] Enter global");
    context.namesByScope.push_back(set<string>()); // Ambito global.

    bool ok = analyzeNode(context, tree, tokens, tree.root, error);
    logSemantic(context.table, "[SCOPE] Exit global");
    logSemantic(context.table, ok ? "[SDT] OK" : "[SDT] ERROR: " + error);
    return ok;
}


void printSemanticSymbols(const SemanticReport& report, ostream& out) {
    out << "\n========== SYMBOL TABLE ==========\n"
        << "Declaration history recorded by the SDT\n";
    size_t nw = 12, tw = 10, sw = 12, kw = 12;
    for (const auto& s : report.symbols) {
        nw = max(nw, s.name.size() + 2);
        tw = max(tw, s.type.size() + 2);
        sw = max(sw, s.scope.size() + 2);
        kw = max(kw, s.kind.size() + 2);
    }
    auto flags = out.flags();
    out << left << setw(nw) << "Identifier" << setw(tw) << "Type"
        << setw(sw) << "Scope" << setw(kw) << "Kind" << "Line\n";
    out << string(nw + tw + sw + kw + 4, '-') << '\n';
    for (const auto& s : report.symbols) {
        out << setw(nw) << s.name << setw(tw) << s.type << setw(sw) << s.scope
            << setw(kw) << s.kind << s.line << '\n';
    }
    out.flags(flags);
    out << "Total symbols: " << report.symbols.size() << '\n';
}

void printSemanticTrace(const SemanticReport& report, ostream& out) {
    out << "\n========== SEMANTIC TRACE (SDT) ==========\n";
    for (const auto& action : report.actions) out << action << '\n';
}
