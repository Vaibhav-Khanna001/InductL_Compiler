// Pass 1: every name has a value before it is used, and every value has the right type.
#include "ast.hpp"

static void needNumber(const ExprNode* e, SymbolTable& st) {
    if (e->analyze(st) != DataType::NUMBER)
        throw CompileError(e->line, "'" + e->text() + "' is a comparison, but this place needs a number");
}

DataType VariableNode::analyze(SymbolTable& st) const {
    if (!st.lookup(name)) throw CompileError(line, name + " has not been given a value here");
    return DataType::NUMBER;
}

DataType NegateNode::analyze(SymbolTable& st) const {
    needNumber(operand, st);
    return DataType::NUMBER;
}

DataType BinaryOpNode::analyze(SymbolTable& st) const {
    needNumber(left, st);
    needNumber(right, st);
    return isComparison() ? DataType::BOOLEAN : DataType::NUMBER;
}

void Condition::analyze(SymbolTable& st) const {
    if (expression->analyze(st) != DataType::BOOLEAN)
        throw CompileError(line, keyword + " needs a comparison such as " + text() + " > 0, not a number");
}

static void declareVariable(SymbolTable& st, const std::string& name, int line) {
    if (name == "result") throw CompileError(line, "'result' is reserved: in ensure it means the returned value");
    st.declare(name);
}

void BlockNode::analyze(SymbolTable& st) const {
    for (auto* s : statements) s->analyze(st);
}

void AssignmentNode::analyze(SymbolTable& st) const {
    needNumber(value, st);
    if (name == "result" || !st.lookup(name)) declareVariable(st, name, line);
}

static void analyzeInner(const BlockNode& block, SymbolTable& st) {
    st.enterScope();
    block.analyze(st);
    st.exitScope();
}

void IfNode::analyze(SymbolTable& st) const {
    condition.analyze(st);
    analyzeInner(thenBranch, st);
    analyzeInner(elseBranch, st);
}

void WhileNode::analyze(SymbolTable& st) const {
    condition.analyze(st);
    analyzeInner(body, st);
}

void ReturnNode::analyze(SymbolTable& st) const { needNumber(value, st); }

void FunctionNode::analyze(SymbolTable& st) const {
    st.enterScope();
    for (const auto& p : params) {
        if (st.lookup(p)) throw CompileError(line, name + " has two inputs called " + p);
        declareVariable(st, p, line);
    }
    for (const auto& c : given) c.analyze(st);
    body.analyze(st);
    st.declare("result");
    for (const auto& c : ensure) c.analyze(st);
    st.exitScope();
}

void analyzeProgram(const Program& program) {
    std::set<std::string> names;
    for (const auto* f : program)
        if (!names.insert(f->name).second) throw CompileError(f->line, "there are two functions called " + f->name);
    SymbolTable st;
    for (const auto* f : program) f->analyze(st);
}
