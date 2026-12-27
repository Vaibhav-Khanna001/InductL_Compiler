#include <cstdio>
#include <fstream>
#include <iostream>
#include "ast.hpp"
#include "transpiler.hpp"

extern int yyparse();
extern FILE* yyin;
extern Program program;

int main(int argc, char** argv) {
    if (argc < 2 || argc > 3) {
        std::cerr << "Usage: " << argv[0] << " <source.ind> [output.c]" << std::endl;
        return 2;
    }
    const std::string source = argv[1], output = argc == 3 ? argv[2] : "output.c";

    yyin = fopen(source.c_str(), "r");
    if (!yyin) {
        std::cerr << "Error: could not open " << source << std::endl;
        return 2;
    }

    try {
        yyparse();
        std::cout << "[1/4] Syntax: OK" << std::endl;

        analyzeProgram(program);
        std::cout << "[2/4] Names and types: OK" << std::endl;

        Verifier verifier;
        std::cout << "[3/4] Contracts:" << std::endl;
        for (const auto* f : program) {
            int paths = verifier.check(*f);
            std::cout << "    " << f->name << ": proven, " << paths << (paths == 1 ? " path" : " paths") << " checked" << std::endl;
        }

        CodeGenerator cg;
        for (const auto* f : program) f->codegen(cg);
        std::cout << "[4/4] Three-address code:" << std::endl;
        for (const auto& i : cg.instructions) std::cout << "    " << i.text() << std::endl;

        std::ofstream file(output);
        file << generateC(cg.instructions);
        file.close();
        if (!file) {
            std::cerr << "Error: could not write " << output << std::endl;
            return 2;
        }
        std::cout << "To run it: gcc " << output << " -o app && ./app";
        for (const auto& p : program.back()->params) std::cout << " <" << p << ">";
        std::cout << std::endl;
    } catch (const CompileError& e) {
        std::cerr << source << ":" << e.line << ": error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
