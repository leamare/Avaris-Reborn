#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
build_dir="${AVARIS_BUILD_DIR:-$root/build/linux}"
export CC="${CC:-gcc}" CXX="${CXX:-g++}"

# CMake keeps the compiler a directory was made with, so another one has to start over.
fresh=()
if [[ -f "$build_dir/CMakeCache.txt" ]]; then
  used="$(sed -n 's/^CMAKE_CXX_COMPILER:[A-Z]*=//p' "$build_dir/CMakeCache.txt")"
  [[ "$used" == "$(command -v "$CXX")" ]] || fresh=(--fresh)
fi

cmake "${fresh[@]}" -S "$root" -B "$build_dir" -G Ninja \
  -DCMAKE_BUILD_TYPE="${AVARIS_BUILD_TYPE:-RelWithDebInfo}" \
  -DAVARIS_32BIT="${AVARIS_32BIT:-OFF}" \
  -DAVARIS_BULLET="${AVARIS_BULLET:-ON}" \
  -DAVARIS_SPEECH="${AVARIS_SPEECH:-ON}"
# Builds everything, or only the targets it is started with.
cmake --build "$build_dir" --parallel "${AVARIS_JOBS:-$(nproc)}" ${1:+--target "$@"}
