#!/bin/sh
# Build and run the core tests on a PC. Needs gcc and the path to cJSON
# (ESP-IDF: components/json/cJSON).
set -e
CJSON="${CJSON:-$IDF_PATH/components/json/cJSON}"
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${TMPDIR:-/tmp}/hub_core_test"
gcc -std=gnu11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
    -I"$HERE/../main" -I"$CJSON" \
    "$HERE/test_core.c" "$HERE/../main/core.c" "$CJSON/cJSON.c" -lm -o "$OUT"
"$OUT"
