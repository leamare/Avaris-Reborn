#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
build_dir="${AVARIS_BUILD_DIR:-$root/build/linux}"

cmake -S "$root" -B "$build_dir" -G Ninja \
  -DCMAKE_BUILD_TYPE="${AVARIS_BUILD_TYPE:-RelWithDebInfo}" \
  -DAVARIS_32BIT="${AVARIS_32BIT:-OFF}" \
  -DAVARIS_BULLET="${AVARIS_BULLET:-ON}" \
  -DAVARIS_SPEECH="${AVARIS_SPEECH:-ON}"
cmake --build "$build_dir" --parallel "${AVARIS_JOBS:-$(nproc)}"
