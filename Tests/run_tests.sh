#!/usr/bin/env bash
# Builds and runs the engine-independent tests (needs g++ or clang++ with C++20).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${OUT:-$(mktemp -d)}"
CXX="${CXX:-g++}"
FLAGS="-std=c++20 -O2 -Wall -Wextra -Wshadow -Werror ${EXTRA:-}"
$CXX $FLAGS Tests/CoreTests.cpp Source/IronClash/Core/*.cpp Source/IronClash/Presentation/*.cpp -o "$OUT/core_tests"
"$OUT/core_tests"
if [ "${1:-}" = "balance" ]; then
	$CXX $FLAGS Tests/BalanceReport.cpp Source/IronClash/Core/*.cpp -o "$OUT/balance"
	"$OUT/balance" "${2:-40}" "${3:-3}"
fi
