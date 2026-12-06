#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 2 ]]; then
    echo 'Usage: bash scripts/compare_baseline.sh ORIGINAL_SOURCE OUTPUT_DIR' >&2
    exit 2
fi
original=$(cd "$1" && pwd)
output=$(mkdir -p "$2" && cd "$2" && pwd)
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/unishop-compare.XXXXXX")
trap 'rm -rf -- "$work"' EXIT

build_checks() {
    local source=$1 binary=$2
    "${CC:-cc}" -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow \
        -I"$source/include" "$source/src/"{product,cart,pricing,order}.c \
        "$root/tests/audit_baseline.c" -o "$binary"
}

build_checks "$original" "$work/original"
build_checks "$root" "$work/fixed"
status=0
"$work/original" > "$output/comparison-original.log" 2>&1 || status=$?
[[ $status == 1 ]]
"$work/fixed" > "$output/comparison-fixed.log" 2>&1
