#!/usr/bin/env bash
# CPU benchmark for the SPEC §17 target (8 voices, 4x oversampling, every module on, 48 kHz / 128 samples: < 20 % of one core).
# Builds the framework-free DSP core in Release (build-release/, native arch only) and runs tools/bench. Extra args go to the bench.
# Usage: scripts/bench.sh [--seconds 10] [--os 2] [--sr 48000] [--block 128] [--voices 8]
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DADDITIVE_BUILD_PLUGIN=OFF -DADDITIVE_BUILD_TOOLS=OFF -DADDITIVE_BUILD_TESTS=OFF -DADDITIVE_UNIVERSAL=OFF > /dev/null
cmake --build build-release --target additive_bench > /dev/null
exec build-release/bin/additive_bench "$@"
