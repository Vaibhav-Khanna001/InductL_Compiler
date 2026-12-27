#!/usr/bin/env python3
"""Looks for a program that the compiler accepts but that breaks its own promise.

Writes random programs, runs them on many inputs with exact fractions, and makes
promises right at the edge of what was seen. Every program the compiler accepts is then
run on new inputs: a broken promise means the checker has a bug. Some of the accepted
programs are also built and run as C, which must give the same answer as running the
source directly.

Usage: tests/fuzz.py [number of programs] [seed]
"""
import operator
import os
import random
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor
from fractions import Fraction

COMPARE = {">": operator.gt, "<": operator.lt, ">=": operator.ge, "<=": operator.le, "==": operator.eq, "!=": operator.ne}
ARITHMETIC = {"+": operator.add, "-": operator.sub, "*": operator.mul, "/": operator.truediv}
INPUTS, LOCALS = ["a", "b"], ["c", "d"]


class Skip(Exception):
    """The run took too long or grew too large to be useful."""


class Return(Exception):
    pass


class GivenBroken(Exception):
    """A function was called with inputs that break its given conditions."""


# The function that the main one may call: (given, body, promises), or None.
helper = None


# An expression is a number, a name or (operator, left, right); "call" is an operator too.
def text(e):
    if isinstance(e, tuple) and e[0] == "call":
        return f"g({text(e[1])}, {text(e[2])})"
    if isinstance(e, tuple):
        return f"({text(e[1])} {e[0]} {text(e[2])})"
    return str(float(e)) if isinstance(e, Fraction) else e


def value(e, env):
    if isinstance(e, tuple):
        left, right = value(e[1], env), value(e[2], env)
        if e[0] == "call":
            end = finish(helper[0], helper[1], (left, right))
            if end is None:
                raise GivenBroken if not all(value(g, dict(zip(INPUTS, (left, right)))) for g in helper[0]) else Skip
            return end["result"]
        return (ARITHMETIC.get(e[0]) or COMPARE[e[0]])(left, right)
    return env[e] if isinstance(e, str) else e


def number(r):
    return Fraction(r.choice([0, 0, 1, 1, 2, 3, 5, 10, -1, -4]), r.choice([1, 1, 1, 2]))


def atom(r):
    return number(r) if r.random() < 0.4 else r.choice(INPUTS + LOCALS)


def expression(r, depth=2):
    if depth == 0 or r.random() < 0.3:
        return atom(r)
    if helper and r.random() < 0.3:
        return ("call", atom(r), atom(r))
    return (r.choice("++--**/"), expression(r, depth - 1), expression(r, depth - 1))


def comparison(r):
    return (r.choice(list(COMPARE)), r.choice(INPUTS + LOCALS), atom(r) if r.random() < 0.8 else expression(r, 1))


def block(r, depth):
    return [statement(r, depth) for _ in range(r.randint(1, 3))]


def statement(r, depth):
    kind = r.random()
    if depth and kind < 0.3:
        return ("if", comparison(r), block(r, depth - 1), block(r, depth - 1) if r.random() < 0.5 else [])
    if depth and kind < 0.45:
        return ("while", comparison(r), block(r, depth - 1))
    if kind < 0.52:
        return ("return", expression(r, 1))
    return ("=", r.choice(INPUTS + LOCALS), expression(r))


def write(statements, indent=1):
    pad, lines = "    " * indent, []
    for s in statements:
        if s[0] == "=":
            lines.append(f"{pad}{s[1]} = {text(s[2])};")
        elif s[0] == "return":
            lines.append(f"{pad}return {text(s[1])};")
        else:
            lines += [f"{pad}{s[0]} {text(s[1])} {{", *write(s[2], indent + 1), f"{pad}}}"]
            if s[0] == "if" and s[3]:
                lines += [f"{pad}else {{", *write(s[3], indent + 1), f"{pad}}}"]
    return lines


def run(statements, env, fuel):
    for s in statements:
        fuel[0] -= 1
        if fuel[0] < 0:
            raise Skip
        if s[0] == "=":
            env[s[1]] = value(s[2], env)
            if abs(env[s[1]]) > 10**30 or (isinstance(env[s[1]], Fraction) and env[s[1]].denominator > 10**30):
                raise Skip
        elif s[0] == "return":
            env["result"] = value(s[1], env)
            raise Return
        elif s[0] == "if":
            run(s[2] if value(s[1], env) else s[3], env, fuel)
        else:
            while value(s[1], env):
                run(s[2], env, fuel)


def finish(given, body, inputs):
    """The variables when the function returns, or None if this input is not a useful one."""
    env = dict(zip(INPUTS, inputs))
    if not all(value(g, env) for g in given):
        return None
    try:
        run(body, env, [300])
    except Return:
        return env
    except Skip:
        return None


def random_inputs(r):
    def one():
        base = Fraction(r.choice([0, 0, 1, 2, 3, 5, 10, 100, 1000]) * r.choice([1, -1]), r.choice([1, 1, 2]))
        return base + r.choice([0, 0, 0, 1, -1]) * Fraction(1, r.choice([1, 2, 7, 1000]))
    return [one() for _ in INPUTS]


def promise(r, ends):
    """A promise that holds for every run seen, as tight as possible."""
    name = r.choice(["result", "result"] + INPUTS + LOCALS)
    other = r.choice(INPUTS + LOCALS) if r.random() < 0.3 else None
    gaps = [e[name] - (e[other] if other else 0) for e in ends]
    low, high = min(gaps), max(gaps)
    op = r.choice([">", ">=", ">=", "<", "<=", "<=", "==", "!="])
    limit = {">": low - 1, ">=": low, "<": high + 1, "<=": high, "==": low, "!=": low - r.choice([0, 1])}[op]
    if op in (">", "<", "!=") and r.random() < 0.5 and 0 not in gaps:
        limit = Fraction(0)
    if abs(limit) > 10**12 or limit.denominator not in (1, 2, 4, 5, 8, 10) or not all(COMPARE[op](g, limit) for g in gaps):
        return None
    return (op, name, ("+", other, limit) if other else limit)


def sample(r, given, body, count):
    """Runs on random inputs: a list of (inputs, variables at the return)."""
    ends = []
    for _ in range(count):
        inputs = random_inputs(r)
        try:
            end = finish(given, body, inputs)
        except ZeroDivisionError:
            end = {"fails": "divides by zero"}
        except GivenBroken:
            end = {"fails": "calls g with inputs it does not allow"}
        if end:
            ends.append((inputs, end))
    return ends


def function(name, given, body, promises):
    return [f"func {name}({', '.join(INPUTS)})", *(f"    given {text(g)[1:-1]}" for g in given), "{", *write(body), "}",
            *(f"    ensure {text(p)[1:-1]}" for p in promises)]


def try_one(seed, folder):
    r = random.Random(seed)
    global helper
    helper = None
    if r.random() < 0.4:
        h_given = [(r.choice([">=", "<", "!="]), r.choice(INPUTS), number(r))] if r.random() < 0.5 else []
        h_body = [("=", name, atom_of_inputs(r)) for name in LOCALS] + block(r, r.choice([0, 0, 1])) + [("return", r.choice(INPUTS + LOCALS))]
        h_ends = sample(r, h_given, h_body, 40)
        if len(h_ends) >= 3 and not any("fails" in e for _, e in h_ends):
            h_promises = [p for p in (promise(r, [e for _, e in h_ends]) for _ in range(3)) if p]
            helper = (h_given, h_body, h_promises)
    given = [(r.choice([">", ">=", "<", "<=", "!=", "=="][: 5 + (r.random() < 0.1)]), r.choice(INPUTS), number(r) if r.random() < 0.7 else r.choice(INPUTS))
             for _ in range(r.randint(1, 3))]
    body = [("=", name, atom_of_inputs(r)) for name in LOCALS] + block(r, 2) + block(r, 2) + [("return", r.choice(INPUTS + LOCALS))]

    seen = sample(r, given, body, 40)
    if len(seen) < 3 or any("fails" in e for _, e in seen):
        promises = []
    else:
        promises = [p for p in (promise(r, [e for _, e in seen]) for _ in range(r.randint(1, 2))) if p]
    source = "\n".join(["// expect: ok", *(function("g", *helper) if helper else []), *function("f", given, body, promises), ""])

    path = os.path.join(folder, f"{seed}.ind")
    with open(path, "w") as f:
        f.write(source)
    done = subprocess.run(["./inductl", path, path + ".c"], capture_output=True, text=True, timeout=60)
    if done.returncode == 1 and ": error: " in done.stderr and "syntax" not in done.stderr:
        return "refused", None
    if done.returncode != 0:
        return "broken", f"seed {seed}: the compiler exited with {done.returncode}: {done.stderr}\n{source}"
    after = sample(r, given, body, 300)
    for inputs, end in after:
        if "fails" in end:
            return "broken", f"seed {seed}: {end['fails']} for {[str(i) for i in inputs]}\n{source}"
        for p in promises:
            if not value(p, end):
                return "broken", f"seed {seed}: breaks '{text(p)}' for {[str(i) for i in inputs]}\n{source}"
    if seed % 5 == 0:
        problem = compare_with_c(path, given, body, [inputs for inputs, _ in after[:6]])
        if problem:
            return "broken", f"seed {seed}: {problem}\n{source}"
    return ("proven" if promises and seen else "no promise"), None


def as_double(node):
    if isinstance(node, (tuple, list)):
        return type(node)(as_double(part) for part in node)
    return float(node) if isinstance(node, Fraction) else node


def compare_with_c(path, given, body, tries):
    global helper
    helper = as_double(helper)
    subprocess.run(["gcc", "-ffp-contract=off", path + ".c", "-o", path + "_program"], check=True)
    for inputs in tries:
        inputs = [float(i) for i in inputs]
        try:
            end = finish(as_double(given), as_double(body), inputs)
        except (ZeroDivisionError, OverflowError, GivenBroken):
            continue
        if not end:
            continue
        done = subprocess.run([path + "_program", *map(repr, inputs)], capture_output=True, text=True, timeout=20)
        if "does not hold for these numbers" in done.stderr:
            continue  # rounding
        if done.returncode != 0 or float(done.stdout) != float("%.15g" % end["result"]):
            return f"for {inputs} the C program gives {done.stdout or done.stderr!r}, the source gives {end['result']}"
    return None


def atom_of_inputs(r):
    return number(r) if r.random() < 0.5 else r.choice(INPUTS)


def work(job):
    return try_one(*job)


def main():
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 1000
    first = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    totals = {}
    with tempfile.TemporaryDirectory() as folder, ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        for outcome, problem in pool.map(work, [(seed, folder) for seed in range(first, first + count)], chunksize=20):
            totals[outcome] = totals.get(outcome, 0) + 1
            if problem and totals[outcome] <= 3:
                print(problem)
    print(", ".join(f"{totals.get(k, 0)} {k}" for k in ("proven", "refused", "no promise", "broken")))
    sys.exit(1 if totals.get("broken") or not totals.get("proven") else 0)


if __name__ == "__main__":
    main()
