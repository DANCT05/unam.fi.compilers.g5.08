#ifndef CODEGEN_CODEGEN_H
#define CODEGEN_CODEGEN_H

#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "../Common/diagnostics.h"
#include "../Parser/parse_tree.h"
#include "../Token/token.h"

using namespace std;

// Recorre el arbol LL(1) y emite ensamblador. Tambien valida variables,
// retornos, condiciones y llamadas.
class CodeGenerator {
public:
    CodeGenerator(const ParseTree& tree, const vector<Token>& tokens,
                  Diagnostics& diag);

    // Modo interprete: los identificadores desconocidos se resuelven al ejecutar.
    void setLenient(bool value) { lenient = value; }

    void setEntry(const string& name) { entry = name; }

    bool generate(string& assembly);

private:
    struct VarInfo {
        string asmName;
        string type;
    };

    struct FuncInfo {
        string name;
        string returnType;
        vector<string> paramTypes;
        vector<int> paramIdNodes;
        int blockNode = -1;
    };

    int child(int node, int index) const;
    int rule(int node) const;
    const string& symbol(int node) const;
    bool isEmpty(int node) const;
    string lexeme(int node) const;
    int firstToken(int node) const;
    int lineOf(int node) const;

    void semanticError(const string& code, int node, const string& message);
    void codegenError(int node, const string& message);

    void emit(const string& instruction);
    void emitLabel(const string& name);
    void emitComment(const string& text);
    void emitLine(int node);
    string newLabel(const string& prefix, int number);
    string reg(int depth);

    static bool compatible(const string& declared, const string& value);
    static bool numeric(const string& type);
    string typeOfTipo(int node) const;
    string defaultValue(const string& type) const;
    bool lookupVar(const string& name, VarInfo& info) const;
    string declareVar(const string& name, const string& type, int node);
    void convert(const string& destType, const string& srcType, int depth);
    string combine(const string& left, const string& right, int node);

    void collectProgram(int node);
    void collectParams(int node, FuncInfo& info);
    void collectElement(int node);
    void declareGlobal(int idNode, const string& type);
    void variableNodes(int idNode, int initNode, int listPrimaNode,
                       vector<pair<int, int>>& result) const;
    void genInitializer(const string& name, const string& type, int idNode,
                        int initNode);
    bool emptyContinue(int node) const;
    string checkComparable(const string& left, const string& right, int node);

    void genFunction(const FuncInfo& info, int blockNode);
    void genGlobalVariables(int elementNode);
    void genBlock(int node, bool newScope);
    void genStatements(int node);
    void genStatement(int node);
    void genDeclaration(int typeNode, int listNode);
    void genVariableList(const string& type, int node);
    void genVariable(const string& type, int variableNode);
    void genReturn(int node);
    void genIf(int node);
    void genWhile(int node);
    void genFor(int node);

    string genAssign(int node, int depth, bool needValue);
    string genExpression(int node, int depth);
    string genTerm(int node, int depth);
    string genUnary(int node, int depth);
    string genPrimary(int node, int depth);
    string genInicio(int node, int depth);
    string genContinue(int node, int depth, const string& baseType);
    string genAddTail(int node, int depth, string type);
    string genMulTail(int node, int depth, string type);
    string genCall(int idNode, int callNode, int depth);
    string genVariableLoad(int idNode, int depth);
    bool simpleOperand(int node, string& operand, string& type) const;
    void collectArguments(int node, vector<int>& arguments);

    void genConditionJumpFalse(int listNode, const string& label);
    void genBool(int listNode, int depth);
    void genConjunction(int node, int depth);
    void genLogical(int node, int depth);
    void genComparisonValue(int node, int depth);
    bool singleComparison(int listNode, int& comparisonNode) const;
    string comparisonOperatorJump(int opNode, bool invert) const;
    string genOperand(int node, int depth, string& operand);

    const ParseTree& tree;
    const vector<Token>& tokens;
    Diagnostics& diag;

    bool lenient = false;
    string entry;
    bool failed = false;
    bool depthReported = false;

    map<string, FuncInfo> functions;
    vector<string> functionOrder;
    vector<pair<string, string>> globalVars;      // nombre, tipo
    set<string> globalNames;
    vector<int> elements;                         // ElementoGlobal en orden
    vector<map<string, VarInfo>> scopes;          // 0 = global
    set<string> usedNames;                        // nombres asm de la funcion
    map<string, int> duplicateCounter;
    const FuncInfo* currentFunction = nullptr;
    int labelCounter = 0;
    int lastLine = -1;

    ostringstream header;
    ostringstream initCode;
    ostringstream functionCode;
    ostringstream* out = nullptr;
};

#endif // CODEGEN_CODEGEN_H
