#ifndef SYMBOL_TABLE_HPP
#define SYMBOL_TABLE_HPP

#include <set>
#include <string>
#include <vector>

// The variables that have a value, one set per nested block.
class SymbolTable {
    std::vector<std::set<std::string>> scopes{1};
public:
    void enterScope() { scopes.emplace_back(); }
    void exitScope() { scopes.pop_back(); }

    void declare(const std::string& name) { scopes.back().insert(name); }
    bool lookup(const std::string& name) const {
        for (const auto& scope : scopes)
            if (scope.count(name)) return true;
        return false;
    }
};

#endif
