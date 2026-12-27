// Pass 2: proves every contract, or refuses to compile.
//
// Each input is an unknown number, and each variable holds an exact linear expression
// over those unknowns. Every path through the function is followed separately, and the
// conditions met on the way are kept as facts. A contract holds when the facts leave no
// value that breaks it.
//
// A call is checked by contract alone: the caller proves the function's given conditions,
// and then knows only what the function ensures. So each function is proven once, and
// recursion needs nothing special.
#ifndef VERIFIER_HPP
#define VERIFIER_HPP

#include <map>
#include <string>
#include <vector>
#include "linear.hpp"

class BinaryOpNode;
class CallNode;
class Condition;
class ExprNode;
class FunctionNode;

// What is known at one point on one path.
struct State {
    std::map<std::string, Linear> vars;
    std::vector<Fact> facts;     // only ever appended to
    std::vector<Linear> nonZero; // expressions known not to be 0
    bool reachable = true;
};

class Verifier {
    const FunctionNode* function = nullptr;
    int symbols = 0;
    int returns = 0;
    std::map<std::string, int> known; // the same product or quotient is the same unknown

    void addFact(State& s, const Linear& e, bool strict);
    void addNonZero(State& s, const Linear& e);
    void useNonZero(State& s, const Linear& e);
    bool isNonZero(const State& s, const Linear& e) const;
    void limitTo(State& s, const Linear& e, const Interval& range);
    // Empty when the condition always holds, otherwise the reason it may not.
    std::string whyNotProven(const BinaryOpNode& condition, State& s);

public:
    bool reporting = true; // off while a loop is still being worked out

    // Checks one function. Returns how many times a return was checked, once per path.
    int check(const FunctionNode& f);
    void checkReturn(int line, const ExprNode& value, State& s);

    Interval rangeOf(const State& s, const Linear& e) const { return solve(e, s.facts); }
    Linear unknown(State& s, const Interval& range, const std::string& key = "");
    Linear arithmetic(const BinaryOpNode& e, State& s);
    Linear call(const CallNode& e, const FunctionNode& f, State& s);
    void assume(const BinaryOpNode& condition, State& s, bool outcome = true);
    void limitPaths(std::vector<State>& states);
};

#endif
