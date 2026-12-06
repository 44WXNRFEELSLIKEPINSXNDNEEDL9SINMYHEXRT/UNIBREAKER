#!/usr/bin/env bash
set -euo pipefail

usage() {
    echo 'Usage: bash scripts/audit.sh OUTPUT_DIR [all|coverage|sanitizers|static|valgrind|fuzz|mutation]' >&2
    exit 2
}

[[ $# -ge 1 && $# -le 2 ]] || usage
output=$(mkdir -p "$1" && cd "$1" && pwd)
mode=${2:-all}
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
build=$(mktemp -d "${TMPDIR:-/tmp}/unishop-audit.XXXXXX")
trap 'rm -rf -- "$build"' EXIT

build_project() {
    local directory=$1
    shift
    cmake -S . -B "$directory" -DCMAKE_BUILD_TYPE=Debug "$@"
    cmake --build "$directory" --parallel
}

coverage() {
    mkdir -p "$output/coverage"
    build_project "$build/cov" -DCMAKE_C_COMPILER=gcc -DENABLE_COVERAGE=ON \
        > "$output/gcc-build.log" 2>&1
    ctest --test-dir "$build/cov" --output-on-failure --verbose > "$output/tests.log" 2>&1
    gcovr -r . "$build/cov" --filter '^src/' --txt "$output/coverage/lines.txt" \
        --html-details "$output/coverage/index.html" \
        --fail-under-line 90 --fail-under-branch 80
    gcovr -r . "$build/cov" --filter '^src/' --branches --txt "$output/coverage/branches.txt"
}

sanitizers() {
    build_project "$build/san" -DCMAKE_C_COMPILER=clang -DENABLE_SANITIZERS=ON \
        -DCMAKE_EXE_LINKER_FLAGS="${AUDIT_SANITIZER_LINK_FLAGS:--no-pie}" \
        > "$output/sanitizer-build.log" 2>&1
    ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
        ctest --test-dir "$build/san" --output-on-failure --verbose > "$output/sanitizers.log" 2>&1
}

static_analysis() {
    cppcheck --enable=warning,style,performance,portability --inconclusive \
        -Iinclude src > "$output/cppcheck.log" 2>&1
    scan-build --status-bugs -o "$build/clang-analysis" \
        cmake -S . -B "$build/static" -DCMAKE_BUILD_TYPE=Debug \
        > "$output/clang-analyzer.log" 2>&1
    scan-build --status-bugs -o "$build/clang-analysis" \
        cmake --build "$build/static" --parallel >> "$output/clang-analyzer.log" 2>&1
}

memcheck() {
    build_project "$build/plain" -DCMAKE_C_COMPILER=gcc > "$output/valgrind-build.log" 2>&1
    local executable
    for executable in "$build/plain"/test_* "$build/plain/unishop_tests" "$build/plain/unishop_cli"; do
        echo "=== $(basename "$executable") ==="
        valgrind --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all \
            --track-origins=yes --error-exitcode=1 "$executable"
    done > "$output/valgrind.log" 2>&1
}

fuzz() {
    build_project "$build/fuzz" -DCMAKE_C_COMPILER=clang -DBUILD_TESTING=OFF -DBUILD_FUZZERS=ON \
        -DCMAKE_EXE_LINKER_FLAGS="${AUDIT_SANITIZER_LINK_FLAGS:--no-pie}" \
        > "$output/fuzz-build.log" 2>&1
    python3 fuzz/generate_corpus.py "$build/corpus"
    mkdir -p "$output/fuzz-artifacts"
    ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 \
        "$build/fuzz/fuzz_import" "$build/corpus" -max_len=129 -timeout=2 -rss_limit_mb=512 \
        -runs=1000000 -seed=20261206 -artifact_prefix="$output/fuzz-artifacts/" \
        > "$output/fuzz.log" 2>&1
}

mutation() {
    python3 scripts/mutate.py > "$output/mutation.txt"
}

case "$mode" in
    all) coverage; sanitizers; static_analysis; memcheck; fuzz; mutation ;;
    coverage) coverage ;;
    sanitizers) sanitizers ;;
    static) static_analysis ;;
    valgrind) memcheck ;;
    fuzz) fuzz ;;
    mutation) mutation ;;
    *) usage ;;
esac
