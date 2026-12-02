#ifndef VM_BUILTINS_H
#define VM_BUILTINS_H

#include <string>

using namespace std;

// Funciones incorporadas (biblioteca de ejecucion). El generador de codigo
// las usa para validar llamadas; el enlazador y la VM las resuelven.
struct BuiltinInfo {
    const char* name;
    int arity;               // -1 = numero variable de argumentos
    const char* returnType;  // "int", "float" o "unknown"
    bool numericArgs;        // si exige argumentos numericos
};

// Devuelve nullptr si el nombre no es una funcion incorporada.
const BuiltinInfo* findBuiltin(const string& name);

#endif // VM_BUILTINS_H
