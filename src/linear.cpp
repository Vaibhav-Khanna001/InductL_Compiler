#include "linear.hpp"

#include <climits>
#include <cstdio>
#include <set>

// --- Fractions ---

std::optional<Rational> Rational::make(__int128 num, __int128 den) {
    if (den < 0) { num = -num; den = -den; }
    __int128 a = num < 0 ? -num : num, b = den;
    while (b) { __int128 rest = a % b; a = b; b = rest; }
    if (a > 1) { num /= a; den /= a; }
    if (num > LLONG_MAX || num < -(__int128)LLONG_MAX || den > LLONG_MAX) return std::nullopt;
    Rational r;
    r.num = (long long)num;
    r.den = (long long)den;
    return r;
}

std::optional<Rational> Rational::parse(const std::string& decimal) {
    __int128 num = 0, den = 1;
    bool fraction = false;
    for (char c : decimal) {
        if (c == '.') { fraction = true; continue; }
        num = num * 10 + (c - '0');
        if (fraction) den *= 10;
        if (num > LLONG_MAX || den > LLONG_MAX) return std::nullopt;
    }
    return make(num, den);
}

std::string Rational::text() const {
    char buffer[40];
    snprintf(buffer, sizeof buffer, "%.10g", (double)num / (double)den);
    return buffer;
}

std::optional<Rational> add(Rational a, Rational b) {
    return Rational::make((__int128)a.num * b.den + (__int128)b.num * a.den, (__int128)a.den * b.den);
}
std::optional<Rational> multiply(Rational a, Rational b) {
    return Rational::make((__int128)a.num * b.num, (__int128)a.den * b.den);
}
std::optional<Rational> divide(Rational a, Rational b) {
    return Rational::make((__int128)a.num * b.den, (__int128)a.den * b.num);
}
bool operator<(Rational a, Rational b) { return (__int128)a.num * b.den < (__int128)b.num * a.den; }
bool operator==(Rational a, Rational b) { return a.num == b.num && a.den == b.den; }

// --- Linear expressions ---

static const Rational ONE{1, 1}, MINUS_ONE{-1, 1};

Linear Linear::symbol(int id) {
    Linear l;
    l.terms[id] = ONE;
    return l;
}

std::string Linear::key() const {
    std::string text = std::to_string(constant.num) + "/" + std::to_string(constant.den);
    for (const auto& [id, factor] : terms)
        text += "+" + std::to_string(factor.num) + "/" + std::to_string(factor.den) + "s" + std::to_string(id);
    return text;
}

bool operator==(const Linear& a, const Linear& b) { return a.constant == b.constant && a.terms == b.terms; }

std::optional<Linear> addScaled(const Linear& a, const Linear& b, Rational factor) {
    Linear result = a;
    auto addTo = [&](Rational& target, Rational value) {
        auto product = multiply(value, factor);
        auto sum = product ? add(target, *product) : std::nullopt;
        if (sum) target = *sum;
        return sum.has_value();
    };
    if (!addTo(result.constant, b.constant)) return std::nullopt;
    for (const auto& [id, value] : b.terms) {
        if (!addTo(result.terms[id], value)) return std::nullopt;
        if (result.terms[id].sign() == 0) result.terms.erase(id);
    }
    return result;
}

std::optional<Linear> scale(const Linear& a, Rational factor) { return addScaled(Linear(), a, factor); }

// --- Ranges ---

bool lowerThan(const Bound& a, const Bound& b) {
    if (a.infinite != b.infinite) return a.infinite < b.infinite;
    if (a.infinite) return false;
    if (!(a.value == b.value)) return a.value < b.value;
    return !a.open && b.open;
}
bool higherThan(const Bound& a, const Bound& b) {
    if (a.infinite != b.infinite) return a.infinite > b.infinite;
    if (a.infinite) return false;
    if (!(a.value == b.value)) return b.value < a.value;
    return !a.open && b.open;
}

bool Interval::empty() const {
    if (lo.infinite || hi.infinite) return false;
    return hi.value < lo.value || (lo.value == hi.value && (lo.open || hi.open));
}
bool Interval::contains(Rational value) const {
    Interval p = point(value);
    return !lowerThan(p.lo, lo) && !higherThan(p.hi, hi);
}
Interval hull(const Interval& a, const Interval& b) {
    return {lowerThan(a.lo, b.lo) ? a.lo : b.lo, higherThan(a.hi, b.hi) ? a.hi : b.hi};
}
bool within(const Interval& inner, const Interval& outer) {
    return !lowerThan(inner.lo, outer.lo) && !higherThan(inner.hi, outer.hi);
}

static int signOf(const Bound& b) { return b.infinite ? b.infinite : b.value.sign(); }

// The smallest and largest product (or quotient) is always at a combination of ends.
template <typename Corner> static Interval fromCorners(const Interval& a, const Interval& b, Corner corner) {
    std::optional<Interval> result;
    for (const Bound& x : {a.lo, a.hi})
        for (const Bound& y : {b.lo, b.hi}) {
            std::optional<Bound> c = corner(x, y);
            if (!c) return {};
            Interval both{*c, *c};
            result = result ? hull(*result, both) : both;
        }
    return *result;
}

static bool closedZero(const Bound& b) { return !b.infinite && b.value.sign() == 0 && !b.open; }

Interval multiply(const Interval& a, const Interval& b) {
    return fromCorners(a, b, [](const Bound& x, const Bound& y) -> std::optional<Bound> {
        int sign = signOf(x) * signOf(y);
        if (sign == 0) return Bound{0, {}, !(closedZero(x) || closedZero(y))};
        if (x.infinite || y.infinite) return Bound{sign, {}, true};
        auto product = multiply(x.value, y.value);
        if (!product) return std::nullopt;
        return Bound{0, *product, x.open || y.open};
    });
}

Interval divide(const Interval& a, const Interval& b) {
    if (b.contains({})) return {};
    int side = signOf(b.lo) + signOf(b.hi) > 0 ? 1 : -1; // b is entirely above or below 0
    return fromCorners(a, b, [side](const Bound& x, const Bound& y) -> std::optional<Bound> {
        if (signOf(x) == 0 || y.infinite) return Bound{0, {}, !closedZero(x)};
        if (x.infinite || signOf(y) == 0) return Bound{signOf(x) * side, {}, true};
        auto quotient = divide(x.value, y.value);
        if (!quotient) return std::nullopt;
        return Bound{0, *quotient, x.open || y.open};
    });
}

// --- Solver ---
// Fourier-Motzkin elimination: to remove a symbol, add every fact that limits it from
// below to every fact that limits it from above. What is left limits only the goal.

namespace {
class FactSet {
    // Facts with the same factors are kept once, with the tightest constant.
    std::map<std::map<int, Rational>, Fact> facts;

public:
    bool contradiction = false;

    // A fact that cannot be stored exactly is dropped: knowing less is always safe.
    void insert(Linear e, bool strict) {
        if (e.isConstant()) {
            if (e.constant.sign() < 0 || (strict && e.constant.sign() == 0)) contradiction = true;
            return;
        }
        Rational first = e.terms.begin()->second;
        if (first.sign() < 0) first.num = -first.num;
        auto normal = scale(e, *divide(ONE, first));
        if (!normal) return;
        auto [it, added] = facts.try_emplace(normal->terms, Fact{*normal, strict});
        if (added) return;
        Fact& known = it->second;
        if (normal->constant < known.expression.constant) known = {*normal, strict};
        else if (normal->constant == known.expression.constant) known.strict |= strict;
    }

    void eliminate(int symbol) {
        std::vector<Fact> below, above;
        for (auto it = facts.begin(); it != facts.end();) {
            auto term = it->first.find(symbol);
            if (term == it->first.end()) { ++it; continue; }
            (term->second.sign() > 0 ? below : above).push_back(it->second);
            it = facts.erase(it);
        }
        if (below.size() * above.size() > 1500) return; // too many: go on knowing less
        for (const Fact& low : below)
            for (const Fact& high : above) {
                Rational factor = high.expression.terms.at(symbol);
                factor.num = -factor.num;
                auto ratio = divide(low.expression.terms.at(symbol), factor);
                auto sum = ratio ? addScaled(low.expression, high.expression, *ratio) : std::nullopt;
                if (sum) insert(*sum, low.strict || high.strict);
            }
    }

    // The symbol that is cheapest to remove, or nothing when only `keep` is left.
    std::optional<int> next(int keep) const {
        std::map<int, std::pair<long, long>> uses;
        for (const auto& [terms, fact] : facts)
            for (const auto& [id, factor] : terms) (factor.sign() > 0 ? uses[id].first : uses[id].second)++;
        std::optional<int> best;
        long bestCost = 0;
        for (const auto& [id, use] : uses) {
            long cost = use.first * use.second;
            if (id != keep && (!best || cost < bestCost)) { best = id; bestCost = cost; }
        }
        return best;
    }

    Interval rangeOf(int symbol) const {
        Interval range;
        for (const auto& [terms, fact] : facts) {
            Rational limit = fact.expression.constant; // the factor is 1 or -1
            bool lower = terms.at(symbol).sign() > 0;
            if (lower) limit.num = -limit.num;
            Bound bound{0, limit, fact.strict};
            if (lower && lowerThan(range.lo, bound)) range.lo = bound;
            if (!lower && higherThan(range.hi, bound)) range.hi = bound;
        }
        return range;
    }
};
} // namespace

Interval solve(const Linear& goal, const std::vector<Fact>& facts) {
    const int GOAL = -1;
    FactSet set;

    // Only facts that share a symbol with the goal, directly or through others, matter.
    std::set<int> related;
    for (const auto& [id, factor] : goal.terms) related.insert(id);
    std::vector<bool> used(facts.size());
    for (bool grew = true; grew;) {
        grew = false;
        for (size_t i = 0; i < facts.size(); i++) {
            if (used[i]) continue;
            const auto& terms = facts[i].expression.terms;
            bool relevant = terms.empty();
            for (const auto& [id, factor] : terms) relevant |= related.count(id) > 0;
            if (!relevant) continue;
            used[i] = grew = true;
            for (const auto& [id, factor] : terms) related.insert(id);
            set.insert(facts[i].expression, facts[i].strict);
        }
    }

    // GOAL = goal, written as two facts.
    auto above = addScaled(Linear::symbol(GOAL), goal, MINUS_ONE);
    auto below = scale(*above, MINUS_ONE);
    set.insert(*above, false);
    set.insert(*below, false);

    while (!set.contradiction) {
        auto symbol = set.next(GOAL);
        if (!symbol) break;
        set.eliminate(*symbol);
    }
    Interval nothing{{0, ONE, false}, {0, {}, false}};
    if (set.contradiction) return nothing;
    return set.rangeOf(GOAL);
}
