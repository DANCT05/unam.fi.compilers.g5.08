#include "value.h"

#include <cmath>
#include <cstdio>

using namespace std;

Value Value::makeInt(long long v) {
    Value value;
    value.kind = Int;
    value.integer = v;
    value.real = (double)v;
    return value;
}

Value Value::makeFloat(double v) {
    Value value;
    value.kind = Float;
    value.real = v;
    value.integer = (long long)v;
    return value;
}

Value Value::makeString(const string& v) {
    Value value;
    value.kind = String;
    value.text = v;
    return value;
}

long long Value::asInt() const {
    if (kind == Float) return (long long)real;
    return integer;
}

double Value::asDouble() const {
    if (kind == Int) return (double)integer;
    return real;
}

bool Value::truthy() const {
    switch (kind) {
        case Int:    return integer != 0;
        case Float:  return real != 0.0;
        case String: return !text.empty();
        default:     return false;
    }
}

string Value::toString() const {
    char buffer[64];
    switch (kind) {
        case Int:
            return to_string(integer);
        case Float:
            if (std::isfinite(real) && real == std::floor(real) &&
                std::fabs(real) < 1e15) {
                snprintf(buffer, sizeof(buffer), "%.1f", real);
            } else {
                snprintf(buffer, sizeof(buffer), "%.10g", real);
            }
            return buffer;
        case String:
            return text;
        default:
            return "<no value>";
    }
}

string Value::typeName() const {
    switch (kind) {
        case Int:    return "int";
        case Float:  return "float";
        case String: return "string";
        default:     return "undefined";
    }
}
