#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
preset=release
native=OFF
fetch=ON
package=OFF
for arg in "$@"; do
    case "$arg" in
        --cli) preset=cli;;
        --tests) preset=test;;
        --share|--cpu|--portable) native=OFF;;
        --native) native=ON;;
        --offline) fetch=OFF;;
        --package) package=ON;;
        --float|--double) echo "Precision is now selected at runtime (--precision 32/64 in CLI).";;
        -h|--help) echo "Usage: bash build.sh [--cli|--tests] [--portable|--native] [--offline] [--package]"; exit 0;;
        *) echo "Unknown option: $arg" >&2; exit 1;;
    esac
done
if [[ "$package" == ON && "$preset" == test ]]; then echo "--tests and --package are separate operations" >&2; exit 1; fi
build="build/$preset"
if [[ "$native" == ON ]]; then build+="-native"; fi
if [[ "$package" == ON ]]; then build+="-package"; fi
cmake --preset "$preset" -B "$build" -DOCTO_NATIVE="$native" -DOCTO_FETCH_DEPS="$fetch" -DOCTO_PACKAGE="$package"
cmake --build "$build" --config Release --parallel "${JOBS:-2}"
if [[ "$package" == ON ]]; then cpack --config "$build/CPackConfig.cmake" -C Release; fi
echo "Executables: $build/bin"
