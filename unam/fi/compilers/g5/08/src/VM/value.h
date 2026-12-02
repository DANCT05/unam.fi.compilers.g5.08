#ifndef VM_VALUE_H
#define VM_VALUE_H

#include <string>

using namespace std;

// Valor dinamico de la maquina virtual: entero, flotante o cadena.
class Value {
public:
    enum Kind { Undefined, Int, Float, String };

    Value() : kind(Undefined), integer(0), real(0.0) {}

    static Value makeInt(long long v);
    static Value makeFloat(double v);
    static Value makeString(const string& v);

    Kind getKind() const { return kind; }
    bool isDefined() const { return kind != Undefined; }
    bool isNumeric() const { return kind == Int || kind == Float; }

    long long asInt() const;
    double asDouble() const;
    const string& asString() const { return text; }

    // Verdadero si es distinto de cero (o cadena no vacia).
    bool truthy() const;

    // Representacion para imprimir: 2 -> "2", 2.0 -> "2.0".
    string toString() const;

    // Nombre del tipo para mensajes de error.
    string typeName() const;

private:
    Kind kind;
    long long integer;
    double real;
    string text;
};

#endif // VM_VALUE_H
