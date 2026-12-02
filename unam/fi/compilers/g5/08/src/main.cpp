#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "Assembler/assembler.h"
#include "CodeGen/codegen.h"
#include "Common/diagnostics.h"
#include "Lexer/lexer_utils.h"
#include "Parser/parser.h"
#include "SDT/sdt.h"
#include "VM/vm.h"

using namespace std;

namespace {

struct Options {
    enum Mode { Compile, Interpret, Assemble };

    Mode mode = Compile;
    string file;                 // archivo de entrada
    string inlineCode;           // codigo de -e
    bool hasInline = false;
    bool showTokens = false;
    bool showTree = false;
    bool showSymbols = false;
    bool showSemantic = false;
    bool showAsm = false;
    bool emitOnly = false;       // generar y no ejecutar
    bool noRun = false;
    bool trace = false;
    string outputAsm;            // -o
    string callFunction;         // --call
    vector<string> callArgs;
    vector<pair<string, string>> presets;   // --set
    long long maxSteps = 5000000;
};

void printUsage() {
    cout <<
"Usage: main [options] [file]\n"
"\n"
"Modes (selected by options or file extension):\n"
"  file.c / .txt        Compiler: compiles to assembly and executes\n"
"  file.asm             Assembler: assembles, links, and executes\n"
"  -e \"code\"            Interpreter: executes standalone statements\n"
"  -i file              Interpreter: executes standalone statements from a file\n"
"\n"
"Options:\n"
"  -S, --emit-asm       Only generates and displays assembly (does not execute)\n"
"  --asm                Displays generated assembly and then executes\n"
"  -o file.asm          Saves generated assembly\n"
"  --no-run             Analyzes and generates code, but does not execute\n"
"  --call \"f(5, 2.5)\"  Executes function f with the given arguments\n"
"  --set name=value     Sets a global variable before execution\n"
"  --tokens             Displays the token table\n"
"  --tree               Displays the parse tree\n"
"  --symbols            Displays the symbol table history\n"
"  --semantic           Displays SDT actions\n"
"  --trace              Traces each executed instruction\n"
"  --max-steps N        Instruction limit (default: 5000000)\n"
"  -h, --help           Displays this help message\n"
"\n"
"With no arguments, reads cadena_de_prueba.txt.\n";
}

bool readFile(const string& path, string& content) {
    ifstream file(path.c_str(), ios::binary);
    if (!file.is_open()) return false;
    content.assign((istreambuf_iterator<char>(file)),
                   istreambuf_iterator<char>());
    return true;
}

bool endsWith(const string& text, const string& suffix) {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// Convierte "5", "2.5" o "\"hola\"" en un Value.
Value parseValue(const string& text) {
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
        return Value::makeString(text.substr(1, text.size() - 2));
    }
    char* end = nullptr;
    if (text.find_first_of(".eE") != string::npos) {
        double d = strtod(text.c_str(), &end);
        if (end != text.c_str() && *end == '\0') return Value::makeFloat(d);
    } else {
        long long n = strtoll(text.c_str(), &end, 10);
        if (end != text.c_str() && *end == '\0') return Value::makeInt(n);
    }
    return Value::makeString(text);
}

// Extract the line and message from the "... error at line N: " prefix.
int extractLine(const string& error) {
    size_t pos = error.find("line ");
    if (pos == string::npos) return 0;
    return atoi(error.c_str() + pos + 5);
}

string extractMessage(const string& error) {
    size_t pos = error.find("line ");
    if (pos != string::npos) {
        size_t colon = error.find(": ", pos);
        if (colon != string::npos) return error.substr(colon + 2);
    }
    size_t colon = error.find(": ");
    if (colon != string::npos) return error.substr(colon + 2);
    return error;
}

string semanticCode(const string& message) {
    if (message.find("not declared") != string::npos) return "SEM001";
    if (message.find("already declared") != string::npos) return "SEM002";
    if (message.find("incompatible initialization") != string::npos) return "SEM003";
    if (message.find("operator") != string::npos) return "SEM005";
    return "SEM009";
}

void printTokens(const vector<Token>& tokens) {
    cout << left << setw(22) << "TYPE" << setw(24) << "SUBTYPE"
         << setw(20) << "LEXEME" << "LINE\n";
    cout << string(72, '-') << "\n";
    for (const Token& token : tokens) {
        string subtype = "-";
        switch (token.type) {
            case TOKEN_KEYWORD:
                subtype = keywordToString((TokenKeyword)token.subtype); break;
            case TOKEN_PUNCTUATION:
                subtype = punctuationToString((TokenPunctuation)token.subtype); break;
            case TOKEN_OPERATOR:
                subtype = operatorToString((TokenOperator)token.subtype); break;
            default: break;
        }
        cout << left << setw(22) << tokenToString(token.type)
             << setw(24) << subtype << setw(20) << token.lexeme
             << token.line << "\n";
    }
}


void banner(const string& title) {
    cout << "\n========== " << title << " ==========\n";
}

// Muestra las variables y el valor devuelto.
void printEnvironment(const string& title, const Environment& env) {
    if (env.entries().empty()) return;
    cout << title << "\n";
    for (const auto& entry : env.entries()) {
        cout << "  " << entry.first << " = " << entry.second.toString()
             << "   (" << entry.second.typeName() << ")\n";
    }
}

bool lexicalPhase(const string& source, vector<Token>& tokens,
                  Diagnostics& diag, const Options& options) {
    banner("LEXICAL ANALYSIS");
    tokens = tokenize(source);

    if (options.showTokens) printTokens(tokens);

    bool ok = true;
    for (const Token& token : tokens) {
        if (token.type == TOKEN_ERROR) {
            diag.report(Phase::Lexical, "LEX00" + to_string(token.subtype + 1),
                        token.line,
                        errorToString((TokenError)token.subtype) + " ('" +
                        token.lexeme + "')");
            ok = false;
        }
    }
    cout << (ok ? "Lexical analysis successful" : "Lexical analysis failed")
         << endl;
    return ok;
}

bool syntaxPhase(const vector<Token>& tokens, ParseTree& tree,
                 Diagnostics& diag, const Options& options) {
    banner("SYNTAX ANALYSIS");
    string error;
    if (!parse(tokens, error, tree)) {
        diag.report(Phase::Syntax, "SYN001", extractLine(error),
                    extractMessage(error));
        cout << "Parsing error" << endl;
        return false;
    }
    cout << "Parsing successful!" << endl;
    if (options.showTree) printParseTree(tree, tokens);
    return true;
}

bool semanticPhase(const ParseTree& tree, const vector<Token>& tokens,
                   Diagnostics& diag, const Options& options) {
    banner("SEMANTIC ANALYSIS");
    string error;
    SemanticReport report;
    report.showSymbols = options.showSymbols;
    report.showTrace = options.showSemantic;
    bool ok = verifySDT(tree, tokens, error,
                        (options.showSymbols || options.showSemantic) ? &report : nullptr);
    if (options.showSymbols) printSemanticSymbols(report, cout);
    if (options.showSemantic) printSemanticTrace(report, cout);
    if (!ok) {
        string message = extractMessage(error);
        diag.report(Phase::Semantic, semanticCode(message), extractLine(error),
                    message);
        return false;
    }
    cout << "SDT verified!" << endl;
    return true;
}

bool codegenPhase(const ParseTree& tree, const vector<Token>& tokens,
                  Diagnostics& diag, const Options& options,
                  const string& entry, string& assembly) {
    banner("CODE GENERATION");
    CodeGenerator generator(tree, tokens, diag);
    generator.setLenient(options.mode == Options::Interpret);
    if (!entry.empty()) generator.setEntry(entry);

    if (!generator.generate(assembly)) {
        cout << "Code generation failed" << endl;
        return false;
    }
    int lines = 0;
    for (char c : assembly) if (c == '\n') lines++;
    cout << "Assembly code generated (" << lines << " lines)" << endl;

    if (options.showAsm || options.emitOnly) {
        cout << "\n" << assembly;
    }
    if (!options.outputAsm.empty()) {
        ofstream file(options.outputAsm.c_str());
        file << assembly;
        cout << "Assembly saved to " << options.outputAsm << endl;
    }
    return true;
}

bool linkPhase(const string& assembly, Program& program, Diagnostics& diag) {
    banner("ASSEMBLER / LINKER");
    Assembler assembler;
    if (!assembler.assemble(assembly, program, diag)) {
        cout << "Linking failed" << endl;
        return false;
    }
    cout << "Linking successful: " << program.code.size() << " instructions, "
         << program.labels.size() << " labels, "
         << program.globals.size() << " global variables" << endl;
    return true;
}

bool executePhase(const Program& program, Diagnostics& diag,
                  const Options& options, const string& watch) {
    banner("EXECUTION");
    VirtualMachine vm(program, cout);
    vm.setStepLimit(options.maxSteps);
    if (options.trace) vm.setTrace(&cout);
    if (!watch.empty()) vm.watchFunction(watch);
    for (const auto& preset : options.presets) {
        vm.setGlobal(preset.first, parseValue(preset.second));
    }

    bool ok;
    if (!options.callFunction.empty()) {
        vector<Value> args;
        for (const string& arg : options.callArgs) args.push_back(parseValue(arg));
        ok = vm.runFunction(options.callFunction, args, diag);
        if (ok) {
            string call = options.callFunction + "(";
            for (size_t i = 0; i < options.callArgs.size(); i++) {
                if (i > 0) call += ", ";
                call += options.callArgs[i];
            }
            cout << "\n" << call << ") = " << vm.returnValue().toString() << "\n";
        }
    } else {
        ok = vm.run(diag);
    }

    banner("RESULT");
    if (!ok) {
        cout << "Execution failed." << endl;
        if (!watch.empty()) {
            printEnvironment("Environment at the time of the error:", vm.watchedLocals());
        }
        return false;
    }

    if (options.callFunction.empty() && watch.empty()) {
        if (options.mode == Options::Assemble) {
            // En ensamblador no hay main: solo se muestran las globales.
        } else if (program.labels.count("main") > 0) {
            cout << "main returned: " << vm.returnValue().toString() << "\n";
        } else {
            cout << "The program does not define main(); use --call <function> <args> "
                    "to execute a function.\n";
        }
    }
    printEnvironment("Global variables:", vm.globals());
    if (!watch.empty()) {
        printEnvironment("Final environment:", vm.watchedLocals());
    }
    cout << "Instructions executed: " << vm.steps() << endl;
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    Options options;
    bool modeExplicit = false;

    for (int i = 1; i < argc; i++) {
        string arg = argv[i];
        auto needValue = [&](const string& name) -> string {
            if (i + 1 >= argc) {
                cerr << "Missing value for " << name << endl;
                exit(64);
            }
            return argv[++i];
        };

        if (arg == "-h" || arg == "--help") {
            printUsage();
            return 0;
        } else if (arg == "-e") {
            options.inlineCode = needValue(arg);
            options.hasInline = true;
            options.mode = Options::Interpret;
            modeExplicit = true;
        } else if (arg == "-i") {
            options.file = needValue(arg);
            options.mode = Options::Interpret;
            modeExplicit = true;
        } else if (arg == "-a") {
            options.file = needValue(arg);
            options.mode = Options::Assemble;
            modeExplicit = true;
        } else if (arg == "-S" || arg == "--emit-asm") {
            options.emitOnly = true;
        } else if (arg == "--asm") {
            options.showAsm = true;
        } else if (arg == "-o") {
            options.outputAsm = needValue(arg);
        } else if (arg == "--no-run") {
            options.noRun = true;
        } else if (arg == "--tokens") {
            options.showTokens = true;
        } else if (arg == "--tree") {
            options.showTree = true;
        } else if (arg == "--symbols") {
            options.showSymbols = true;
        } else if (arg == "--semantic") {
            options.showSemantic = true;
        } else if (arg == "--trace") {
            options.trace = true;
        } else if (arg == "--max-steps") {
            options.maxSteps = atoll(needValue(arg).c_str());
        } else if (arg == "--set") {
            string pair = needValue(arg);
            size_t equal = pair.find('=');
            if (equal == string::npos) {
                cerr << "--set expects name=value" << endl;
                return 64;
            }
            options.presets.push_back({pair.substr(0, equal), pair.substr(equal + 1)});
        } else if (arg == "--call") {
            // --call "f(5, 2.5)"  o  --call f
            string call = needValue(arg);
            size_t open = call.find('(');
            if (open == string::npos) {
                options.callFunction = call;
            } else {
                options.callFunction = call.substr(0, open);
                size_t close = call.rfind(')');
                string inside = call.substr(open + 1,
                    close == string::npos ? string::npos : close - open - 1);
                string current;
                bool inString = false;
                for (char c : inside) {
                    if (c == '"') inString = !inString;
                    if (c == ',' && !inString) {
                        options.callArgs.push_back(current);
                        current.clear();
                    } else if (c != ' ' || inString) {
                        current += c;
                    }
                }
                if (!current.empty()) options.callArgs.push_back(current);
            }
        } else if (!arg.empty() && arg[0] == '-' && arg.size() > 1) {
            cerr << "Unknown option: " << arg << endl;
            printUsage();
            return 64;
        } else {
            options.file = arg;
        }
    }

    // Sin argumentos: comportamiento de las entregas anteriores.
    if (!options.hasInline && options.file.empty()) {
        options.file = "cadena_de_prueba.txt";
    }
    if (!modeExplicit && endsWith(options.file, ".asm")) {
        options.mode = Options::Assemble;
    }

    if (options.mode == Options::Assemble && (options.showSymbols || options.showSemantic)) {
        cerr << "--symbols and --semantic require source code (compiler or interpreter mode)." << endl;
        return 64;
    }

    // Lectura de la entrada.
    string source;
    if (options.hasInline) {
        source = options.inlineCode;
    } else if (!readFile(options.file, source)) {
        cerr << "Error opening file: " << options.file << endl;
        return 66;
    }

    Diagnostics diag;
    diag.setSource(source, options.hasInline ? "-e" : options.file);

    string assembly;
    string watch;

    if (options.mode == Options::Assemble) {
        assembly = source;
    } else {
        // Modo interprete: las sentencias se envuelven en una funcion
        // sintetica en la MISMA linea, para conservar los numeros de linea.
        string text = source;
        string entry;
        if (options.mode == Options::Interpret) {
            text = "void __interp(){ " + source + "\n}";
            entry = "__interp";
            watch = entry;
        }

        vector<Token> tokens;
        ParseTree tree;

        bool ok = lexicalPhase(text, tokens, diag, options) &&
                  syntaxPhase(tokens, tree, diag, options) &&
                  semanticPhase(tree, tokens, diag, options) &&
                  codegenPhase(tree, tokens, diag, options, entry, assembly);
        if (!ok) {
            cout << "\n";
            diag.print(cout);
            return diag.exitCode();
        }
        if (options.emitOnly) return 0;
    }

    Program program;
    if (!linkPhase(assembly, program, diag)) {
        cout << "\n";
        if (options.mode == Options::Assemble) {
            diag.setSource(assembly, options.file);
        }
        diag.print(cout);
        return diag.exitCode();
    }

    if (options.noRun) return 0;

    if (!executePhase(program, diag, options, watch)) {
        cout << "\n";
        diag.print(cout);
        return diag.exitCode();
    }
    return 0;
}
