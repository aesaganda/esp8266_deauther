#!/usr/bin/env bash
# Compile and run every host unit test (test_*.cpp) in this directory.
# No Arduino toolchain is required.
#
#   ./run_tests.sh
#   SANITIZE=0 ./run_tests.sh     # skip ASan/UBSan builds
#   CXX=clang++ ./run_tests.sh

set -euo pipefail

cd "$(dirname "$0")"

CXX="${CXX:-g++}"
FLAGS="-std=c++11 -Wall -Wextra -Werror"
BUILD_DIR="$(mktemp -d)"
trap 'rm -rf "$BUILD_DIR"' EXIT

shopt -s nullglob
tests=(test_*.cpp)
if [ "${#tests[@]}" -eq 0 ]; then
  echo "No test_*.cpp files found"
  exit 1
fi

for src in "${tests[@]}"; do
  name="${src%.cpp}"
  echo "== $name"
  "$CXX" $FLAGS "$src" -o "$BUILD_DIR/$name"
  "$BUILD_DIR/$name"

  if [ "${SANITIZE:-1}" = "1" ]; then
    if "$CXX" $FLAGS -fsanitize=address,undefined "$src" -o "$BUILD_DIR/${name}_san" 2>/dev/null; then
      "$BUILD_DIR/${name}_san"
    else
      echo "  (AddressSanitizer/UBSan build unavailable, skipped)"
    fi
  fi
done

echo "All host tests passed (${#tests[@]} test files)"