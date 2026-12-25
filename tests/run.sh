#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
cmake --preset test
cmake --build --preset test --parallel "${JOBS:-2}"
ctest --preset test
