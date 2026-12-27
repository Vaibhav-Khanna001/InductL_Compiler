#include "ast.hpp"

static const Rational ZERO{}, ONE{1, 1}, MINUS_ONE{-1, 1};
static const size_t MAX_PATHS = 32;

// --- Facts ---

void Verifier::addFact(State& s, const Linear& e, bool strict) {
    s.facts.push_back({e, strict});
    if (rangeOf(s, e).empty()) s.reachable = false;
    for (size_t i = 0; s.reachable && i < s.nonZero.size(); i++) useNonZero(s, Linear(s.nonZero[i]));
}

void Verifier::addNonZero(State& s, const Linear& e) {
    s.nonZero.push_back(e);
    useNonZero(s, e);
}

// e is not 0, so a range that starts or ends exactly at 0 can leave the 0 out.
void Verifier::useNonZero(State& s, const Linear& e) {
    Interval range = rangeOf(s, e);
    auto closedAtZero = [](const Bound& b) { return !b.infinite && b.value.sign() == 0 && !b.open; };
    bool low = closedAtZero(range.lo), high = closedAtZero(range.hi);
    if (low && high) s.reachable = false;
    else if (low) s.facts.push_back({e, true});
    else if (high) s.facts.push_back({*scale(e, MINUS_ONE), true});
}

bool Verifier::isNonZero(const State& s, const Linear& e) const {
    if (!rangeOf(s, e).contains(ZERO)) return true;
    for (const Linear& other : s.nonZero) { // e may be a multiple of something that is not 0
        if (e.isConstant() || other.isConstant()) continue;
        auto factor = divide(e.terms.begin()->second, other.terms.begin()->second);
        auto multiple = factor ? scale(other, *factor) : std::nullopt;
        if (multiple && *multiple == e) return true;
    }
    return false;
}

void Verifier::limitTo(State& s, const Linear& e, const Interval& range) {
    if (!range.lo.infinite)
        if (auto above = addScaled(e, Linear(range.lo.value), MINUS_ONE)) addFact(s, *above, range.lo.open);
    if (!range.hi.infinite)
        if (auto below = addScaled(Linear(range.hi.value), e, MINUS_ONE)) addFact(s, *below, range.hi.open);
}

// A number about which only the range is known. Asking again with the same key gives
// the same number back.
Linear Verifier::unknown(State& s, const Interval& range, const std::string& key) {
    int id = symbols;
    if (key.empty()) symbols++;
    else if (known.try_emplace(key, symbols).second) symbols++;
    else id = known[key];
    Linear symbol = Linear::symbol(id);
    limitTo(s, symbol, range);
    return symbol;
}

// --- Expressions ---

Linear BinaryOpNode::eval(Verifier& v, State& s) const { return v.arithmetic(*this, s); }

Linear NegateNode::eval(Verifier& v, State& s) const { return *scale(operand->eval(v, s), MINUS_ONE); }

Linear Verifier::arithmetic(const BinaryOpNode& e, State& s) {
    Linear l = e.left->eval(*this, s), r = e.right->eval(*this, s);
    if (e.op == "+" || e.op == "-") {
        auto sum = addScaled(l, r, e.op == "+" ? ONE : MINUS_ONE);
        return sum ? *sum : unknown(s, {});
    }

    if (e.op == "*") {
        if (l.isConstant()) std::swap(l, r);
        if (r.isConstant())
            if (auto product = scale(l, r.constant)) return *product;
        if (r.key() < l.key()) std::swap(l, r);
        Interval range = multiply(rangeOf(s, l), rangeOf(s, r));
        if (l == r && lowerThan(range.lo, {0, ZERO, false})) range.lo = {0, ZERO, false}; // a square
        Linear product = unknown(s, range, l.key() + "*" + r.key());
        if (isNonZero(s, l) && isNonZero(s, r)) addNonZero(s, product);
        return product;
    }

    if (!isNonZero(s, r)) {
        if (reporting) {
            bool always = rangeOf(s, r).isPoint();
            throw CompileError(e.line, "cannot divide by " + e.right->text() + (always ? ": it is always 0" : ": it may be 0"));
        }
        return unknown(s, {});
    }
    if (r.isConstant())
        if (auto inverse = divide(ONE, r.constant))
            if (auto quotient = scale(l, *inverse)) return *quotient;
    Linear quotient = unknown(s, divide(rangeOf(s, l), rangeOf(s, r)), l.key() + "/" + r.key());
    if (isNonZero(s, l)) addNonZero(s, quotient);
    return quotient;
}

Linear CallNode::eval(Verifier& v, State& s) const { return v.call(*this, *function, s); }

Linear Verifier::call(const CallNode& e, const FunctionNode& f, State& s) {
    std::string key = f.name + "(";
    State inside = s;
    inside.vars.clear();
    for (size_t i = 0; i < f.params.size(); i++) {
        Linear argument = e.arguments[i]->eval(*this, s);
        inside.vars[f.params[i]] = argument;
        key += argument.key() + ",";
    }
    inside.facts = s.facts;
    inside.nonZero = s.nonZero;
    if (reporting)
        for (const Condition& c : f.given) {
            std::string reason = whyNotProven(c.comparison(), inside);
            if (!reason.empty())
                throw CompileError(e.line, "cannot call " + f.name + ": it needs " + c.text() + ", but " + reason + " here");
        }

    // An ensure speaks about the values at the return, so an input the function changes
    // is no longer what the caller passed. A variable that every return gives back is
    // another name for the result.
    std::set<std::string> assigned, returned;
    f.body.collectAssigned(assigned);
    f.body.collectReturned(returned);
    for (const auto& name : assigned) inside.vars.erase(name);
    Linear result = unknown(inside, {}, key); // the same inputs give the same result
    const std::string only = returned.size() == 1 ? *returned.begin() : "";
    if (inside.vars.count(only)) result = inside.vars[only];
    else if (assigned.count(only)) inside.vars[only] = result;
    inside.vars["result"] = result;

    bool wasReporting = reporting;
    reporting = false;
    for (const Condition& c : f.ensure) {
        std::set<std::string> names;
        c.comparison().collectVariables(names);
        bool usable = true;
        for (const auto& name : names) usable &= inside.vars.count(name) > 0;
        if (usable) assume(c.comparison(), inside);
    }
    reporting = wasReporting;
    s.facts = inside.facts;
    s.nonZero = inside.nonZero;
    s.reachable = inside.reachable;
    return result;
}

// --- Conditions ---

static std::string opposite(const std::string& op) {
    static const std::map<std::string, std::string> opposites{
        {">", "<="}, {"<=", ">"}, {"<", ">="}, {">=", "<"}, {"==", "!="}, {"!=", "=="}};
    return opposites.at(op);
}

void Verifier::assume(const BinaryOpNode& c, State& s, bool outcome) {
    std::string op = outcome ? c.op : opposite(c.op);
    Linear l = c.left->eval(*this, s), r = c.right->eval(*this, s);
    auto above = addScaled(l, r, MINUS_ONE), below = addScaled(r, l, MINUS_ONE);
    if (!above || !below) return; // too large to store: go on knowing less
    if (op == "!=") addNonZero(s, *above);
    if (op == ">" || op == ">=" || op == "==") addFact(s, *above, op == ">");
    if (op == "<" || op == "<=" || op == "==") addFact(s, *below, op == "<");
}

static std::string describe(const Bound& b, const std::string& side) {
    return b.open ? "just " + side + " " + b.value.text() : b.value.text();
}

std::string Verifier::whyNotProven(const BinaryOpNode& c, State& s) {
    Linear l = c.left->eval(*this, s), r = c.right->eval(*this, s);
    std::string left = c.left->text(), gap = left + " - " + (c.right->text().find(' ') == std::string::npos ? c.right->text() : "(" + c.right->text() + ")");
    auto difference = addScaled(l, r, MINUS_ONE);
    if (!difference) return "the numbers are too large to compare exactly";

    Interval range = rangeOf(s, *difference);
    if (range.empty()) return "";
    const Interval zero = Interval::point(ZERO);
    bool holds = c.op == ">"    ? lowerThan(zero.lo, range.lo)
                 : c.op == ">=" ? !lowerThan(range.lo, zero.lo)
                 : c.op == "<"  ? higherThan(zero.hi, range.hi)
                 : c.op == "<=" ? !higherThan(range.hi, zero.hi)
                 : c.op == "==" ? within(range, zero)
                                : isNonZero(s, *difference);
    if (holds) return "";

    // Against a fixed number, talk about the value itself; otherwise about the gap.
    std::string subject = r.isConstant() ? left : gap;
    if (r.isConstant()) range = rangeOf(s, l);
    if (c.op == "!=") return left + " may be equal to " + c.right->text();
    std::string low = range.lo.infinite ? subject + " has no lower limit" : subject + " may be as low as " + describe(range.lo, "above");
    std::string high = range.hi.infinite ? subject + " has no upper limit" : subject + " may be as high as " + describe(range.hi, "below");
    if (range.isPoint()) return subject + " is " + range.lo.value.text();
    if (c.op[0] == '>') return low;
    if (c.op[0] == '<') return high;
    return low + " and " + (range.hi.infinite ? "has no upper limit" : "as high as " + describe(range.hi, "below"));
}

// --- Paths ---

// Too many paths to follow one by one: merge them, keeping what holds on all of them.
void Verifier::limitPaths(std::vector<State>& states) {
    if (states.size() <= MAX_PATHS) return;
    State merged = states[0];
    for (const State& s : states) {
        size_t same = 0;
        while (same < merged.facts.size() && same < s.facts.size() && merged.facts[same].strict == s.facts[same].strict &&
               merged.facts[same].expression == s.facts[same].expression)
            same++;
        merged.facts.resize(same);
        same = 0;
        while (same < merged.nonZero.size() && same < s.nonZero.size() && merged.nonZero[same] == s.nonZero[same]) same++;
        merged.nonZero.resize(same);
    }
    std::map<std::string, Linear> vars;
    for (const auto& [name, value] : states[0].vars) {
        bool everywhere = true, same = true;
        for (const State& s : states) {
            auto it = s.vars.find(name);
            everywhere &= it != s.vars.end();
            same &= everywhere && it->second == value;
        }
        if (!everywhere) continue;
        if (same) { vars[name] = value; continue; }
        Interval range = rangeOf(states[0], value);
        for (const State& s : states) range = hull(range, rangeOf(s, s.vars.at(name)));
        vars[name] = unknown(merged, range);
    }
    merged.vars = vars;
    states = {merged};
}

static void append(std::vector<State>& to, const std::vector<State>& from) { to.insert(to.end(), from.begin(), from.end()); }

std::vector<State> BlockNode::verify(Verifier& v, State s) const {
    std::vector<State> states{s};
    for (auto* statement : statements) {
        std::vector<State> next;
        for (const State& state : states) append(next, statement->verify(v, state));
        v.limitPaths(next);
        states = next;
    }
    return states;
}

std::vector<State> AssignmentNode::verify(Verifier& v, State s) const {
    s.vars[name] = value->eval(v, s);
    if (!s.reachable) return {}; // it calls a function that cannot return
    return {s};
}

std::vector<State> IfNode::verify(Verifier& v, State s) const {
    State yes = s, no = s;
    v.assume(condition.comparison(), yes, true);
    v.assume(condition.comparison(), no, false);
    std::vector<State> states;
    if (yes.reachable) append(states, thenBranch.verify(v, yes));
    if (no.reachable) append(states, elseBranch.verify(v, no));
    return states;
}

// A loop may run any number of times, so look for a range for each variable the body
// changes that is true before the loop and stays true after one more run of the body.
std::vector<State> WhileNode::verify(Verifier& v, State entry) const {
    using Ranges = std::map<std::string, Interval>;
    std::set<std::string> assigned;
    body.collectAssigned(assigned);
    Ranges start;
    for (const auto& name : assigned)
        if (entry.vars.count(name)) start[name] = v.rangeOf(entry, entry.vars.at(name));

    auto stateWith = [&](const Ranges& ranges) {
        State s = entry;
        for (const auto& [name, range] : ranges) s.vars[name] = v.unknown(s, range);
        return s;
    };
    auto runOnce = [&](const Ranges& ranges) {
        State s = stateWith(ranges);
        v.assume(condition.comparison(), s, true);
        Ranges after = start;
        if (s.reachable)
            for (const State& end : body.verify(v, s))
                for (auto& [name, range] : after) range = hull(range, v.rangeOf(end, end.vars.at(name)));
        return after;
    };
    auto allWithin = [](const Ranges& inner, const Ranges& outer) {
        for (const auto& [name, range] : inner)
            if (!within(range, outer.at(name))) return false;
        return true;
    };
    // A limit that keeps moving is dropped, after trying 0 as the place it might stop.
    auto widen = [](const Interval& old, const Interval& now) {
        const Bound closedZero{0, ZERO, false}, openZero{0, ZERO, true};
        Interval wide = old;
        if (lowerThan(now.lo, old.lo))
            wide.lo = !lowerThan(now.lo, openZero) ? openZero : !lowerThan(now.lo, closedZero) ? closedZero : Bound{-1, {}, true};
        if (higherThan(now.hi, old.hi))
            wide.hi = !higherThan(now.hi, openZero) ? openZero : !higherThan(now.hi, closedZero) ? closedZero : Bound{1, {}, true};
        return wide;
    };

    bool wasReporting = v.reporting;
    v.reporting = false;
    Ranges stable = start;
    for (Ranges next = runOnce(stable); !allWithin(next, stable); next = runOnce(stable))
        for (auto& [name, range] : stable) range = widen(range, next[name]);
    // Dropping a limit can go too far, so try the tighter ranges one run of the body gives.
    for (int i = 0; i < 2; i++) {
        Ranges tighter = runOnce(stable);
        if (!allWithin(runOnce(tighter), tighter)) break;
        stable = tighter;
    }
    v.reporting = wasReporting;

    State inside = stateWith(stable), after = inside;
    v.assume(condition.comparison(), inside, true);
    if (inside.reachable) body.verify(v, inside); // checks what is inside the loop
    v.assume(condition.comparison(), after, false);
    if (!after.reachable) return {};
    return {after};
}

std::vector<State> ReturnNode::verify(Verifier& v, State s) const {
    v.checkReturn(line, *value, s);
    return {};
}

// --- Functions ---

void Verifier::checkReturn(int line, const ExprNode& value, State& s) {
    s.vars["result"] = value.eval(*this, s);
    if (!reporting) return;
    returns++;
    for (const Condition& c : function->ensure) {
        std::set<std::string> names;
        c.comparison().collectVariables(names);
        for (const auto& name : names)
            if (!s.vars.count(name))
                throw CompileError(line, name + " has no value at this return, but 'ensure " + c.text() + "' needs it");
        std::string reason = whyNotProven(c.comparison(), s);
        if (!reason.empty())
            throw CompileError(line, "cannot prove " + c.text() + " at this return: " + reason +
                                         " (promised on line " + std::to_string(c.line) + ")");
    }
}

int Verifier::check(const FunctionNode& f) {
    function = &f;
    returns = 0;
    State s;
    for (const auto& p : f.params) s.vars[p] = unknown(s, {});
    for (const Condition& c : f.given) {
        assume(c.comparison(), s);
        if (!s.reachable) throw CompileError(c.line, "the given conditions can never all be true");
    }
    if (!f.body.verify(*this, s).empty()) throw CompileError(f.line, f.name + " can end without returning a value");
    return returns;
}
