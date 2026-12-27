// Pass 3: three-address code.
#include "ast.hpp"

std::string BinaryOpNode::codegen(CodeGenerator& cg) const {
    std::string l = left->codegen(cg), r = right->codegen(cg), temp = cg.newTemp();
    cg.addInstruction(temp + " = " + l + " " + op + " " + r);
    return temp;
}

void BlockNode::codegen(CodeGenerator& cg) const {
    for (auto* s : statements) s->codegen(cg);
}

void AssignmentNode::codegen(CodeGenerator& cg) const { cg.addInstruction(name + " = " + value->codegen(cg)); }

void IfNode::codegen(CodeGenerator& cg) const {
    std::string end = cg.newLabel();
    cg.addInstruction("if False " + condition.codegen(cg) + " goto " + end);
    thenBranch.codegen(cg);
    cg.addInstruction(end + ":");
}

void WhileNode::codegen(CodeGenerator& cg) const {
    std::string start = cg.newLabel(), end = cg.newLabel();
    cg.addInstruction(start + ":");
    cg.addInstruction("if False " + condition.codegen(cg) + " goto " + end);
    body.codegen(cg);
    cg.addInstruction("goto " + start);
    cg.addInstruction(end + ":");
}

void ReturnNode::codegen(CodeGenerator& cg) const { cg.addInstruction("return " + value->codegen(cg)); }

void FunctionNode::codegen(CodeGenerator& cg) const {
    cg.addInstruction("FUNC " + name + ":");
    for (const auto& c : given) cg.addInstruction("check " + c.codegen(cg) + " else throw \"given Violation\"");
    body.codegen(cg);
    cg.addInstruction("ENDFUNC");
}
