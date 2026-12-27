#include <cstdio>
#include <iostream>
#include "ast.hpp"
#include "transpiler.hpp"

extern int yyparse();
extern FILE* yyin;
extern FunctionNode* root;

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

        SymbolTable st;
        root->analyze(st);
        std::cout << "[2/4] Names and types: OK" << std::endl;

        Verifier verifier;
        int returns = verifier.check(*root);
        std::cout << "[3/4] Contracts: proven for " << root->name << ", " << returns
                  << (returns == 1 ? " path" : " paths") << " checked" << std::endl;

        CodeGenerator cg;
        root->codegen(cg);
        std::cout << "[4/4] Three-address code:" << std::endl;
        cg.dump();

        Transpiler().generateC(cg.getInstructions(), output);
        std::cout << "To run it: gcc " << output << " -o app && ./app" << std::endl;
    } catch (const CompileError& e) {
        std::cerr << source << ":" << e.line << ": error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
