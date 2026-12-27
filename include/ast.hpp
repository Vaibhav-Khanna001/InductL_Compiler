// The program tree. Each node takes part in three passes:
//   analyze  names and types          (src/semantic.cpp)
//   verify   contracts, at compile time (src/verifier.cpp)
//   codegen  three-address code       (src/codegen.cpp)
#ifndef AST_HPP
#define AST_HPP

#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include "codegen.hpp"
#include "linear.hpp"
#include "symbol_table.hpp"
#include "verifier.hpp"

struct CompileError : std::runtime_error {
    int line;
    CompileError(int line, const std::string& message) : std::runtime_error(message), line(line) {}
};

enum class DataType { NUMBER, BOOLEAN };

// --- Expressions ---

class ExprNode {
public:
    int line;
    explicit ExprNode(int line) : line(line) {}
    virtual ~ExprNode() = default;
    virtual std::string text() const = 0; // as written in the source, for messages
    virtual void collectVariables(std::set<std::string>&) const {}
    virtual DataType analyze(SymbolTable& st) const = 0;
    virtual Linear eval(Verifier& v, State& s) const = 0;
    virtual std::string codegen(CodeGenerator& cg) const = 0;
};

class NumberNode : public ExprNode {
    std::string digits;
    Rational value;
public:
    NumberNode(int line, const std::string& digits);
    std::string text() const override { return digits; }
    DataType analyze(SymbolTable&) const override { return DataType::NUMBER; }
    Linear eval(Verifier&, State&) const override { return Linear(value); }
    std::string codegen(CodeGenerator&) const override { return digits; }
};

class VariableNode : public ExprNode {
    std::string name;
public:
    VariableNode(int line, const std::string& name) : ExprNode(line), name(name) {}
    std::string text() const override { return name; }
    void collectVariables(std::set<std::string>& names) const override { names.insert(name); }
    DataType analyze(SymbolTable& st) const override;
    Linear eval(Verifier&, State& s) const override { return s.vars.at(name); }
    std::string codegen(CodeGenerator&) const override { return name; }
};

class NegateNode : public ExprNode {
    ExprNode* operand;
public:
    NegateNode(int line, ExprNode* operand) : ExprNode(line), operand(operand) {}
    std::string text() const override;
    void collectVariables(std::set<std::string>& names) const override { operand->collectVariables(names); }
    DataType analyze(SymbolTable& st) const override;
    Linear eval(Verifier& v, State& s) const override;
    std::string codegen(CodeGenerator& cg) const override;
};

class CallNode : public ExprNode {
    mutable const FunctionNode* function = nullptr; // found by analyze
public:
    const std::string name;
    const std::vector<ExprNode*> arguments;

    CallNode(int line, const std::string& name, const std::vector<ExprNode*>& arguments)
        : ExprNode(line), name(name), arguments(arguments) {}
    std::string text() const override;
    void collectVariables(std::set<std::string>& names) const override;
    DataType analyze(SymbolTable& st) const override;
    Linear eval(Verifier& v, State& s) const override;
    std::string codegen(CodeGenerator& cg) const override;
};

class BinaryOpNode : public ExprNode {
public:
    const std::string op;
    ExprNode *const left, *const right;

    BinaryOpNode(int line, const std::string& op, ExprNode* l, ExprNode* r) : ExprNode(line), op(op), left(l), right(r) {}
    bool isComparison() const { return op.find_first_of("<>=") != std::string::npos; }
    std::string text() const override;
    void collectVariables(std::set<std::string>& names) const override;
    DataType analyze(SymbolTable& st) const override;
    Linear eval(Verifier& v, State& s) const override;
    std::string codegen(CodeGenerator& cg) const override;
};

// A comparison used by given, ensure, if or while.
class Condition {
    ExprNode* expression;
public:
    std::string keyword;
    int line;
    Condition(const std::string& keyword, int line, ExprNode* e) : expression(e), keyword(keyword), line(line) {}
    void analyze(SymbolTable& st) const;
    const BinaryOpNode& comparison() const { return static_cast<const BinaryOpNode&>(*expression); } // after analyze
    std::string text() const { return expression->text(); }
    std::string codegen(CodeGenerator& cg) const { return expression->codegen(cg); }
};

// --- Statements ---

class StmtNode {
public:
    int line;
    explicit StmtNode(int line) : line(line) {}
    virtual ~StmtNode() = default;
    virtual void analyze(SymbolTable& st) const = 0;
    virtual void collectAssigned(std::set<std::string>&) const {}
    virtual void collectReturned(std::set<std::string>&) const {} // the text of each returned expression
    // Follows every path through the statement. Returns the states in which execution
    // carries on after it; a path that returned is not among them.
    virtual std::vector<State> verify(Verifier& v, State s) const = 0;
    virtual void codegen(CodeGenerator& cg) const = 0;
};

class BlockNode {
    std::vector<StmtNode*> statements;
public:
    explicit BlockNode(const std::vector<StmtNode*>& s) : statements(s) {}
    void analyze(SymbolTable& st) const;
    void collectAssigned(std::set<std::string>& names) const;
    void collectReturned(std::set<std::string>& texts) const;
    std::vector<State> verify(Verifier& v, State s) const;
    void codegen(CodeGenerator& cg) const;
    bool empty() const { return statements.empty(); }
};

class AssignmentNode : public StmtNode {
    std::string name;
    ExprNode* value;
public:
    AssignmentNode(int line, const std::string& name, ExprNode* value) : StmtNode(line), name(name), value(value) {}
    void analyze(SymbolTable& st) const override;
    void collectAssigned(std::set<std::string>& names) const override { names.insert(name); }
    std::vector<State> verify(Verifier& v, State s) const override;
    void codegen(CodeGenerator& cg) const override;
};

class IfNode : public StmtNode {
    Condition condition;
    BlockNode thenBranch, elseBranch; // elseBranch is empty when there is no else
public:
    IfNode(int line, ExprNode* c, const std::vector<StmtNode*>& yes, const std::vector<StmtNode*>& no)
        : StmtNode(line), condition("if", line, c), thenBranch(yes), elseBranch(no) {}
    void analyze(SymbolTable& st) const override;
    void collectAssigned(std::set<std::string>& names) const override {
        thenBranch.collectAssigned(names);
        elseBranch.collectAssigned(names);
    }
    void collectReturned(std::set<std::string>& texts) const override {
        thenBranch.collectReturned(texts);
        elseBranch.collectReturned(texts);
    }
    std::vector<State> verify(Verifier& v, State s) const override;
    void codegen(CodeGenerator& cg) const override;
};

class WhileNode : public StmtNode {
    Condition condition;
    BlockNode body;
public:
    WhileNode(int line, ExprNode* c, const std::vector<StmtNode*>& b)
        : StmtNode(line), condition("while", line, c), body(b) {}
    void analyze(SymbolTable& st) const override;
    void collectAssigned(std::set<std::string>& names) const override { body.collectAssigned(names); }
    void collectReturned(std::set<std::string>& texts) const override { body.collectReturned(texts); }
    std::vector<State> verify(Verifier& v, State s) const override;
    void codegen(CodeGenerator& cg) const override;
};

class ReturnNode : public StmtNode {
    ExprNode* value;
public:
    ReturnNode(int line, ExprNode* value) : StmtNode(line), value(value) {}
    void collectReturned(std::set<std::string>& texts) const override { texts.insert(value->text()); }
    void analyze(SymbolTable& st) const override;
    std::vector<State> verify(Verifier& v, State s) const override;
    void codegen(CodeGenerator& cg) const override;
};

class FunctionNode {
public:
    int line;
    std::string name;
    std::vector<std::string> params;
    std::vector<Condition> given, ensure;
    BlockNode body;

    FunctionNode(int line, const std::string& name, const std::vector<std::string>& params,
                 const std::vector<Condition>& given, const std::vector<StmtNode*>& body, const std::vector<Condition>& ensure)
        : line(line), name(name), params(params), given(given), ensure(ensure), body(body) {}
    void analyze(SymbolTable& st) const;
    void codegen(CodeGenerator& cg) const;
};

using Program = std::vector<FunctionNode*>;
void analyzeProgram(const Program& program);

#endif
