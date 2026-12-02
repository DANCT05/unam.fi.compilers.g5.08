#include "builtins.h"

using namespace std;

static const BuiltinInfo BUILTINS[] = {
    {"sqrt",  1, "float",   true},
    {"pow",   2, "float",   true},
    {"abs",   1, "unknown", true},
    {"min",   2, "unknown", true},
    {"max",   2, "unknown", true},
    {"print", -1, "int",    false},
};

const BuiltinInfo* findBuiltin(const string& name) {
    for (const BuiltinInfo& info : BUILTINS) {
        if (name == info.name) return &info;
    }
    return nullptr;
}
