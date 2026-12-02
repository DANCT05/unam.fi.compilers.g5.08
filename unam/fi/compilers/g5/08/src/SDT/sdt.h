#ifndef LL1_SDT_H
#define LL1_SDT_H

#include <string>
#include <vector>
#include <ostream>

#include "../Parser/parse_tree.h"
#include "../Token/token.h"

using namespace std;

// Historial independiente de la tabla de simbolos activa.
struct SemanticSymbol {
    string name, type, scope, kind;
    int line;
};
struct SemanticReport {
    bool showSymbols = false;
    bool showTrace = false;
    vector<SemanticSymbol> symbols;
    vector<string> actions;
};
void printSemanticSymbols(const SemanticReport& report, ostream& out);
void printSemanticTrace(const SemanticReport& report, ostream& out);

// Recorre el arbol LL(1) y evalua reglas semanticas.
// error: descripcion y linea del primer problema encontrado.
bool verifySDT(const ParseTree& tree, const vector<Token>& tokens,
               string& error, SemanticReport* report = nullptr);

#endif // LL1_SDT_H
