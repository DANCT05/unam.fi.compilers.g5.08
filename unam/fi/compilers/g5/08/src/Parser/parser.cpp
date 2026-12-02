#include "parser.h"
#include "grammar.h"
#include "first_follow.h"
#include "parsing_table.h"

using namespace std;

string currentTerminal(const vector<Token>& tokens, int position) {
    if (position >= (int)tokens.size()) return "TOKEN_EOF";
    return tokenSymbol(tokens[position]);
}

string currentLexeme(const vector<Token>& tokens, int position) {
    if (position >= (int)tokens.size()) return "$";
    if (tokens[position].type == TOKEN_EOF) return "$";
    return tokens[position].lexeme;
}

int currentLine(const vector<Token>& tokens, int position) {
    if (tokens.empty()) return 1;
    if (position >= (int)tokens.size()) return tokens.back().line;
    return tokens[position].line;
}

bool syntaxError(const vector<Token>& tokens, int position, string& error,
                 const string& expected, const string& context) {
    error = "Syntax error at line " + to_string(currentLine(tokens, position));
    error += ": found '" + currentLexeme(tokens, position) + "'";
    error += " (" + currentTerminal(tokens, position) + ")";
    error += ". Expected: " + displayGrammarSymbol(expected);
    if (context != "") error += ". Context: " + displayGrammarSymbol(context);
    return false;
}

string productionText(int number, const Production& production) {
    string result = "[" + to_string(number) + "] " + displayGrammarSymbol(production.left) + " ->";
    if (production.right.empty()) return result + " epsilon";
    for (const string& symbol : production.right) result += " " + displayGrammarSymbol(symbol);
    return result;
}

struct StackEntry {
    string symbol;
    int nodeIndex;
};

bool analyzeTokens(const vector<Token>& tokens, string& error,
                   ParseTree& tree, ostream* trace) {
    tree.nodes.clear();
    tree.root = -1;
    error.clear();

    for (const Token& token : tokens) {
        if (token.type == TOKEN_ERROR) {
            error = "Lexical error at line " + to_string(token.line);
            error += ": '" + token.lexeme + "'";
            return false;
        }
    }

    ParseNode root;
    root.symbol = initialSymbol;
    tree.nodes.push_back(root);
    tree.root = 0;

    vector<StackEntry> stack;
    stack.push_back({"TOKEN_EOF", -1});
    stack.push_back({initialSymbol, tree.root});

    int position = 0;

    while (!stack.empty()) {
        StackEntry item = stack.back();
        stack.pop_back();

        string top = item.symbol;
        string terminal = currentTerminal(tokens, position);

        if (terminals.count(top) > 0) {
            if (top != terminal) {
                return syntaxError(tokens, position, error, top,
                                   "terminal matching");
            }

            if (item.nodeIndex >= 0) {
                tree.nodes[item.nodeIndex].tokenIndex = position;
            }
            if (trace != nullptr) {
                *trace << "Consume " << terminal << " ('"
                       << currentLexeme(tokens, position) << "')\n";
            }

            if (top == "TOKEN_EOF") {
                // Si el EOF es explicito, no deben existir tokens posteriores.
                if (position < (int)tokens.size() &&
                    position + 1 < (int)tokens.size()) {
                    return syntaxError(tokens, position + 1, error,
                                       "end of file", "tokens after EOF");
                }
                return true;
            }

            position++;
            continue;
        }

        if (nonterminals.count(top) == 0) {
            return syntaxError(tokens, position, error,
                               "valid grammar symbol", top);
        }

        int ruleNumber = 0;
        if (table[top].count(terminal) > 0) ruleNumber = table[top][terminal];

        if (ruleNumber == 0) {
            string expected;
            for (const auto& column : table[top]) {
                if (expected != "") expected += ", ";
                expected += column.first;
            }
            if (expected == "") expected = "no valid terminal";
            return syntaxError(tokens, position, error, expected, top);
        }

        const Production& production = productions[ruleNumber];
        tree.nodes[item.nodeIndex].ruleNumber = ruleNumber;

        if (trace != nullptr) {
            *trace << productionText(ruleNumber, production) << '\n';
        }

        if (production.right.empty()) {
            ParseNode empty;
            empty.symbol = epsilon;
            int emptyIndex = (int)tree.nodes.size();
            tree.nodes.push_back(empty);
            tree.nodes[item.nodeIndex].children.push_back(emptyIndex);
            continue;
        }

        vector<int> childIndices;
        for (const string& symbol : production.right) {
            ParseNode child;
            child.symbol = symbol;
            int childIndex = (int)tree.nodes.size();
            tree.nodes.push_back(child);
            childIndices.push_back(childIndex);
        }
        tree.nodes[item.nodeIndex].children = childIndices;

        for (int j = (int)production.right.size() - 1; j >= 0; j--) {
            stack.push_back({production.right[j], childIndices[j]});
        }
    }

    return syntaxError(tokens, position, error, "TOKEN_EOF", "empty stack");
}

bool parse(const vector<Token>& tokens, string& error,
           ParseTree& tree, ostream* trace) {

    loadGrammar();
    calculateFirst();
    calculateFollow();
    createPredictiveTable();

    //printFirst(first);
    //printFollow(follow);
    //printParsingTable();

    return analyzeTokens(tokens, error, tree, trace);
}

bool parse(const vector<Token>& tokens, string& error, ostream* trace) {
    ParseTree tree;
    return parse(tokens, error, tree, trace);
}


static void printTreeNode(
    const ParseTree& tree,
    const vector<Token>& tokens,
    int node,
    const string& prefix,
    bool isLast,
    bool isRoot
) {
    const ParseNode& n = tree.nodes[node];

    // Imprimir las conexiones del nodo
    cout << prefix;

    if (!isRoot) {
        cout << (isLast ? "└── " : "├── ");
    }

    // Imprimir el simbolo gramatical
    cout << displayGrammarSymbol(n.symbol);

    // Imprimir el numero de regla
    if (n.ruleNumber > 0) {
        cout << " (rule " << n.ruleNumber << ")";
    }

    // Imprimir el lexema y numero de linea
    if (n.tokenIndex >= 0 &&
        n.tokenIndex < (int)tokens.size()) {

        cout << " '" << tokens[n.tokenIndex].lexeme
             << "' (line "
             << tokens[n.tokenIndex].line << ")";
    }

    cout << "\n";

    // Construir el prefijo de los hijos
    string childPrefix = prefix;

    if (!isRoot) {
        childPrefix += isLast ? "    " : "│   ";
    }

    // Recorrer los hijos
    for (size_t i = 0; i < n.children.size(); i++) {

        bool lastChild = (i == n.children.size() - 1);

        printTreeNode(
            tree,
            tokens,
            n.children[i],
            childPrefix,
            lastChild,
            false
        );
    }
}

void printParseTree(
    const ParseTree& tree,
    const vector<Token>& tokens
) {
    if (tree.root == -1) {
        return;
    }

    printTreeNode(
        tree,
        tokens,
        tree.root,
        "",
        true,
        true
    );
}