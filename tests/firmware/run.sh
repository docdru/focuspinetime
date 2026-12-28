#!/bin/sh
# Unit tests of the routine engine on the PC. Needs only a C++20 compiler.
set -e
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
${CXX:-g++} -std=c++20 -Wall -Wextra -Werror -g -fsanitize=address,undefined -Ifirmware/src \
  tests/firmware/routine_test.cpp firmware/src/components/routine/Routine.cpp -o "$out/routine_test"
"$out/routine_test" protocol/vectors
