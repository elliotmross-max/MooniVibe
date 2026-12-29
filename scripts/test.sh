#!/usr/bin/env bash
# test.sh -- build the plugin for this machine and check how it behaves.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
CC="${CC:-cc}"
echo "compiling..."
$CC -std=gnu11 -O2 -Wall -Wextra -I src -I vendor/schwung \
    -o build/test_moonivibe tests/test_moonivibe.c src/moonivibe.c -lm
echo "compiled. running:"; echo
./build/test_moonivibe
if command -v python3 >/dev/null; then
    $CC -std=gnu11 -O2 -Wall -Wextra -I src -o build/print_chain_params tests/print_chain_params.c
    python3 tests/check_metadata.py build/print_chain_params module.json \
        remote-ui-schema.json
fi
