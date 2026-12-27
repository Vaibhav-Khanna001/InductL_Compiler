#!/bin/bash
# Compiles every sample program and compares the result with the first line of the file:
#   // expect: ok              the program must compile
#   // expect: <some text>     the program must be refused, with this text in the error
cd "$(dirname "$0")/.." || exit 1
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
passed=0; failed=0

fail() { echo "FAIL $1: $2"; failed=$((failed + 1)); }

while IFS= read -r file; do
    want=$(sed -n '1s|^// expect: ||p' "$file")
    if [ -z "$want" ]; then fail "$file" "the first line must be '// expect: ...'"; continue; fi

    out=$(./inductl "$file" "$work/out.c" 2>&1); code=$?
    if [ "$want" = ok ]; then
        if [ $code -ne 0 ]; then fail "$file" "should compile, got: $(echo "$out" | tail -1)"; continue; fi
    elif [ $code -ne 1 ]; then
        fail "$file" "should be refused, but exited with $code"; continue
    elif ! grep -qF -- "$want" <<< "$out"; then
        fail "$file" "expected '$want', got: $(echo "$out" | tail -1)"; continue
    fi
    passed=$((passed + 1))
done < <(find tests -name '*.ind' | sort)

echo "$passed passed, $failed failed"
[ $failed -eq 0 ]
