#!/usr/bin/env bash
set -euo pipefail
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cmake -S "$PROJ/native/tests" -B "$PROJ/native/build-host" -DCMAKE_BUILD_TYPE=Debug >/dev/null
cmake --build "$PROJ/native/build-host" -j"$(nproc)" >/dev/null
"$PROJ/native/build-host/host_tests"
