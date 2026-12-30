#!/bin/sh
# Unit tests of the routine engine and its storage on the PC. Needs only a C++20 compiler.
set -e
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
routine=firmware/src/components/routine
build() {
  ${CXX:-g++} -std=c++20 -Wall -Wextra -Werror -g -fsanitize=address,undefined "$@"
}
build -Ifirmware/src tests/firmware/routine_test.cpp $routine/Routine.cpp -o "$out/routine_test"
build -Itests/firmware/stubs -Ifirmware/src tests/firmware/controller_test.cpp $routine/RoutineController.cpp \
  $routine/Routine.cpp -o "$out/controller_test"
"$out/routine_test" protocol/vectors
"$out/controller_test" protocol/vectors
