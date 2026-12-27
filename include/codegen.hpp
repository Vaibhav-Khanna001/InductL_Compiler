// Three-address code: a flat list of simple instructions, each with at most one operation.
#ifndef CODEGEN_HPP
#define CODEGEN_HPP

#include <string>
#include <vector>

class Condition;

// An operand is a number, a variable name or a temporary such as %3.
struct Instruction {
    enum Kind { FUNCTION, CHECK, OPERATION, CALL, COPY, JUMP_IF_FALSE, JUMP, LABEL, RETURN, END };
    Kind kind;
    std::string target;                // what is assigned, or the label or function name
    std::string left, op, right;       // left alone for COPY, CHECK, JUMP_IF_FALSE and RETURN
    std::vector<std::string> params;   // for FUNCTION, and the inputs of a CALL
    int line = 0;                      // for CHECK: where the contract is written
    std::string contract;              // for CHECK: the contract itself

    std::string text() const;
};

class CodeGenerator {
    int temps = 0, labels = 0;
public:
    std::vector<Instruction> instructions;
    const std::vector<Condition>* ensure = nullptr; // of the current function

    std::string newLabel() { return "L" + std::to_string(labels++); }
    std::string operation(const std::string& left, const std::string& op, const std::string& right); // returns the temporary
    std::string call(const std::string& function, const std::vector<std::string>& arguments); // returns the temporary
    void copy(const std::string& to, const std::string& from) { add({Instruction::COPY, to, from, "", "", {}, 0, ""}); }
    void jump(const std::string& label) { add({Instruction::JUMP, label, "", "", "", {}, 0, ""}); }
    void jumpIfFalse(const std::string& value, const std::string& label) { add({Instruction::JUMP_IF_FALSE, label, value, "", "", {}, 0, ""}); }
    void label(const std::string& name) { add({Instruction::LABEL, name, "", "", "", {}, 0, ""}); }
    void check(const Condition& c);
    void add(const Instruction& i) { instructions.push_back(i); }
};

#endif
