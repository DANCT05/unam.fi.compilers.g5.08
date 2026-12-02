#ifndef COMMON_DIAGNOSTICS_H
#define COMMON_DIAGNOSTICS_H

#include <ostream>
#include <string>
#include <vector>

using namespace std;

// Fase del compilador que detecta el problema.
enum class Phase {
    Lexical,
    Syntax,
    Semantic,
    CodeGen,
    Link,
    Runtime
};

// Una falla con fase, codigo, linea y mensaje.
struct Diagnostic {
    Phase phase;
    string code;     // por ejemplo SEM001, LNK001, RUN001
    int line;        // linea del fuente (0 si no aplica)
    string message;
};

// Manejador de errores: todas las fases reportan aqui.
class Diagnostics {
public:
    void setSource(const string& text, const string& label);

    void report(Phase phase, const string& code, int line,
                const string& message);

    bool hasErrors() const { return !items.empty(); }
    size_t count() const { return items.size(); }
    const vector<Diagnostic>& all() const { return items; }
    void clear() { items.clear(); }

    void print(ostream& out) const;

    // Codigo de salida segun la primera fase con error.
    int exitCode() const;

    static string phaseName(Phase phase);

private:
    vector<Diagnostic> items;
    vector<string> sourceLines;
    string sourceLabel;
};

#endif // COMMON_DIAGNOSTICS_H
