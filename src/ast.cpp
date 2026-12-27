#include "ast.hpp"

NumberNode::NumberNode(int line, const std::string& digits) : ExprNode(line), digits(digits) {
    auto exact = Rational::parse(digits);
    if (!exact) throw CompileError(line, digits + " has too many digits");
    value = *exact;
}

static int precedence(const ExprNode* e) {
    auto* op = dynamic_cast<const BinaryOpNode*>(e);
    if (!op) return 4;
    if (op->isComparison()) return 1;
    return op->op == "+" || op->op == "-" ? 2 : 3;
}

std::string NegateNode::text() const {
    return precedence(operand) < 4 ? "-(" + operand->text() + ")" : "-" + operand->text();
}

std::string CallNode::text() const {
    std::string list;
    for (auto* a : arguments) list += (list.empty() ? "" : ", ") + a->text();
    return name + "(" + list + ")";
}

void CallNode::collectVariables(std::set<std::string>& names) const {
    for (auto* a : arguments) a->collectVariables(names);
}

std::string BinaryOpNode::text() const {
    int own = precedence(this);
    std::string l = left->text(), r = right->text();
    if (precedence(left) < own) l = "(" + l + ")";
    if (precedence(right) <= own) r = "(" + r + ")";
    return l + " " + op + " " + r;
}

void BinaryOpNode::collectVariables(std::set<std::string>& names) const {
    left->collectVariables(names);
    right->collectVariables(names);
}

void BlockNode::collectAssigned(std::set<std::string>& names) const {
    for (auto* s : statements) s->collectAssigned(names);
}

void BlockNode::collectReturned(std::set<std::string>& texts) const {
    for (auto* s : statements) s->collectReturned(texts);
}
