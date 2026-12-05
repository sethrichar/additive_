#!/usr/bin/env bash
# Run all Catch2 tests through CTest.
set -euo pipefail
cd "$(dirname "$0")/.."
ctest --test-dir build --output-on-failure "$@"
