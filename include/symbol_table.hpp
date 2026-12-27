#ifndef SYMBOL_TABLE_HPP
#define SYMBOL_TABLE_HPP

#include <map>
#include <set>
#include <string>
#include <vector>

class FunctionNode;

// The variables that have a value, one set per nested block, and every function.
class SymbolTable {
    std::vector<std::set<std::string>> scopes{1};
public:
    std::map<std::string, const FunctionNode*> functions;
    bool inContract = false;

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
