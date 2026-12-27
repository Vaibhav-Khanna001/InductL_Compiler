%{
#include <string>
#include <vector>
#include "ast.hpp"

Program program;

extern int yylex();
void yyerror(const char* message);
%}

%locations
%error-verbose

%union {
    std::string* strValue;
    ExprNode* expr;
    StmtNode* stmt;
    FunctionNode* function;
    std::vector<ExprNode*>* exprList;
    std::vector<StmtNode*>* stmtList;
    std::vector<std::string>* strList;
    std::vector<Condition>* conditions;
}

%token END_OF_FILE 0 "end of file"
%token <strValue> NUMBER_LITERAL "number"
%token <strValue> IDENTIFIER "name"
%token FUNC_KWD "func" GIVEN_KWD "given" ENSURE_KWD "ensure"
%token IF_KWD "if" ELSE_KWD "else" WHILE_KWD "while" RETURN_KWD "return"
%token ASSIGN "=" PLUS "+" MINUS "-" STAR "*" SLASH "/"
%token EQ_OP "==" NE_OP "!=" LE_OP "<=" GE_OP ">=" LT_OP "<" GT_OP ">"
%token LPAREN "(" RPAREN ")" LBRACE "{" RBRACE "}" COMMA "," SEMICOLON ";"

%type <function> function_def
%type <expr> expression
%type <stmt> statement if_statement
%type <exprList> arguments values
%type <stmtList> statement_list block
%type <strList> param_list names
%type <conditions> preconditions postconditions

%left EQ_OP NE_OP LT_OP GT_OP LE_OP GE_OP
%left PLUS MINUS
%left STAR SLASH
%right NEGATE

%%

functions:
    function_def { program.push_back($1); }
    | functions function_def { program.push_back($2); }
    ;

function_def:
    FUNC_KWD IDENTIFIER LPAREN param_list RPAREN preconditions block postconditions
      { $$ = new FunctionNode(@1.first_line, *$2, *$4, *$6, *$7, *$8); }
    ;

preconditions:
    /* empty */ { $$ = new std::vector<Condition>(); }
    | preconditions GIVEN_KWD expression { $1->emplace_back("given", @2.first_line, $3); $$ = $1; }
    ;

postconditions:
    /* empty */ { $$ = new std::vector<Condition>(); }
    | postconditions ENSURE_KWD expression { $1->emplace_back("ensure", @2.first_line, $3); $$ = $1; }
    ;

param_list:
    /* empty */ { $$ = new std::vector<std::string>(); }
    | names { $$ = $1; }
    ;

names:
    IDENTIFIER { $$ = new std::vector<std::string>{*$1}; }
    | names COMMA IDENTIFIER { $1->push_back(*$3); $$ = $1; }
    ;

block:
    LBRACE statement_list RBRACE { $$ = $2; }
    ;

statement_list:
    statement { $$ = new std::vector<StmtNode*>{$1}; }
    | statement_list statement { $1->push_back($2); $$ = $1; }
    ;

statement:
    IDENTIFIER ASSIGN expression SEMICOLON { $$ = new AssignmentNode(@1.first_line, *$1, $3); }
    | if_statement { $$ = $1; }
    | WHILE_KWD LPAREN expression RPAREN block { $$ = new WhileNode(@1.first_line, $3, *$5); }
    | RETURN_KWD expression SEMICOLON { $$ = new ReturnNode(@1.first_line, $2); }
    ;

if_statement:
    IF_KWD LPAREN expression RPAREN block { $$ = new IfNode(@1.first_line, $3, *$5, {}); }
    | IF_KWD LPAREN expression RPAREN block ELSE_KWD block { $$ = new IfNode(@1.first_line, $3, *$5, *$7); }
    | IF_KWD LPAREN expression RPAREN block ELSE_KWD if_statement { $$ = new IfNode(@1.first_line, $3, *$5, {$7}); }
    ;

expression:
    NUMBER_LITERAL { $$ = new NumberNode(@1.first_line, *$1); }
    | IDENTIFIER { $$ = new VariableNode(@1.first_line, *$1); }
    | IDENTIFIER LPAREN arguments RPAREN { $$ = new CallNode(@1.first_line, *$1, *$3); }
    | expression PLUS expression { $$ = new BinaryOpNode(@1.first_line, "+", $1, $3); }
    | expression MINUS expression { $$ = new BinaryOpNode(@1.first_line, "-", $1, $3); }
    | expression STAR expression { $$ = new BinaryOpNode(@1.first_line, "*", $1, $3); }
    | expression SLASH expression { $$ = new BinaryOpNode(@1.first_line, "/", $1, $3); }
    | expression GT_OP expression { $$ = new BinaryOpNode(@1.first_line, ">", $1, $3); }
    | expression LT_OP expression { $$ = new BinaryOpNode(@1.first_line, "<", $1, $3); }
    | expression GE_OP expression { $$ = new BinaryOpNode(@1.first_line, ">=", $1, $3); }
    | expression LE_OP expression { $$ = new BinaryOpNode(@1.first_line, "<=", $1, $3); }
    | expression EQ_OP expression { $$ = new BinaryOpNode(@1.first_line, "==", $1, $3); }
    | expression NE_OP expression { $$ = new BinaryOpNode(@1.first_line, "!=", $1, $3); }
    | MINUS expression %prec NEGATE { $$ = new NegateNode(@1.first_line, $2); }
    | LPAREN expression RPAREN { $$ = $2; }
    ;

arguments:
    /* empty */ { $$ = new std::vector<ExprNode*>(); }
    | values { $$ = $1; }
    ;

values:
    expression { $$ = new std::vector<ExprNode*>{$1}; }
    | values COMMA expression { $1->push_back($3); $$ = $1; }
    ;

%%

void yyerror(const char* message) { throw CompileError(yylloc.first_line, message); }
