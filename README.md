# InductL

[![tests](https://github.com/Vaibhav-Khanna001/InductL_Compiler/actions/workflows/test.yml/badge.svg)](https://github.com/Vaibhav-Khanna001/InductL_Compiler/actions/workflows/test.yml)

**A small language where a function's promises are part of its syntax, and the compiler refuses any program whose promises it cannot prove.**

What a function is *supposed to do* usually lives in comments and tests, outside the code. In InductL it is part of the function: `given` says what must be true before it runs, and `ensure` says what must be true when it returns. The compiler checks both for every possible input, before the program runs.

```
func fee(amount)
    given amount > 0
{
    return amount * 0.02;
}
    ensure result > 0
    ensure result < amount

func withdraw(balance, amount)
    given amount > 0
    given balance >= amount
{
    total = amount + fee(amount);
    if (balance >= total) {
        balance = balance - total;
    }
    return balance;
}
    ensure balance >= 0
```

This compiles. Now make an easy mistake and write `if (balance >= amount)`, forgetting the fee:

```
withdraw.ind:21: error: cannot prove balance >= 0 at this return: balance has no lower limit (promised on line 23)
```

No test had to guess the input that breaks it.

---

## Quick Start

You need `g++`, `gcc`, `make`, `flex` and `bison`. On Windows, use MSYS2 MinGW64: `pacman -S mingw-w64-x86_64-gcc flex bison make`.

```bash
make
./inductl examples/withdraw.ind    # proves the contracts and writes output.c
gcc output.c -o app
./app 500 200                      # 296
./app 100 200                      # line 15: does not hold for these numbers: given balance >= amount
```

The last function in the file becomes the program, and its inputs come from the command line.

---

## The Language

| | |
|---|---|
| **Contracts** | `given` before the body and `ensure` after it, as many as you like. In `ensure`, `result` is the returned value, and other names have their value at the `return`. |
| **Statements** | `x = ...;`, `if` / `else if` / `else`, `while`, `return` |
| **Expressions** | `+ - * /`, `> >= < <= == !=`, negative numbers, brackets, function calls |
| **Functions** | Several in one file, in any order, including recursion |
| **Values** | Numbers. A variable first set inside a block exists only in that block. |

The compiler also refuses a division that could be by zero, a function that can end without returning, and `given` conditions that can never all be true.

---

## How the Proof Works

```
source.ind → Lexer (Flex) → Parser (Bison) → Names and types → Contract checker → Three-address code → C
```

1. **Inputs are unknowns.** Every variable is an exact expression over them, such as `balance - 1.02 * amount`. The checker uses fractions, so it has no rounding errors of its own.
2. **Every path is followed.** Each side of an `if` is checked separately, and its condition becomes a known fact on that path.
3. **At each `return`, the checker looks for a value that breaks the promise.** It eliminates the unknowns one by one (Fourier-Motzkin elimination) to get the exact range the promise depends on.
4. **Loops may run any number of times.** The checker looks for a range that holds before the loop and still holds after one more run of the body.
5. **Calls are checked by contract.** The caller has to prove the function's `given`, and then knows only what its `ensure` says. Each function is proven once, and recursion works the same way.

| File | Contents |
|---|---|
| `src/lexer.l`, `src/parser.y` | Tokens and grammar |
| `src/semantic.cpp` | Names, scopes and types |
| `src/linear.cpp` | Fractions, linear expressions, ranges and the elimination |
| `src/verifier.cpp` | Paths, loops, calls and contracts |
| `src/codegen.cpp`, `src/transpiler.cpp` | Three-address code, then C |

---

## Tests

```bash
make test              # sample programs: which must compile, which must be refused and why, and what they print
python3 tests/fuzz.py  # random programs
```

The second one matters most, because the worst bug here is approving a bad program. It writes random programs with promises right at the edge of what they really do, runs every accepted one on hundreds of inputs with exact fractions, and looks for a broken promise. It also builds some of them as C and compares the answers. GitHub runs both on every push, with new random programs each time.

---

## Limits

InductL refuses what it cannot prove, so it sometimes refuses a program that is correct:

- For a product or quotient of two variables, it only knows the range, not the exact relation.
- After a loop, it knows the range of each variable the loop changed, but not how those variables relate to each other.
- It does not prove that a loop or a recursion finishes. The promise is about what holds *if* the function returns.
- The proof treats numbers as exact, while the generated C uses `double`. The C program therefore checks each contract again. If rounding breaks one, it stops with a message instead of returning a wrong value.
- There are no strings, lists or types of your own.
