#!/usr/bin/env bash
# Configure + build. Usage: scripts/build.sh [Debug|Release] [extra cmake args...]
set -euo pipefail
cd "$(dirname "$0")/.."
CONFIG="${1:-Debug}"; shift || true
BUILD_DIR="build"
cmake -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE="$CONFIG" "$@"
cmake --build "$BUILD_DIR" --parallel
