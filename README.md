# InductL

**An inductive programming language where the contract is the syntax.**

---

## Overview

In most programming languages, what a function is *supposed to do* and *how it does it* are entirely separate concerns. Documentation, comments, and tests attempt to bridge that gap — but they live outside the code itself.

InductL eliminates that gap. Contracts are not annotations or tests bolted on after the fact — they are the syntax. The compiler checks your arithmetic against your stated guarantees at compile time, before the program ever runs.

---

## How It Works

InductL introduces `ensure` statements as first-class syntax. When you declare what a function must guarantee, the compiler uses that declaration as a constraint — not just a hint.

**If the arithmetic inside a function could break its `ensure` statement, the compiler reports an error and halts.**

```inductL
func withdraw(balance)
  given balance > 1000
{
  balance = balance - 600;
  return balance;
}
  ensure balance > 0
```

`given` says what is true before the function runs, and `ensure` says what must be true after it. Here the compiler works out that `balance` stays above 400, so the program compiles. Change that to `given balance > 100` and `balance` could fall to about -500, so the compiler refuses:

```
withdraw.ind:5: error: cannot prove balance > 0 at this return: balance may be as low as just above -500 (promised on line 7)
```

---

## Key Features

- **Compile-time contract validation** — `ensure` contracts are checked before execution, on every path to a `return`, with all six comparisons and any expression on either side.
- **`ensure` as syntax** — Postconditions are a structural part of function definitions, not comments or decorators.
- **Clear contract errors** — A failed contract names the line, the promise and the value that could break it.
- **Designed for edge-case thinking** — The language encourages you to define what *cannot* happen before you write what *does* happen.

---

## Current Limits

InductL refuses anything it cannot prove, so it sometimes refuses a program that is correct:

- Contracts that depend on multiplying or dividing two variables are only checked through the range of each one.
- After a loop, it knows the range of each variable the loop changed, but not how those variables relate to each other.
- It does not prove that a loop finishes. The promise is about what holds if the function returns.
- The proof treats numbers as exact, while the generated C uses `double`. If rounding breaks a promise, the program stops with a message instead of returning a wrong value.
- Values are plain numbers: no types, objects or fields.
- A file can hold several functions, but they cannot call each other yet.

---

## Why InductL?

| | Traditional Languages | InductL |
|---|---|---|
| Contracts | Comments, docs, or external tests | First-class syntax |
| Validation | Runtime or manual testing | Compile-time |
| Broken contracts | Silent bugs or exceptions | A compile error showing the value that breaks the contract |

---

## Getting Started

### Prerequisites

Open **MSYS2 MinGW64** and install the required tools:

```bash
pacman -S mingw-w64-x86_64-gcc flex bison make
```

### Build

```bash
make
```

Flex and Bison generate the lexer and parser into `build/`, and g++ compiles them with the rest into `inductl`.

### Test

```bash
make test              # sample programs that must compile, and ones that must be refused
python3 tests/fuzz.py  # random programs: looks for one that is accepted but breaks its promise
```

### Run

```bash
./inductl <your_file>
```

**Example:**

```bash
./inductl tests/accept/withdraw.ind
gcc output.c -o app
./app 500 200      # prints 300
./app 100 200      # line 5: does not hold for these numbers: given balance >= amount
```

The compiler checks the contracts, then either writes a C program to `output.c` or stops with an error. The last function in the file becomes the program: its inputs come from the command line. The C program checks `given` again, because the inputs come from outside, and `ensure` again, because `double` rounds.

---

## Under the Hood

InductL's compiler is built on a classical compiler pipeline extended with a contract validation phase.

```
Source File (.ind)
        │
        ▼
  ┌───────────┐
  │   Lexer   │  (Flex)   — Tokenizes raw source into symbols
  └─────┬─────┘
        │
        ▼
  ┌───────────┐
  │  Parser   │  (Bison)  — Builds an Abstract Syntax Tree (AST)
  └─────┬─────┘
        │
        ▼
  ┌──────────────────┐
  │ Contract Checker │  (Custom) — Validates ensure statements against logic
  └─────┬────────────┘
        │
   ┌────┴─────┐
   ▼          ▼
output.c   Contract Error
```

**Lexer (Flex)**
Reads the raw source file character by character and converts it into a stream of tokens — keywords like `func` and `ensure`, identifiers, operators, and literals.

**Parser (Bison)**
Consumes the token stream and applies the grammar rules of InductL to build an Abstract Syntax Tree (AST) — a structured, in-memory representation of your program.

**Contract Checker**
The core idea. Every input is an unknown number, and every variable is an exact expression over those unknowns. The checker follows each path through the function and keeps the conditions met on the way as facts. At each `return` it eliminates the unknowns one by one (Fourier-Motzkin elimination) to find the exact range the promise depends on. For a loop, it looks for a range that is true before the loop and still true after one more run of the body. If any value could break an `ensure`, it reports an error and no output is produced. See [Current Limits](#current-limits) for what it cannot prove.
