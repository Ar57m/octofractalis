#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
export OMP_NUM_THREADS=${OMP_NUM_THREADS:-1}
if [[ $# -gt 0 ]]; then
    root=$(realpath "$1")
    temp=$(mktemp -d)
    trap 'rm -rf "$temp"' EXIT
    echo "=== baseline ==="
    "${CXX:-g++}" -O3 -std=c++20 -I"$root/src" tests/benchmark.cpp -o "$temp/arith"
    "$temp/arith"
    "${CXX:-g++}" -O2 -std=c++20 -fopenmp -I"$root/src" -I"$root/src/ext" tests/benchmark_render.cpp "$root/src/ext/lodepng.cpp" -o "$temp/render"
    "$temp/render"
fi
cmake --preset test
cmake --build --preset test --target benchmark benchmark_render benchmark_v03 --parallel "${JOBS:-2}"
echo "=== current ==="
build/test/bin/benchmark
build/test/bin/benchmark_render
build/test/bin/benchmark_v03
