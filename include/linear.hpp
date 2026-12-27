// Exact arithmetic for the contract checker: fractions, linear expressions such as
// 2*a - b + 5, and the solver that finds the range an expression can take.
#ifndef LINEAR_HPP
#define LINEAR_HPP

#include <map>
#include <optional>
#include <string>
#include <vector>

// A fraction in lowest terms. An operation returns nothing when the result does not
// fit in 64 bits; callers then treat the value as unknown, which can only make the
// checker refuse more, never accept something wrong.
struct Rational {
    long long num = 0, den = 1;

    static std::optional<Rational> make(__int128 num, __int128 den);
    static std::optional<Rational> parse(const std::string& decimal);
    int sign() const { return (num > 0) - (num < 0); }
    std::string text() const;
};
std::optional<Rational> add(Rational a, Rational b);
std::optional<Rational> multiply(Rational a, Rational b);
std::optional<Rational> divide(Rational a, Rational b); // b must not be 0
bool operator<(Rational a, Rational b);
bool operator==(Rational a, Rational b);

// constant + the sum of factor * symbol. A symbol is an unknown but fixed number.
struct Linear {
    std::map<int, Rational> terms;
    Rational constant;

    Linear() = default;
    Linear(Rational value) : constant(value) {}
    static Linear symbol(int id);
    bool isConstant() const { return terms.empty(); }
    std::string key() const;
};
bool operator==(const Linear& a, const Linear& b);
std::optional<Linear> addScaled(const Linear& a, const Linear& b, Rational factor); // a + factor * b
std::optional<Linear> scale(const Linear& a, Rational factor);

// One end of a range. `infinite` is -1 or 1 when there is no limit on that side.
// `open` means the value itself is not reached, as in x > 5.
struct Bound {
    int infinite = 0;
    Rational value;
    bool open = false;
};
struct Interval {
    Bound lo{-1, {}, true}, hi{1, {}, true}; // any number at all

    static Interval point(Rational value) { return {{0, value, false}, {0, value, false}}; }
    bool empty() const;
    bool contains(Rational value) const;
    bool isPoint() const { return !lo.infinite && !hi.infinite && lo.value == hi.value; }
};
bool lowerThan(const Bound& a, const Bound& b);  // as lower ends: a allows more than b
bool higherThan(const Bound& a, const Bound& b); // as upper ends: a allows more than b
Interval hull(const Interval& a, const Interval& b);
bool within(const Interval& inner, const Interval& outer);
Interval multiply(const Interval& a, const Interval& b);
Interval divide(const Interval& a, const Interval& b); // any number if b may be 0

// A known fact: expression >= 0, or > 0 when strict.
struct Fact {
    Linear expression;
    bool strict;
};

// Every value `goal` can take while all the facts hold. The result may be wider than
// the true range, but never narrower. It is empty when the facts contradict each other.
Interval solve(const Linear& goal, const std::vector<Fact>& facts);

#endif
