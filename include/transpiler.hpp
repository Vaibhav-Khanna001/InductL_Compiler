// Turns three-address code into a C program. The last function in the file becomes the
// program: its inputs come from the command line and its result is printed.
#ifndef TRANSPILER_HPP
#define TRANSPILER_HPP

#include <string>
#include <vector>
#include "codegen.hpp"

std::string generateC(const std::vector<Instruction>& instructions);

#endif
