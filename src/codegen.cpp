// Pass 3: three-address code.
#include "ast.hpp"

std::string Instruction::text() const {
    std::string list;
    for (const auto& p : params) list += (list.empty() ? "" : ", ") + p;
    switch (kind) {
    case FUNCTION:      return "func " + target + "(" + list + ")";
    case CALL:          return "    " + target + " = call " + left + "(" + list + ")";
    case CHECK:         return "    check " + left + "    // " + contract;
    case OPERATION:     return "    " + target + " = " + left + " " + op + " " + right;
    case COPY:          return "    " + target + " = " + left;
    case JUMP_IF_FALSE: return "    if not " + left + " goto " + target;
    case JUMP:          return "    goto " + target;
    case LABEL:         return "  " + target + ":";
    case RETURN:        return "    return " + left;
    case END:           return "end";
    }
    return "";
}

std::string CodeGenerator::operation(const std::string& left, const std::string& op, const std::string& right) {
    std::string temp = "%" + std::to_string(temps++);
    add({Instruction::OPERATION, temp, left, op, right, {}, 0, ""});
    return temp;
}

std::string CodeGenerator::call(const std::string& function, const std::vector<std::string>& arguments) {
    std::string temp = "%" + std::to_string(temps++);
    add({Instruction::CALL, temp, function, "", "", arguments, 0, ""});
    return temp;
}

void CodeGenerator::check(const Condition& c) {
    add({Instruction::CHECK, "", c.codegen(*this), "", "", {}, c.line, c.keyword + " " + c.text()});
}

std::string NegateNode::codegen(CodeGenerator& cg) const {
    if (dynamic_cast<NumberNode*>(operand)) return text();
    return cg.operation("0", "-", operand->codegen(cg));
}

std::string CallNode::codegen(CodeGenerator& cg) const {
    std::vector<std::string> values;
    for (auto* a : arguments) values.push_back(a->codegen(cg));
    return cg.call(name, values);
}

std::string BinaryOpNode::codegen(CodeGenerator& cg) const {
    std::string l = left->codegen(cg), r = right->codegen(cg);
    return cg.operation(l, op, r);
}

void BlockNode::codegen(CodeGenerator& cg) const {
    for (auto* s : statements) s->codegen(cg);
}

void AssignmentNode::codegen(CodeGenerator& cg) const { cg.copy(name, value->codegen(cg)); }

void IfNode::codegen(CodeGenerator& cg) const {
    std::string end = cg.newLabel(), otherwise = elseBranch.empty() ? end : cg.newLabel();
    cg.jumpIfFalse(condition.codegen(cg), otherwise);
    thenBranch.codegen(cg);
    if (!elseBranch.empty()) {
        cg.jump(end);
        cg.label(otherwise);
        elseBranch.codegen(cg);
    }
    cg.label(end);
}

void WhileNode::codegen(CodeGenerator& cg) const {
    std::string start = cg.newLabel(), end = cg.newLabel();
    cg.label(start);
    cg.jumpIfFalse(condition.codegen(cg), end);
    body.codegen(cg);
    cg.jump(start);
    cg.label(end);
}

void ReturnNode::codegen(CodeGenerator& cg) const {
    cg.copy("result", value->codegen(cg));
    for (const auto& c : *cg.ensure) cg.check(c);
    cg.add({Instruction::RETURN, "", "result", "", "", {}, 0, ""});
}

void FunctionNode::codegen(CodeGenerator& cg) const {
    cg.add({Instruction::FUNCTION, name, "", "", "", params, line, ""});
    cg.ensure = &ensure;
    for (const auto& c : given) cg.check(c);
    body.codegen(cg);
    cg.add({Instruction::END, "", "", "", "", {}, 0, ""});
}
