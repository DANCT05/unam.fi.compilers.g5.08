#ifndef VM_ENVIRONMENT_H
#define VM_ENVIRONMENT_H

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "value.h"

using namespace std;

// TDA: tabla de variables que conserva el orden de insercion.
// Se usa para el marco de cada llamada y para las variables globales.
class Environment {
public:
    bool has(const string& name) const { return index.count(name) > 0; }

    Value* find(const string& name) {
        auto found = index.find(name);
        return found == index.end() ? nullptr : &entries_[found->second].second;
    }

    void set(const string& name, const Value& value) {
        auto found = index.find(name);
        if (found != index.end()) {
            entries_[found->second].second = value;
            return;
        }
        index[name] = entries_.size();
        entries_.push_back({name, value});
    }

    const vector<pair<string, Value>>& entries() const { return entries_; }

private:
    map<string, size_t> index;
    vector<pair<string, Value>> entries_;
};

#endif // VM_ENVIRONMENT_H
