#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
for cmd in cmake cpack ninja x86_64-w64-mingw32-g++-posix x86_64-w64-mingw32-gcc-posix x86_64-w64-mingw32-objdump; do
    command -v "$cmd" >/dev/null || { echo "Missing $cmd. See README.md for cross-build prerequisites." >&2; exit 1; }
done
ui=ON
fetch=ON
for arg in "$@"; do
    case "$arg" in
        --cli) ui=OFF;;
        --offline) fetch=OFF;;
        --portable) ;;
        *) echo "Usage: bash build-windows.sh [--cli] [--offline] [--portable]" >&2; exit 1;;
    esac
done
gomp=$(x86_64-w64-mingw32-g++-posix -print-file-name=libgomp.a)
[[ -f "$gomp" ]] || { echo "Static libgomp.a missing." >&2; exit 1; }
build=build/windows-x64
cmake -S . -B "$build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/MinGW64.cmake" \
    -DCMAKE_BUILD_TYPE=Release -DOCTO_UI="$ui" -DOCTO_CLI=ON \
    -DOCTO_CALCULATOR=ON -DOCTO_TESTS=OFF -DOCTO_NATIVE=OFF -DOCTO_PACKAGE=ON \
    -DOCTO_FETCH_DEPS="$fetch" -DCMAKE_EXE_LINKER_FLAGS=-static \
    -DOpenMP_gomp_LIBRARY="$gomp"
cmake --build "$build" --parallel "${JOBS:-2}"
executables=(octofractalis-cli.exe octofractalis-calculator.exe)
if [[ "$ui" == ON ]]; then executables+=(octofractalis.exe); fi
for exe in "${executables[@]}"; do
    imports=$(x86_64-w64-mingw32-objdump -p "$build/bin/$exe" | grep 'DLL Name:')
    echo "$exe imports:"
    echo "$imports"
    if grep -Eiq 'lib(gcc|stdc\+\+|gomp|winpthread)|SDL3\.dll' <<<"$imports"; then
        echo "Unexpected non-system runtime dependency; package not created." >&2
        exit 1
    fi
done
cpack --config "$build/CPackConfig.cmake" -C Release
